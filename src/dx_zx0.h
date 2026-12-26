// ZX0 classic decoder adapted from John Brandwood (2021), Boost Software License 1.0.
// Uses four zero-page words and modifies its own operands. Call from the foreground.

#ifndef DX_ZX0_H
#define DX_ZX0_H

void dx_zx0_unpack(const unsigned char *src, volatile unsigned char *dst);
#pragma compile("dx_zx0.c")
#endif
