// Convert cell positions and game ticks to display coordinates. Horizontal
// positions retain half-pixel precision until the sprite is placed.

#include "dx_actor.h"

typedef struct Calc
{
	int x2, y;
	byte frame, off, hidden;
} Calc;
#pragma bss(dx_main_state)
DXActors dx_actors;
DXActorsIn dx_actor_input;
static Calc work;
#pragma bss(bss)

static const int delta[4] = {-22, -1, 1, 22};

static const int col_x2[22] = {-16, 0,   16,  32,  48,  64,  80,  96,  112, 128, 144,
                               160, 176, 192, 208, 224, 240, 256, 272, 288, 304, 320};
static const byte row_y[23] = {1,   1,   11,  21,  31,  41,  51,  61,  71,  81,  91, 101,
                               111, 121, 131, 141, 151, 161, 171, 181, 191, 201, 211};

#pragma section(dx_main_ro, 0)
#pragma section(dxvideo_scene, 0)
#pragma data(dx_main_ro)
static const byte phase3[72] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5,
                                6, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
                                8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
                                8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8};
#pragma data(dxvideo_scene)
static const byte vertical[65] = {0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 3, 3,
                                  3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6,
                                  6, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 10};
#pragma data(data)

static int half_floor(int v)
{
	return v < 0 ? -(int)(((word)-v + 1) >> 1) : v >> 1;
}

static bool valid(byte dying)
{
	if (!dx_actor_input.cells || dx_actor_input.guards > DX_ACTOR_GUARDS ||
	    dx_actor_input.speed < 1 || dx_actor_input.speed > 3 || dx_actor_input.frac > 7)
		return false;
	for (byte i = 0; i <= dx_actor_input.guards; i++)
		if (dx_actor_input.actor[i].cell >= 506 || dx_actor_input.actor[i].dir > 3 ||
		    (dx_actor_input.actor[i].remaining > 7 && (i || !dying)))
			return false;
	return true;
}

static void cell_rc(DXActorCache *k, word cell)
{
	if (k->cell == 0xffff)
	{
		word n = cell;
		k->row = 0;
		while (n >= 22)
		{
			n -= 22;
			k->row++;
		}
		k->col = (byte)n;
	}
	else if (cell == k->cell + 1 && k->col < 21)
		k->col++;
	else if (cell + 1 == k->cell && k->col)
		k->col--;
	else if (cell == k->cell + 22)
		k->row++;
	else if (cell + 22 == k->cell)
		k->row--;
	else
	{
		word n = cell;
		k->row = 0;
		while (n >= 22)
		{
			n -= 22;
			k->row++;
		}
		k->col = (byte)n;
	}
	k->cell = cell;
}

static void calc(byte i)
{
	Calc *o = &work;
	DXActorCache *k = dx_actors.cache + i;
	const DXActorIn *a = dx_actor_input.actor + i;
	if (a->cell != k->cell)
		cell_rc(k, a->cell);
	if (a->stamp != k->seen)
	{
		k->seen = a->stamp;
		k->stamp = a->stamp;
		k->period =
		    i ? (dx_actor_input.speed < dx_actors.speed ? dx_actor_input.speed : dx_actors.speed)
			  : 1;
		k->dir = a->dir;
	}
	byte diff = dx_actor_input.jiffy - k->stamp;
	byte age;
	if (diff & 0x80)
		age = 0;
	else if (diff >= 8)
	{
		k->stamp = dx_actor_input.jiffy - 8;
		age = 64 + dx_actor_input.frac;
	}
	else
		age = (diff << 3) + dx_actor_input.frac;
	byte sub;
	if (k->period == 1)
		sub = age;
	else if (k->period == 2)
		sub = age >> 1;
	else
		sub = phase3[age];
	if (sub > 8)
		sub = 8;

	byte step = 7 - a->remaining;
	byte n = 64 - ((step << 3) + sub);
	o->x2 = col_x2[k->col];
	o->y = row_y[k->row];
	if (k->dir == 0 || k->dir == 3)
	{
		o->off = vertical[n];
		o->y += k->dir == 0 ? o->off : -(int)o->off;
	}
	else
	{
		o->off = n >> 2;
		o->x2 += k->dir == 1 ? o->off : -(int)o->off;
	}
	byte stand = !a->remaining && age >= (byte)((k->period << 3) + 4);
	o->frame = (a->dir << 2) + (stand ? 1 : (step >> 1));
	o->hidden =
	    dx_actor_input.hole && (a->cell == 370 || (o->off && (int)a->cell - delta[k->dir] == 370));
}

void dx_actor_start(void)
{
	dx_actors.speed = dx_actor_input.speed;
	dx_actors.dying = 0;
	dx_actors.age = 0;
	dx_actors.catcher = 0;
	dx_actors.player_x2 = 0;
	dx_actors.player_y = 0;
	for (byte i = 0; i < DX_ACTOR_SLOTS; i++)
	{
		DXActorCache *k = dx_actors.cache + i;
		k->cell = 0xffff;
		k->row = k->col = 0;
		k->seen = dx_actor_input.actor[i].stamp;
		k->stamp = dx_actor_input.jiffy - 8;
		k->period = i ? dx_actor_input.speed : 1;
		k->dir = dx_actor_input.actor[i].dir;
		dx_actors.out[i].visible = 0;
	}
	dx_actor_frame();
}

static int lerp8(int from, int to, byte k)
{
	int v = (to - from) * (int)k;
	return from + (v < 0 ? -(int)(((word)-v + 7) >> 3) : v >> 3);
}

bool dx_actor_frame(void)
{
	if (!valid(dx_actors.dying))
		return false;
	Calc *o = &work;
	for (byte i = 0; i <= dx_actor_input.guards; i++)
	{
		DXActorOut *out = dx_actors.out + i;
		if (!i && dx_actors.dying)
		{
			o->x2 = dx_actors.death_x2;
			o->y = dx_actors.death_y;
			o->hidden = 0;
			out->frame = dx_actors.death_frame;
		}
		else
		{
			calc(i);
			out->frame = (i ? DX_GUARD : (dx_actor_input.carry ? DX_CARRY : DX_THIEF)) + o->frame;
			if (!i)
			{
				dx_actors.player_x2 = o->x2;
				dx_actors.player_y = o->y;
			}
			if (i && dx_actors.dying && i == dx_actors.catcher)
			{
				byte k = dx_actors.age > 8 ? 8 : dx_actors.age;
				byte k1 = k > 4 ? 8 : k << 1;
				byte k2 = k > 4 ? (k - 4) << 1 : 0;
				if (dx_actors.death_x2 == dx_actors.catch_x2 ||
				    dx_actors.death_y == dx_actors.catch_y)
					k1 = k2 = k;
				o->x2 = lerp8(dx_actors.catch_x2, dx_actors.death_x2, dx_actors.x_first ? k1 : k2);
				o->y = lerp8(dx_actors.catch_y, dx_actors.death_y, dx_actors.x_first ? k2 : k1);
				out->frame = DX_CATCH + dx_actor_input.actor[i].dir;
			}
		}
		out->x = half_floor(o->x2);
		out->y = o->y;
		out->visible = !o->hidden;
	}
	for (byte i = dx_actor_input.guards + 1; i < DX_ACTOR_SLOTS; i++)
	{
		dx_actors.out[i].visible = 0;
		dx_actors.cache[i].stamp = dx_actor_input.jiffy - 8;
	}
	dx_actors.speed = dx_actor_input.speed;
	if (dx_actors.dying && dx_actors.age < 255)
		dx_actors.age++;
	return true;
}

static bool feet_free(int x2, int y)
{
	int yf = y + 14;
	if (x2 < 0 || yf < 0)
		return false;
	byte r = 0;
	if (yf >= 6)
	{
		yf -= 6;
		r = 1;
		while (yf >= 10)
		{
			yf -= 10;
			r++;
		}
	}
	int cl = 1;
	while (x2 >= 16)
	{
		x2 -= 16;
		cl++;
	}
	int ch = cl + (x2 != 0);
	if (r > 22 || ch > 21)
		return false;
	const byte *p = dx_actor_input.cells + (word)r * 22 + cl;
	return *p != 0x5c && p[ch - cl] != 0x5c;
}

void dx_actor_death(byte x)
{
	if (x > 15)
		return;
	if (x == 15)
	{
		dx_actors.dying = 1;
		dx_actors.age = 0;
		dx_actors.death_x2 = dx_actors.player_x2;
		dx_actors.death_y = dx_actors.player_y;
		word best = 0xffff;
		byte found = 0, dir = 0;
		dx_actors.catcher = 0;

		for (byte i = 1; i <= dx_actor_input.guards && i < DX_ACTOR_SLOTS; i++)
		{
			Calc *o = &work;
			calc(i);
			if (o->hidden)
				continue;
			int dx = o->x2 - dx_actors.death_x2, dy = o->y - dx_actors.death_y;
			if (dx < 0)
				dx = -dx;
			if (dy < 0)
				dy = -dy;
			word dist = (word)dx + (word)dy;
			if (dist < best)
			{
				best = dist;
				found = 1;
				dx_actors.catcher = i;
				dx_actors.catch_x2 = o->x2;
				dx_actors.catch_y = o->y;
				dir = o->off ? dx_actors.cache[i].dir : dx_actor_input.actor[i].dir;
			}
		}
		if (found)
		{
			dx_actors.x_first = dir == 1 || dir == 2;
			byte xok = feet_free(dx_actors.death_x2, dx_actors.catch_y);
			if (xok != feet_free(dx_actors.catch_x2, dx_actors.death_y))
				dx_actors.x_first = xok;
		}
	}
	dx_actors.death_frame = DX_DEATH + ((15 - x) >> 1);
}
