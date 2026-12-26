#ifndef RFK_ZCLOCK_H
#define RFK_ZCLOCK_H

#include <atari/types.h>

extern byte zc_now_f, zc_now_g;
extern word zc_now_l;

extern byte zc_nx_f, zc_nx_g, zc_nx_fr;
extern word zc_nx_l;

extern byte zc_hgap;

extern byte zc_lp_f, zc_lp_g;
extern word zc_wait_l;

void zc_start(void);
void zc_now(void);
void zc_sample(void);
bool zc_due(void);
void zc_adv(void);
void zc_tick(void);

void zc_sweep_begin(void);
void zc_sweep_next(void);
bool zc_sweep_reached(void);

#pragma compile("zclock.c")

#endif
