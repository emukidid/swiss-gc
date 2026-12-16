#ifndef MMCE_H
#define MMCE_H

#include <stdint.h>

// The MMCE is also the game's memory card. The EXI emulation reports what the
// game does on the bus, so that the patch sees its memory card commands: the
// devices a select adds, then each transfer's control and immediate data
// registers before it starts.
void mmce_sniff_select(unsigned chan, unsigned devices);
void mmce_sniff_transfer(unsigned chan, uint32_t cr, uint32_t data);

#endif /* MMCE_H */
