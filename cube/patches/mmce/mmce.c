#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "common.h"
#include "dolphin/exi.h"
#include "dolphin/os.h"
#include "frag.h"
#include "interrupt.h"
#include "mmce.h"

#ifndef QUEUE_SIZE
#define QUEUE_SIZE			2
#endif
#define SECTOR_SIZE			512
// Sectors per request
#define BATCH_SECTORS		8
#ifndef WRITE
#define WRITE				write
#endif

#define exi_cpr				(*(u8*)VAR_EXI_CPR)
#define exi_channel			(*(u8*)VAR_EXI_SLOT & 0x3)
#define exi_device			((*(u8*)VAR_EXI_SLOT & 0xC) >> 2)
#define exi_regs			(*(vu32**)VAR_EXI_REGS)

static struct {
	struct {
		void *buffer;
		uint16_t length;
		uint16_t remaining;
		uint16_t offset;
		uint32_t sector;
		bool write;
		frag_callback callback;
	} queue[QUEUE_SIZE], *queued;
	uint32_t last_sector;
	bool card_selected;
	bool card_busy;
	OSAlarm alarm;
} mmce = {
	.last_sector = ~0
};

static void mmce_read_queued(void);
static void tc_interrupt_handler(OSInterrupt interrupt, OSContext *context);

// EXI Functions
static void exi_clear_interrupts(bool exi, bool tc, bool ext)
{
	exi_regs[0] = (exi_regs[0] & (0x3FFF & ~0x80A)) | (ext << 11) | (tc << 3) | (exi << 1);
}

static void exi_select()
{
	exi_regs[0] = (exi_regs[0] & 0x405) | ((exi_cpr << 4) & 0x3F0);
}

static void exi_deselect()
{
	exi_regs[0] &= 0x405;
}

static void exi_imm_write(u32 data, int len)
{
	exi_regs[4] = data;
	exi_regs[3] = ((len - 1) << 4) | (EXI_WRITE << 2) | 1;
	while (exi_regs[3] & 1);
}

static void exi_dma(void *data, int len, int type)
{
	exi_regs[1] = (unsigned long)data;
	exi_regs[2] = len;
	exi_regs[3] = (type << 2) | 3;
}

// The device can only be selected with EXT set and EXTINT clear.
// Clearing EXTINT is up to the game if it has EXTINTMSK set.
static bool exi_removed()
{
	u32 cpr = exi_regs[0];
	return !(cpr & 0x1000) || (cpr & 0xC00) == 0xC00;
}

static void exi_wait_interrupt(OSInterrupt interrupt, OSInterruptHandler handler)
{
	interrupt += 3 * exi_channel;
	set_interrupt_handler(interrupt, handler);
	unmask_interrupts(OS_INTERRUPTMASK(interrupt) & (OS_INTERRUPTMASK_EXI_0 | OS_INTERRUPTMASK_EXI_1));
}

// MMCE Functions
static void mmce_set_alarm(OSTick ticks, OSAlarmHandler handler)
{
	OSCancelAlarm(&mmce.alarm);
	OSSetAlarm(&mmce.alarm, ticks, handler);
}

// EXIUnlock runs callbacks of the game, only call it from an alarm
static void mmce_done_queued(OSAlarm *alarm, OSContext *context)
{
	mmce.queued->callback(mmce.queued->buffer - mmce.queued->length, mmce.queued->length);

	EXIUnlock(exi_channel);

	mmce.queued->callback = NULL;
	mmce.queued = NULL;

	for (int i = 0; i < QUEUE_SIZE; i++)
		if (mmce.queue[i].callback != NULL && (mmce.queued == NULL || mmce.queue[i].length < mmce.queued->length))
			mmce.queued = &mmce.queue[i];

	mmce_read_queued();
}

static void mmce_retry_queued(OSAlarm *alarm, OSContext *context)
{
	EXIUnlock(exi_channel);

	if (!mmce.card_busy)
		mmce_set_alarm(OSMillisecondsToTicks(1), (OSAlarmHandler)mmce_read_queued);
}

static void mmce_next_sector()
{
	uint32_t length = MIN(mmce.queued->remaining, SECTOR_SIZE - mmce.queued->offset);

	if (mmce.queued->sector == mmce.last_sector)
		memcpy(mmce.queued->buffer, VAR_SECTOR_BUF + mmce.queued->offset, length);

	mmce.queued->buffer += length;
	mmce.queued->remaining -= length;
	mmce.queued->offset = 0;
	mmce.queued->sector++;
}

static void exi_interrupt_handler(OSInterrupt interrupt, OSContext *context)
{
	mask_interrupts(OS_INTERRUPTMASK(interrupt) & (OS_INTERRUPTMASK_EXI_0 | OS_INTERRUPTMASK_EXI_1));
	exi_clear_interrupts(true, false, false);

	void *buffer = mmce.queued->buffer;
	bool write = mmce.queued->write;

	if (WRITE && !mmce.queued->remaining) {
		mmce_set_alarm(0, mmce_done_queued);
		return;
	}

	if (mmce.queued->offset || mmce.queued->remaining < SECTOR_SIZE || (uintptr_t)buffer % 32) {
		mmce.last_sector = mmce.queued->sector;
		buffer = VAR_SECTOR_BUF;
		DCInvalidateRange(__builtin_assume_aligned(buffer, 32), SECTOR_SIZE);
	}

	exi_select();
	if (WRITE)
		exi_imm_write(0x8B230000, 2);
	else
		exi_imm_write(0x8B210000, 3);

	exi_clear_interrupts(false, true, false);
	exi_wait_interrupt(OS_INTERRUPT_EXI_0_TC, tc_interrupt_handler);
	exi_dma(buffer, SECTOR_SIZE, WRITE ? EXI_WRITE : EXI_READ);
}

static void tc_interrupt_handler(OSInterrupt interrupt, OSContext *context)
{
	mask_interrupts(OS_INTERRUPTMASK(interrupt) & (OS_INTERRUPTMASK_EXI_0 | OS_INTERRUPTMASK_EXI_1));
	exi_deselect();

	bool write = mmce.queued->write;
	mmce_next_sector();

	if (mmce.queued->remaining || WRITE)
		exi_wait_interrupt(OS_INTERRUPT_EXI_0_EXI, exi_interrupt_handler);
	else
		mmce_set_alarm(0, mmce_done_queued);
}

static void mmce_read_queued(void)
{
	if (mmce.queued == NULL || mmce.card_busy)
		return;

	if (!EXILock(exi_channel, exi_device, (EXICallback)mmce_read_queued))
		return;

	bool write = mmce.queued->write;

	if (mmce.queued->sector == mmce.last_sector) {
		if (WRITE)
			mmce.last_sector = ~0;
		else
			mmce_next_sector();
	}
	if (!mmce.queued->remaining) {
		mmce_set_alarm(0, mmce_done_queued);
		return;
	}

	uint32_t sector = mmce.queued->sector;
	uint32_t count = (mmce.queued->offset + mmce.queued->remaining + SECTOR_SIZE - 1) / SECTOR_SIZE;

	exi_clear_interrupts(true, false, !(exi_regs[0] & 0x400));
	exi_select();
	exi_imm_write((WRITE ? 0x8B220000 : 0x8B200000) | (sector >> 16), 4);
	exi_imm_write((sector << 16) | count, 4);
	exi_deselect();

	if (exi_removed()) // Card switch can potentially be in flight. if so, retry
		mmce_set_alarm(0, mmce_retry_queued);
	else
		exi_wait_interrupt(OS_INTERRUPT_EXI_0_EXI, exi_interrupt_handler);
}

bool do_read_write_async(void *buffer, uint32_t length, uint32_t offset, uint64_t sector, bool write, frag_callback callback)
{
	sector = offset / SECTOR_SIZE + sector;
	offset = offset % SECTOR_SIZE;
	length = MIN(length, BATCH_SECTORS * SECTOR_SIZE - offset);

	for (int i = 0; i < QUEUE_SIZE; i++) {
		if (mmce.queue[i].callback == NULL) {
			mmce.queue[i].buffer = buffer;
			mmce.queue[i].length = length;
			mmce.queue[i].remaining = length;
			mmce.queue[i].offset = offset;
			mmce.queue[i].sector = sector;
			mmce.queue[i].write = WRITE;
			mmce.queue[i].callback = callback;

			if (mmce.queued == NULL) {
				mmce.queued = &mmce.queue[i];
				mmce_read_queued();
			}
			return true;
		}
	}

	return false;
}


static void card_done(OSAlarm *alarm, OSContext *context)
{
	mmce.card_busy = false;
	mmce_read_queued();
}

void mmce_sniff_select(unsigned chan, unsigned dev)
{
	if (chan == exi_channel && dev)
		mmce.card_selected = dev & (1 << EXI_DEVICE_0);
}

void mmce_sniff_transfer(unsigned chan, uint32_t data)
{
	if (chan != exi_channel || !mmce.card_selected)
		return;

	mmce.card_selected = false;

	switch (data >> 24) {
		case 0xF1:
		case 0xF2:
		case 0xF4:
			// Keep off the lock until its interrupt, which EXILock would mask
			mmce.card_busy = true;
			// If 0x89 is not received until the next 2 seconds call card_done as it might have been lost
			mmce_set_alarm(OSSecondsToTicks(2), card_done);
			break;
		case 0x89:
			if (mmce.card_busy) {
				OSCancelAlarm(&mmce.alarm);
				card_done(NULL, NULL);
			}
			break;
	}
}
