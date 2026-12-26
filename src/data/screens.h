// The three character layouts use classic ZX0 streams.

#ifndef DX_SCREENS_ZX0_H
#define DX_SCREENS_ZX0_H
static const unsigned char scr_splash_zx0[] = {
#embed "../../assets/splash.zx0"
};
#pragma data(dx_main_ro)
static const unsigned char scr_title_zx0[] = {
#embed "../../assets/menu.zx0"
};
#pragma data(data)
#pragma data(dx_main_ro)
static const unsigned char scr_anchor_zx0[] = {
#embed "../../assets/frame.zx0"
};
#pragma data(data)
#endif
