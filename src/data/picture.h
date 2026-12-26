// Packed ANTIC mode E title and per-band palette.

#ifndef DX_TITLE_E_H
#define DX_TITLE_E_H
#define DX_TITLE_E_LINES 184
#define DX_TITLE_E_FLARE 110
static const byte dx_title_e_zx0[] = {
#embed "../../assets/title.zx0"
};
static const byte dx_title_e_pal[75] = {
#embed "../../assets/title-palette.bin"
};
#endif
