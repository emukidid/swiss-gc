#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "common.h"
#include "dolphin/exi.h"
#include "dolphin/os.h"
#include "frag.h"
#include "interrupt.h"

// MMCE block access: 0x8B 0x20 starts a read of N sectors, the device raises
// INT for each ready sector, 0x8B 0x21 0x00 then clocks it out. Memory card
// slots only.

#ifndef QUEUE_SIZE
#define QUEUE_SIZE			2
#endif
#ifndef WRITE
#define WRITE				1
#endif
// Keep the sector of a bounced read for small reads within it (games read
// files in small pieces). Off where the patch has to be small (ETH).
#ifndef CACHE
#define CACHE				1
#endif
// Writes need the device in exclusive mode (Swiss's emulated memory card): its
// own memory card is off then, and it stays on the bus
#define EXCLUSIVE			WRITE
#define SECTOR_SIZE			512
// Yield EXI and check for small queued requests at each batch boundary
#ifndef BATCH_SECTORS
#define BATCH_SECTORS		8
#endif
#define BATCH_SIZE			(BATCH_SECTORS * SECTOR_SIZE)
// Tail calls copy the function epilogue to each of them: too big for ETH
#define NO_TAIL_CALLS		__attribute__((optimize("no-optimize-sibling-calls")))
// Busy, program/erase completion or error
#define CARD_IO_STATUS		0x9E
// Wait for each sector's DMA instead of taking its interrupt: smaller (ETH),
// but the CPU waits with interrupts off while a sector transfers
#ifndef POLL_DMA
#define POLL_DMA			0
#endif

#define exi_cpr				(*(u8*)VAR_EXI_CPR)
#define exi_channel			(*(u8*)VAR_EXI_SLOT & 0x3)
#define exi_regs			(*(vu32**)VAR_EXI_REGS)
// The game's EXIDetach refuses while device 0 holds the lock, which leaves a card
// probe that found it locked attached and the memory card looking absent. The
// lock's device is only a tag (the patch selects through the registers), so
// it is one the game never locks: EXI0 has the RTC/SRAM (1) and SP1 (2, e.g.
// the BBA), EXI1 only the memory card. The patch waits for the lock without
// joining its unlock queue, see start_request().
#define exi_lock_device		(exi_channel ? EXI_DEVICE_2 : 3)
#define tc_interrupt		(OS_INTERRUPT_EXI_0_TC + 3 * exi_channel)
#define ready_interrupt		(OS_INTERRUPT_EXI_0_EXI + 3 * exi_channel)

typedef struct {
	void *buffer;
	uint32_t sector;
	uint16_t length;
	uint16_t offset;
	bool write;
	frag_callback callback;
} mmce_request;

// What the next INT means
enum {
	WAIT_SECTOR,	// The device is ready to transfer a sector
	WAIT_WRITE_ACK,	// The device stored the written sector
	WAIT_CARD		// The game's program/erase completed
};

static struct {
	mmce_request queue[QUEUE_SIZE], *active;
	OSAlarm alarm;
	uint8_t wait;
	// Sector left in VAR_SECTOR_BUF by a bounced read, ~0 if none
	uint32_t cached_sector;
	// Position in the active request: the sector the device sends next,
	// where its data goes and how much is left
	void *buffer;
	uint32_t sector;
	uint32_t offset;
	uint32_t left;
	bool locked;
	bool bounce;
} mmce = {
	.cached_sector = ~0
};

static void start_request(OSAlarm *alarm, OSContext *context);
static void ready_interrupt_handler(OSInterrupt interrupt, OSContext *context);
static void transfer_complete(OSInterrupt interrupt, OSContext *context);

// EXI Functions
static void exi_clear_interrupts(bool exi, bool tc, bool ext)
{
	exi_regs[0] = (exi_regs[0] & (0x3FFF & ~0x80A)) | (ext << 11) | (tc << 3) | (exi << 1);
}

static void exi_select_cpr(u8 cpr)
{
	exi_regs[0] = (exi_regs[0] & 0x405) | ((cpr << 4) & 0x3F0);
}

static void exi_select()
{
	exi_select_cpr(exi_cpr);
}

// Memory card commands, at memory card speed
static void exi_selectcard()
{
	exi_select_cpr((exi_cpr & ~7) | EXI_SPEED_16MHZ);
}

static void exi_deselect()
{
	exi_regs[0] = (exi_regs[0] & 0x405) | 0x8;
}

static void exi_imm_write(u32 data, int len)
{
	exi_regs[4] = data;
	exi_regs[3] = ((len - 1) << 4) | (EXI_WRITE << 2) | 1;
	while (exi_regs[3] & 1);
}

static u32 exi_imm_read(int len)
{
	exi_regs[4] = ~0;
	exi_regs[3] = ((len - 1) << 4) | (EXI_READ << 2) | 1;
	while (exi_regs[3] & 1);
	return exi_regs[4] >> ((4 - len) * 8);
}

// MMCE Functions
static bool mmce_ready()
{
	return exi_regs[0] & 0x2;
}

static void mmce_clear_ready()
{
	exi_clear_interrupts(true, false, false);
}


// Native CARD releases EXI while a program or erase is pending. Its completion
// shares INT with MMCE and belongs to the game. Not in exclusive mode, where
// the device's memory card is off.
static bool card_busy()
{
	exi_selectcard();
	exi_imm_write(0x83000000, 2);
	uint8_t status = exi_imm_read(1);
	exi_deselect();
	return (status & CARD_IO_STATUS) || mmce_ready();
}

static uint32_t block_length()
{
	// A single-sector request ends within its sector
	if (BATCH_SECTORS == 1)
		return mmce.left;
	return MIN(mmce.left, SECTOR_SIZE - mmce.offset);
}

static void next_request()
{
	mmce_request *next = NULL;

	for (int i = 0; i < QUEUE_SIZE; i++) {
		mmce_request *req = &mmce.queue[i];
		if (!req->callback)
			continue;
		if (QUEUE_SIZE == 2 || req->length <= SECTOR_SIZE - req->offset) {
			next = req;
			break;
		}
		if (!next)
			next = req;
	}

	mmce.active = next;
	if (next)
		start_request(NULL, NULL);
}

static void release_lock()
{
	mmce.locked = false;
	EXIUnlock(exi_channel);
}

// Unlocking runs the game's queued EXI callbacks (its memory card library),
// which must not run in the patch's interrupt handlers: finish from an alarm.
static void finish_request(OSAlarm *alarm, OSContext *context)
{
	void *buffer = mmce.active->buffer;
	uint32_t length = mmce.active->length;
	frag_callback callback = mmce.active->callback;
	// Keep the queue running while making room for the callback's continuation
	mmce.active->callback = NULL;

	release_lock();
	callback(buffer, length);
	next_request();
}

static void complete_request()
{
	OSSetAlarm(&mmce.alarm, 0, finish_request);
}

// Start over a while later
static void retry_request()
{
	OSSetAlarm(&mmce.alarm, OSMillisecondsToTicks(1), start_request);
}

// Start over a while later, without the lock (released from an alarm, as in
// finish_request()): the game's program/erase completed and its handler takes
// the INT then, or the device is away.
static void yield_lock(OSAlarm *alarm, OSContext *context)
{
	release_lock();
	retry_request();
}

static void yield()
{
	OSSetAlarm(&mmce.alarm, 0, yield_lock);
}

// The console does not select a device whose presence line is low, nor while
// the removal latch (EXTINT) is set: the device takes presence down between
// requests while it switches its memory card. A game that listens for the
// removal (EXTINTMSK) takes the latch first, otherwise start_request() clears
// it. Not in exclusive mode, where the device keeps its card.
static bool yield_if_away()
{
	// EXT, EXTINT, EXTINTMSK: present at 4, 5 and 6
	if (EXCLUSIVE || ((exi_regs[0] >> 10) & 7) - 4 < 3)
		return false;
	yield();
	return true;
}

static void wait_ready()
{
	// INT latches on its falling edge: an earlier edge is taken on unmask
	set_interrupt_handler(ready_interrupt, ready_interrupt_handler);
	unmask_interrupts(OS_INTERRUPTMASK(ready_interrupt));
}

// Clock the ready sector out of or into the device
static void start_dma(mmce_request *req)
{
	bool write = WRITE && req->write;
	void *buffer = mmce.buffer;

	mmce.bounce = block_length() != SECTOR_SIZE || (uintptr_t)buffer % 32;
	if (mmce.bounce) {
		if (write)
			memcpy(VAR_SECTOR_BUF, buffer, SECTOR_SIZE);
		if (CACHE)
			mmce.cached_sector = ~0;
		buffer = VAR_SECTOR_BUF;
	}
	if ((uintptr_t)buffer < OS_BASE_UNCACHED) {
		if (write)
			DCStoreRange(buffer, SECTOR_SIZE);
		else
			DCInvalidateRange(buffer, SECTOR_SIZE);
	}

	exi_select();
	if (write)
		exi_imm_write(0x8B230000, 2);
	else
		exi_imm_write(0x8B210000, 3);

	exi_clear_interrupts(false, true, false);
	exi_regs[1] = (uintptr_t)buffer & 0x3FFFFE0;
	exi_regs[2] = SECTOR_SIZE;
	// Unmasking writes the control register: not while the DMA runs
	if (!POLL_DMA) {
		set_interrupt_handler(tc_interrupt, transfer_complete);
		unmask_interrupts(OS_INTERRUPTMASK(tc_interrupt));
	}
	exi_regs[3] = ((write ? EXI_WRITE : EXI_READ) << 2) | 3;
	// Interrupts are off: the handler runs here
	if (POLL_DMA) {
		while (exi_regs[3] & 1);
		transfer_complete(tc_interrupt, NULL);
	}
}

// The patch owns the device's interrupt only while it holds the EXI lock,
// where the game keeps its own handler masked.
static void NO_TAIL_CALLS ready_interrupt_handler(OSInterrupt interrupt, OSContext *context)
{
	mask_interrupts(OS_INTERRUPTMASK(interrupt));
	// The game's INT stays latched for its handler
	if (mmce.wait == WAIT_CARD) {
		yield();
		return;
	}
	mmce_clear_ready();
	if (WRITE && mmce.wait == WAIT_WRITE_ACK)
		complete_request();
	else
		start_dma(mmce.active);
}

static void transfer_complete(OSInterrupt interrupt, OSContext *context)
{
	mmce_request *req = mmce.active;
	uint32_t length = block_length();

	if (!POLL_DMA)
		mask_interrupts(OS_INTERRUPTMASK(interrupt));
	exi_deselect();

	if (WRITE && req->write) {
		// The device acknowledges the payload after deselect
		mmce.wait = WAIT_WRITE_ACK;
		wait_ready();
		return;
	}

	if (mmce.bounce) {
		memcpy(mmce.buffer, VAR_SECTOR_BUF + mmce.offset, length);
		if (CACHE)
			mmce.cached_sector = mmce.sector;
	}
	if (BATCH_SECTORS == 1) {
		complete_request();
		return;
	}
	mmce.buffer += length;
	if (CACHE)
		mmce.sector++;
	mmce.offset = 0;
	mmce.left -= length;
	if (!mmce.left)
		complete_request();
	else
		wait_ready();
}

// A read within the sector an earlier partial read left in the buffer
static bool serve_cached(mmce_request *req)
{
	if (!CACHE || mmce.cached_sector != req->sector)
		return false;
	if (WRITE && req->write) {
		mmce.cached_sector = ~0;
		return false;
	}
	if (req->length > SECTOR_SIZE - req->offset)
		return false;

	memcpy(req->buffer, VAR_SECTOR_BUF + req->offset, req->length);
	// Completion may submit another read. Return from enqueue first.
	complete_request();
	return true;
}

// The whole request: requests always start over
static void send_request(mmce_request *req)
{
	uint32_t sector = req->sector;
	uint32_t count = BATCH_SECTORS == 1 ? 1 : (req->offset + req->length + SECTOR_SIZE - 1) / SECTOR_SIZE;

	exi_select();
	exi_imm_write((WRITE && req->write ? 0x8B220000 : 0x8B200000) | (sector >> 16), 4);
	exi_imm_write((sector << 16) | count, 4);
	exi_deselect();
	// Away since: the request may not have reached the device
	if (yield_if_away())
		return;
	mmce.wait = WAIT_SECTOR;
	wait_ready();
}

static void NO_TAIL_CALLS start_request(OSAlarm *alarm, OSContext *context)
{
	mmce_request *req = mmce.active;

	if (!req)
		return;

	// EXILock masks the game's device interrupt, so sample it first
	bool native_card = !EXCLUSIVE && (exi_regs[0] & 0x1);
	// Busy: try again a while later. The lock's unlock queue holds one
	// callback per device and three in all: the patch stays out of it, so that
	// it cannot crowd out the game's. A game's memory card library may hold
	// the lock until its card unlock is done; Swiss unlocks the device's card
	// before the game starts (mmce_set_game_access_mode()).
	if (!EXILock(exi_channel, exi_lock_device, NULL)) {
		retry_request();
		return;
	}
	mmce.locked = true;

	// Native card busy: its INT may be latched already, then it comes right
	// away. A device away reads busy too: its INT when it is back ends the
	// wait.
	if (native_card && card_busy()) {
		mmce.wait = WAIT_CARD;
		wait_ready();
		return;
	}
	// The removal latch blocks selects. A game that listens for it takes it
	// (send_request() then finds the device away).
	exi_clear_interrupts(true, false, !(exi_regs[0] & 0x400));

	mmce.buffer = req->buffer;
	if (CACHE)
		mmce.sector = req->sector;
	mmce.offset = req->offset;
	mmce.left = req->length;
	if (!serve_cached(req))
		send_request(req);
}

bool do_read_write_async(void *buffer, uint32_t length, uint32_t offset, uint64_t sector, bool write, frag_callback callback)
{
	// Writes come from the emulated memory card, a sector at a time
	if (write && !WRITE)
		return false;

	uint32_t first = (uint32_t)sector + offset / SECTOR_SIZE;
	offset %= SECTOR_SIZE;
	length = MIN(length, BATCH_SIZE - offset);

	unsigned level = disable_interrupts();
	for (int i = 0; i < QUEUE_SIZE; i++) {
		mmce_request *req = &mmce.queue[i];
		if (!req->callback) {
			*req = (mmce_request){ buffer, first, length, offset, write, callback };
			if (!mmce.active) {
				mmce.active = req;
				start_request(NULL, NULL);
			}
			restore_interrupts(level);
			return true;
		}
	}
	restore_interrupts(level);
	return false;
}

void reset_device(void)
{
	OSCancelAlarm(&mmce.alarm);
	mask_interrupts(OS_INTERRUPTMASK(ready_interrupt) | (POLL_DMA ? 0 : OS_INTERRUPTMASK(tc_interrupt)));
	mmce.active = NULL;
	if (CACHE)
		mmce.cached_sector = ~0;
	for (int i = 0; i < QUEUE_SIZE; i++)
		mmce.queue[i].callback = NULL;
	// Its INT and DMA are the patch's only during a request
	if (mmce.locked) {
		exi_clear_interrupts(true, true, false);
		release_lock();
	}
}
