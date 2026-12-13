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
// Writes need the device in exclusive mode (Swiss's emulated memory card): its
// own memory card is off then, and it stays on the bus
#define EXCLUSIVE			WRITE
#define SECTOR_SIZE			512
// Yield EXI and check for small queued requests at each batch boundary
#define BATCH_SIZE			(8 * SECTOR_SIZE)
// Busy, program/erase completion or error
#define CARD_IO_STATUS		0x9E

#define exi_cpr				(*(u8*)VAR_EXI_CPR)
#define exi_channel			(*(u8*)VAR_EXI_SLOT & 0x3)
#define exi_regs			(*(vu32**)VAR_EXI_REGS)
// The game's EXIDetach refuses while device 0 holds the lock, which leaves a card
// probe that found it locked attached and the memory card looking absent. The
// lock's unlock queue has one waiter per device: device 1 (RTC/SRAM) never
// queues one, device 2 does (EXIGetID of SP1).
#define exi_lock_device		EXI_DEVICE_1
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
	WAIT_CARD,		// The game's program/erase completed
	WAIT_AWAY		// The device is back
};

static struct {
	mmce_request queue[QUEUE_SIZE], *active;
	OSAlarm alarm;
	uint8_t wait;
	uint32_t cached_sector;
	uint16_t transferred;
	bool locked;
	bool dma_active;
	bool bounce;
	bool cache_valid;
} mmce;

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

// The FlipperMCE drops its presence line while it switches memory card images,
// never in exclusive mode. Commands sent meanwhile are lost, and it raises INT
// when it is back.
static bool mmce_present()
{
	return EXCLUSIVE || (exi_regs[0] & 0x1000);
}

static bool mmce_reconnected()
{
	return !EXCLUSIVE && (exi_regs[0] & 0x1800) != 0x1000;
}

// Native CARD releases EXI while a program or erase is pending. Its completion
// shares INT with MMCE and belongs to the game. Not in exclusive mode, where
// the device's memory card is off.
static bool card_busy()
{
	if (mmce_ready())
		return true;

	exi_selectcard();
	exi_imm_write(0x83000000, 2);
	uint8_t status = exi_imm_read(1);
	exi_deselect();
	return (status & CARD_IO_STATUS) || mmce_ready();
}

static uint32_t block_sector()
{
	return mmce.active->sector + (mmce.active->offset + mmce.transferred) / SECTOR_SIZE;
}

static uint16_t block_offset()
{
	return (mmce.active->offset + mmce.transferred) % SECTOR_SIZE;
}

static uint16_t block_length()
{
	return MIN(mmce.active->length - mmce.transferred, SECTOR_SIZE - block_offset());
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
	frag_callback callback = mmce.active->callback;
	// Keep the queue running while making room for the callback's continuation
	mmce.active->callback = NULL;

	release_lock();
	callback(buffer, mmce.transferred);
	next_request();
}

static void complete_request()
{
	OSSetAlarm(&mmce.alarm, 0, finish_request);
}

static void restart_locked(OSAlarm *alarm, OSContext *context)
{
	release_lock();
	// The game's program/erase completed: its handler takes the INT now that
	// it is unmasked again, lock once that had its turn
	if (mmce.wait == WAIT_CARD) {
		mmce.wait = WAIT_SECTOR;
		OSSetAlarm(&mmce.alarm, 0, start_request);
		return;
	}
	start_request(NULL, NULL);
}

// The device went away during the request, or is back, or the game's
// program/erase completed: start it over, unlocking from an alarm as in
// finish_request()
static void restart_request()
{
	mmce.cache_valid = false;
	OSSetAlarm(&mmce.alarm, 0, restart_locked);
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
	void *buffer = req->buffer + mmce.transferred;

	mmce.bounce = block_length() != SECTOR_SIZE || (uintptr_t)buffer % 32;
	if (mmce.bounce) {
		if (write)
			memcpy(VAR_SECTOR_BUF, buffer, SECTOR_SIZE);
		mmce.cache_valid = false;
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
	mmce.dma_active = true;
	set_interrupt_handler(tc_interrupt, transfer_complete);
	unmask_interrupts(OS_INTERRUPTMASK(tc_interrupt));
	exi_regs[3] = ((write ? EXI_WRITE : EXI_READ) << 2) | 3;
}

// The patch owns the device's interrupt only while it holds the EXI lock,
// where the game keeps its own handler masked.
static void ready_interrupt_handler(OSInterrupt interrupt, OSContext *context)
{
	mask_interrupts(OS_INTERRUPTMASK(interrupt));
	// The game's INT stays latched for its handler
	if (mmce.wait != WAIT_CARD)
		mmce_clear_ready();
	if (mmce.wait == WAIT_CARD || mmce.wait == WAIT_AWAY || mmce_reconnected())
		restart_request();
	else if (WRITE && mmce.wait == WAIT_WRITE_ACK)
		complete_request();
	else
		start_dma(mmce.active);
}

static void transfer_complete(OSInterrupt interrupt, OSContext *context)
{
	mmce_request *req = mmce.active;
	uint16_t length = block_length();

	mask_interrupts(OS_INTERRUPTMASK(interrupt));
	exi_deselect();
	mmce.dma_active = false;

	if (mmce_reconnected()) {
		restart_request();
		return;
	}
	if (WRITE && req->write) {
		// The device acknowledges the payload after deselect
		mmce.transferred = length;
		mmce.wait = WAIT_WRITE_ACK;
		wait_ready();
		return;
	}

	if (mmce.bounce) {
		memcpy(req->buffer + mmce.transferred, VAR_SECTOR_BUF + block_offset(), length);
		mmce.cached_sector = block_sector();
		mmce.cache_valid = true;
	}
	mmce.transferred += length;
	if (mmce.transferred == req->length)
		complete_request();
	else
		wait_ready();
}

// A read starts with the sector an earlier partial read left in the buffer.
// Returns true if that was all of it.
static bool serve_cached(mmce_request *req)
{
	if (WRITE && req->write) {
		if (mmce.cached_sector == req->sector)
			mmce.cache_valid = false;
		return false;
	}
	if (!mmce.cache_valid || mmce.cached_sector != req->sector)
		return false;

	mmce.transferred = block_length();
	memcpy(req->buffer, VAR_SECTOR_BUF + req->offset, mmce.transferred);
	if (mmce.transferred != req->length)
		return false;
	// Completion may submit another read. Return from enqueue first.
	complete_request();
	return true;
}

static void send_request(mmce_request *req)
{
	uint32_t sector = block_sector();
	uint32_t count = (req->length - mmce.transferred + block_offset() + SECTOR_SIZE - 1) / SECTOR_SIZE;

	exi_select();
	exi_imm_write((WRITE && req->write ? 0x8B220000 : 0x8B200000) | (sector >> 16), 4);
	exi_imm_write((sector << 16) | count, 4);
	exi_deselect();
	mmce.wait = WAIT_SECTOR;
	wait_ready();
}

static void start_request(OSAlarm *alarm, OSContext *context)
{
	mmce_request *req = mmce.active;

	if (!req)
		return;

	// EXILock masks the game's device interrupt, so sample it first
	bool native_card = !EXCLUSIVE && (exi_regs[0] & 0x1);
	// Busy: called again from the holder's EXIUnlock
	if (!EXILock(exi_channel, exi_lock_device, (EXICallback)(void (*)(void))start_request))
		return;
	mmce.locked = true;

	// Away: it pulses INT when it is back (the game's card probe may have
	// taken EXTINT by then). Native card busy: its INT may be latched
	// already, then it comes right away.
	if (!mmce_present()) {
		mmce.wait = WAIT_AWAY;
		wait_ready();
		return;
	}
	if (native_card && card_busy()) {
		mmce.wait = WAIT_CARD;
		wait_ready();
		return;
	}
	exi_clear_interrupts(true, false, true);

	mmce.transferred = 0;
	if (!serve_cached(req))
		send_request(req);
}

bool do_read_write_async(void *buffer, uint32_t length, uint32_t offset, uint64_t sector, bool write, frag_callback callback)
{
	if (!length || !callback || (write && (!WRITE || length != SECTOR_SIZE || offset % SECTOR_SIZE)))
		return false;

	uint32_t skip = offset / SECTOR_SIZE;
	offset %= SECTOR_SIZE;
	length = MIN(length, BATCH_SIZE - offset);
	if (sector > UINT32_MAX - skip - (offset + length - 1) / SECTOR_SIZE)
		return false;

	unsigned level = disable_interrupts();
	for (int i = 0; i < QUEUE_SIZE; i++) {
		mmce_request *req = &mmce.queue[i];
		if (!req->callback) {
			*req = (mmce_request){ buffer, sector + skip, length, offset, write, callback };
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
	mask_interrupts(OS_INTERRUPTMASK(ready_interrupt));
	if (mmce.dma_active) {
		mask_interrupts(OS_INTERRUPTMASK(tc_interrupt));
		exi_clear_interrupts(false, true, false);
		mmce.dma_active = false;
	}
	mmce.active = NULL;
	mmce.cache_valid = false;
	for (int i = 0; i < QUEUE_SIZE; i++)
		mmce.queue[i].callback = NULL;
	if (mmce.locked) {
		mmce_clear_ready();
		release_lock();
	}
}
