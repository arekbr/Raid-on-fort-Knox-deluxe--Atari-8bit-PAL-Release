#ifndef RFK_LOGIC_H
#define RFK_LOGIC_H
#define RFK_MAX_GUARDS 3

#define SFX_NONE 0
#define SFX_STEP 1
#define SFX_PICKUP 2
#define SFX_DEPOSIT 3
#define SFX_DEATH 4
#define SFX_BONUS 5
#define SFX_OVER 6

extern char shadow[506];
#define CELL(r, c) (shadow + (unsigned)((r) * 22 + (c)))

extern volatile char vsnd[5];
extern volatile char sfx_req;

extern volatile char joystick;
extern volatile char jiffy;
extern volatile char keycode;
extern volatile char tm[4];

extern volatile char tick_mask;
extern volatile char tick_late;

#include "zclock.h"

void eng_poll(void);

extern char *pp;
extern volatile char player_color;
extern char *gpos[8];
extern char gdir[8];
extern char gphase[8];
extern char carry, pcount, pdir;

extern volatile char dx_step_live;
void dx_step_owed(void);
extern signed char lives;
extern char maze_index, vault_index;

#define MAZE_PACKED 45
extern char maze_slot[MAZE_PACKED];
#define MAZE_WALL(r, c)                                                                            \
	((maze_slot[(((r) - 2) * 20 + (c) - 1) >> 3] >> ((((r) - 2) * 20 + (c) - 1) & 7)) & 1)
extern char vault[3];
extern char sirenpos, extra_latch;
extern char bar, level, gspeed, barperiod, digit, nguards;
extern char score_line[26];

extern char p_jiffy;
extern char g_jiffy[8];

extern volatile char demo_on, demo_abort, demo_joy, demo_fire;

void game_pass(void);

void logic_main(void);

void ui_splash(void);
void ui_title(void);
void ui_level_start(void);
void ui_bonus(void);
void ui_death_step(char x);
void ui_over(void);
void ui_idle(void);
void ui_count_step(void);

void ui_getin(void);

#pragma compile("logic.c")

#endif
