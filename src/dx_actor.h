#ifndef RFK_DX_ACTOR_H
#define RFK_DX_ACTOR_H
#include "logic.h"
#include <atari/types.h>

#define DX_ACTOR_GUARDS RFK_MAX_GUARDS

#define DX_ACTOR_SLOTS (DX_ACTOR_GUARDS + 1)

#define DX_THIEF 0
#define DX_CARRY 16
#define DX_GUARD 32
#define DX_CATCH 48
#define DX_DEATH 52

typedef struct DXActorIn
{
	word cell;
	byte dir, remaining, stamp;
} DXActorIn;
typedef struct DXActorsIn
{
	DXActorIn actor[8];
	const byte *cells;
	byte jiffy, frac, speed, guards, carry, hole;
} DXActorsIn;
typedef struct DXActorOut
{
	int x, y;
	byte frame, visible;
} DXActorOut;
typedef struct DXActorCache
{
	word cell;
	byte row, col, seen, stamp, period, dir;
} DXActorCache;
typedef struct DXActors
{
	DXActorCache cache[8];
	DXActorOut out[8];
	int player_x2, player_y, death_x2, death_y, catch_x2, catch_y;
	byte speed, dying, age, death_frame, catcher, x_first;
} DXActors;

extern DXActors dx_actors;
extern DXActorsIn dx_actor_input;
void dx_actor_start(void);

__noinline bool dx_actor_frame(void);

void dx_actor_death(byte x);
#pragma compile("dx_actor.c")
#endif
