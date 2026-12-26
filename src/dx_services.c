// Sample actor state against the game clock, then interpolate at PAL frame rate.

#include "dx_services.h"
#include "eng_time.h"
#include "input.h"
#include "logic.h"

static byte live;

static const word phase_limit[7] = {8296, 16591, 24886, 33181, 41476, 49771, 58066};

void dx_services_start(void)
{
	zc_start();
	live = 1;
}

void dx_pump(void)
{
	if (live)
	{
		eng_poll1();
	}
}

word dx_frame_now(void)
{
	zc_now();
	return (word)zc_now_f + ((word)zc_now_g << 8);
}

void dx_wait_frame(void)
{
	word first = dx_frame_now();
	while (dx_frame_now() == first)
	{
		dx_pump();
	}
}

byte dx_raw_joy(void)
{
	return dx_input_joy;
}
byte dx_raw_key(void)
{
	return dx_input_key;
}

byte dx_tick_fraction(void)
{
	zc_now();
	word now = (word)zc_now_f + ((word)zc_now_g << 8);
	word deadline = (word)zc_nx_f + ((word)zc_nx_g << 8);
	word df = deadline - now, remaining;
	if (!df)
	{
		if (zc_nx_l < zc_now_l)
			return 7;
		remaining = zc_nx_l - zc_now_l;
	}
	else if (df == 1)
		remaining = 312 + zc_nx_l - zc_now_l;
	else
		return 7;
	int lines = 259 - (int)remaining;
	if (zc_nx_fr > 57)
		lines--;
	byte fraction = 57 - zc_nx_fr;
	if (lines < 0)
		return 0;
	if (lines >= 227)
		return 7;
	word elapsed = ((word)lines << 8) + fraction;
	byte phase = 0;
	while (phase < 7 && elapsed >= phase_limit[phase])
		phase++;
	return phase;
}

void dx_actor_snapshot(DXActorsIn *s)
{
	s->jiffy = jiffy;
	s->frac = dx_tick_fraction();
	s->cells = (const byte *)shadow;
	s->speed = gspeed;
	s->guards = nguards;
	s->carry = carry;
	s->hole = MAZE_WALL(16, 18);
	s->actor[0].cell = (word)(pp - shadow);
	s->actor[0].dir = pdir;
	s->actor[0].remaining = pcount;
	s->actor[0].stamp = p_jiffy;
	for (byte g = 0; g < DX_ACTOR_GUARDS; g++)
	{
		DXActorIn *a = s->actor + g + 1;
		if (g < nguards)
		{
			a->cell = (word)(gpos[g] - shadow);
			a->dir = gdir[g];
			a->remaining = gphase[g];
			a->stamp = g_jiffy[g];
		}
		else
		{
			a->cell = 0;
			a->dir = 0;
			a->remaining = 0;
			a->stamp = jiffy;
		}
	}
}
