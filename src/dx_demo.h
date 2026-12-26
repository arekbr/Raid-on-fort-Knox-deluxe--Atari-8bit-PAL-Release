#ifndef RFK_DX_DEMO_H
#define RFK_DX_DEMO_H

#include <atari/types.h>

extern volatile byte dx_demo_go;
extern volatile word dx_demo_max;
extern word dx_demo_t;

typedef struct DXDemoWorkspace
{
	union
	{
		byte fields[4][506];
		byte workspace[2040];
	} data;
} DXDemoWorkspace;
extern DXDemoWorkspace dx_demo_workspace;
#define dx_demo_fields (dx_demo_workspace.data.fields)

bool dx_demo_queue(word *storage);

byte *dx_demo_borrow(void);

void dx_demo_init(void);
void dx_demo_start(void);
void dx_demo_restore(void);
void dx_demo_level(void);
void dx_demo_pause(void);
void dx_demo_death(byte step);
void dx_demo_frame(word frame);

void dx_demo_pump(void);

#pragma compile("dx_demo.c")

#endif
