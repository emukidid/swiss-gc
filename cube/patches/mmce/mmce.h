#ifndef MMCE_H
#define MMCE_H

#include <stdint.h>

// EXI accesses of the game
void mmce_sniff_select(unsigned chan, unsigned dev);
void mmce_sniff_transfer(unsigned chan, uint32_t data);

#endif /* MMCE_H */
