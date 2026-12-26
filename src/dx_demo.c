// The demo drives the same input and collision code as a human player.
// A breadth-first search supplies distances to the shaft and each vault.

#include "dx_demo.h"
#include "logic.h"

#define DX_CELLS 506
#define DX_SPACE 0x20
#define DX_WALL 0x5c
#define DX_UNREACH 255
#define DX_SHAFT 41
#define DX_VAULT 201
#define DX_NEAR_PENALTY 40

volatile byte dx_demo_go;
volatile word dx_demo_max = 3000;
word dx_demo_t;
#pragma bss(vwork)
DXDemoWorkspace dx_demo_workspace;
#pragma bss(bss)
static word *queue0;
static byte bfs_busy;
static byte built = 255;
static byte ingame, waiting, saved_ok;
static byte saved[5];
static word last_frame;

static const signed char neighbor[4] = {-22, -1, 1, 22};
static const byte joybit[4] = {1, 4, 8, 2};

static void pump(void)
{
	dx_demo_pump();
}

static __noinline bool queue_valid(word a)
{
	if (a == 0)
		return false;
	if (a & 1)
		return false;
	if (a > 0xff00)
		return false;
	return true;
}

bool dx_demo_queue(word *storage)
{
	if (ingame || bfs_busy)
		return false;
	if (!queue_valid((word)storage))
		return false;
	queue0 = storage;
	return true;
}

// Borrowing invalidates all cached fields. A search already in progress owns its queue.
byte *dx_demo_borrow(void)
{
	if (bfs_busy)
		return 0;
	ingame = 0;
	built = 255;
	demo_joy = 255;
	return dx_demo_workspace.data.workspace;
}

#define DX_RING_MASK 127

// Check the storage bounds and pump the game clock between batches of cells.
static bool bfs(byte *field, word goal)
{
	for (word i = 0; i < DX_CELLS; i++)
	{
		field[i] = DX_UNREACH;
		if (!(i & 31))
			pump();
	}
	field[goal] = 0;
	byte head = 0, tail = 1;
	queue0[0] = goal;
	while (head != tail)
	{
		word cell = queue0[head];
		head = (head + 1) & DX_RING_MASK;
		byte distance = field[cell] + 1;
		for (byte direction = 0; direction < 4; direction++)
		{
			word next = cell + (int)neighbor[direction];
			if (next < DX_CELLS && field[next] == DX_UNREACH && shadow[next] != DX_WALL)
			{
				byte after = (tail + 1) & DX_RING_MASK;
				if (after == head)
					return false;
				queue0[tail] = next;
				tail = after;
				field[next] = distance;
			}
		}
		pump();
	}
	return true;
}

static byte near_guard(word cell)
{
	for (byte guard = 0; guard != nguards; guard++)
	{
		int distance = (int)(gpos[guard] - shadow) - (int)cell;
		if (distance < 0)
			distance = -distance;
		if (distance <= 2 || (distance >= 21 && distance <= 23) || distance == 44)
			return 1;
	}
	return 0;
}

static void bot(void)
{
	word here = (word)(pp - shadow);
	word goal;
	byte *field;
	byte goal_direction;
	if (carry)
	{
		field = dx_demo_fields[3];
		goal = DX_SHAFT;
		goal_direction = 0;
	}
	else
	{
		byte best = 255, distance = 0;
		for (byte vault_id = 0; vault_id < 3; vault_id++)
			if (vault[vault_id] && (best == 255 || dx_demo_fields[vault_id][here] < distance))
			{
				best = vault_id;
				distance = dx_demo_fields[vault_id][here];
			}
		if (best == 255)
		{
			demo_joy = 255;
			return;
		}
		field = dx_demo_fields[best];
		goal = DX_VAULT + 44u * best;
		goal_direction = 2;
	}
	if (here == goal || (goal_direction == 2 && here > goal && here <= goal + 3))
	{
		demo_joy = 255 ^ joybit[goal_direction];
		return;
	}
	byte pick = 255;
	word cost = 65535;
	for (byte step = 0; step < 4; step++)
	{
		byte direction = step;
		word next = here + (int)neighbor[direction];
		if (next >= DX_CELLS || shadow[next] != DX_SPACE || field[next] == DX_UNREACH)
			continue;
		word score = field[next];
		if (near_guard(next))
			score += DX_NEAR_PENALTY;
		if (score < cost)
		{
			cost = score;
			pick = direction;
		}
	}

	if (pick == 255)
	{
		demo_joy = 255;
		return;
	}
	demo_joy = 255 ^ joybit[pick];
}

void dx_demo_init(void)
{
	queue0 = nullptr;
	bfs_busy = 0;
	saved_ok = 0;
	ingame = 0;
	waiting = 0;
	dx_demo_go = 0;
	dx_demo_t = 0;
	last_frame = 0;
	built = 255;
}

void dx_demo_start(void)
{
	for (byte i = 0; i < 5; i++)
		saved[i] = score_line[8 + i];
	saved_ok = 1;
	dx_demo_t = 0;
	ingame = 0;
	waiting = 1;
	demo_abort = 0;
	demo_fire = 0;
	demo_joy = 255;
	demo_on = 1;
	dx_demo_go = 1;
}

void dx_demo_restore(void)
{
	waiting = 0;
	dx_demo_go = 0;
	if (saved_ok)
	{
		saved_ok = 0;
		for (byte i = 0; i < 5; i++)
			score_line[i] = saved[i];
	}
}

void dx_demo_level(void)
{
	if (bfs_busy)
		return;
	if (!queue0)
	{
		ingame = 0;
		built = 255;
		demo_joy = 255;
		return;
	}
	byte maze = maze_index & 3;
	if (maze != built)
	{
		bfs_busy = 1;
		bool complete = bfs(dx_demo_fields[0], DX_VAULT);
		if (complete)
			complete = bfs(dx_demo_fields[1], DX_VAULT + 44);
		if (complete)
			complete = bfs(dx_demo_fields[2], DX_VAULT + 88);
		if (complete)
			complete = bfs(dx_demo_fields[3], DX_SHAFT);
		bfs_busy = 0;
		if (!complete)
		{
			built = 255;
			ingame = 0;
			demo_joy = 255;
			demo_abort = 1;
			return;
		}
		built = maze;
	}
	ingame = 1;
	waiting = 0;
}

void dx_demo_pause(void)
{
	ingame = 0;
	demo_joy = 255;
}

void dx_demo_death(byte step)
{
	ingame = 0;
	demo_joy = 255;
	if (step == 0)
		demo_abort = 1;
}

void dx_demo_frame(word frame)
{
	if (frame == last_frame)
		return;
	last_frame = frame;
	dx_demo_t++;
	if (waiting && !demo_abort)
		dx_demo_go = 1;
	if (dx_demo_t >= dx_demo_max)
	{
		demo_abort = 1;
		return;
	}
	if (ingame && !demo_abort)
		bot();
}
