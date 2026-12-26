#ifndef RFK_DX_VIEW_H
#define RFK_DX_VIEW_H
#include <atari/types.h>

#define DX_HUD_SPLASH 0
#define DX_HUD_TITLE 1
#define DX_HUD_GAME 2
#define DX_HUD_BONUS 3
#define DX_HUD_OVER 4

void dx_pump(void);
word dx_frame_now(void);
void dx_wait_frame(void);
byte dx_raw_joy(void);
byte dx_raw_key(void);

void dx_view_page_open(void);
void dx_view_page_show(void);
void dx_view_putchar(byte cx, byte line, byte ch, byte color);

void dx_view_clear_band(byte first_line, byte height);
void dx_view_hide(void);
void dx_view_hud_mode(byte mode);
void dx_view_hud_frame(void);

void dx_view_border(byte color);
extern byte dx_title_on;
void dx_title_enter(void);
void dx_title_leave(void);
#endif
