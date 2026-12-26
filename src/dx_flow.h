#ifndef RFK_DX_FLOW_H
#define RFK_DX_FLOW_H
#include <atari/types.h>

extern volatile byte dx_flow_run, dx_flow_page, dx_flow_job;
extern byte dx_flow_active, dx_flow_stage;
extern word dx_flow_t, dx_flow_dur[3];
extern byte dx_flow_records[5][12];

void dx_flow_newgame(void);
void dx_flow_title(void);
void dx_flow_idle(void);
void dx_flow_stop(void);
void dx_flow_intro(void);
void dx_flow_bonus(void);
void dx_flow_over(void);

#pragma compile("dx_flow.c")
#endif
