// Compress the maze into junctions and corridors. Each guard reads the last
// complete distance field while the next one is computed in small steps.

#include "pursuit.h"
#define PURSUIT_WORK_ADDR 0x0d00
#include "logic.h"
#include <string.h>

#define NONE 255
#define SPACE 0x20
#define MAX_JUNCTIONS 64
#define MAX_PATHS 64
#define MAX_PATH_LENGTH 31
#define SETTLE 3
#define SEARCH_BUDGET 64
#define NOCELL 0xffff
#define START_MARK 0xfe

// Cell information and the node and edge tables share the demo memory at $0D00.
typedef struct PursuitWorkspace
{
	char cinfo[506];
	char coff[506];
	char ea[MAX_PATHS], eb[MAX_PATHS], el[MAX_PATHS];
	char an[4 * MAX_JUNCTIONS], al[4 * MAX_JUNCTIONS];
	char dist[2][MAX_JUNCTIONS];
	char bnext[MAX_JUNCTIONS], bprev[MAX_JUNCTIONS];
	char bhead[32];
	char s_front, s_live, s_cur_d, s_nm, s_ne, s_tick, s_lfsr;
	unsigned s_back_target, s_ring0, s_ring1;
	char s_tgt_e[2], s_tgt_o[2];
} PursuitWorkspace;

char guard_index, guard_heading;
unsigned guard_cell;
signed char guard_choice;

#define W ((PursuitWorkspace *)PURSUIT_WORK_ADDR)
#define PURSUIT_BIND() (pursuit_platform_mem() == (char *)PURSUIT_WORK_ADDR)

__zeropage char *D;
__zeropage const char *F;
static char ok, valid;
#define front W->s_front
#define live W->s_live
#define cur_d W->s_cur_d
#define nm W->s_nm
#define ne W->s_ne
#define tick W->s_tick
#define lfsr W->s_lfsr
#define back_target W->s_back_target
#define ring0 W->s_ring0
#define ring1 W->s_ring1
#define tgt_e W->s_tgt_e
#define tgt_o W->s_tgt_o

#pragma section(dx_main_ro, 0)
#pragma data(dx_main_ro)
static const signed char dofs[4] = {-22, -1, 1, 22};
#pragma data(data)

static char deg_at(const char *s)
{
	return (s[-22] == SPACE) + (s[-1] == SPACE) + (s[1] == SPACE) + (s[22] == SPACE);
}

// Degree-two cells lie inside corridors. Measure offsets from the first endpoint.
static void pursuit_graph(void)
{
	nm = ne = 0;
	for (unsigned i = 0; i < 506; i++)
	{
		char v = NONE;
		if (i >= 22 && i < 484 && shadow[i] == SPACE && deg_at(shadow + i) != 2)
		{
			if (nm == MAX_JUNCTIONS)
				return;
			v = nm++;
		}
		W->cinfo[i] = v;
	}
	memset(W->an, NONE, 4 * MAX_JUNCTIONS);
	memset(W->bhead, NONE, 32);
	for (unsigned i = 22; i < 484; i++)
	{
		char u = W->cinfo[i];
		if (u >= MAX_JUNCTIONS)
			continue;
		for (char x = 0; x < 4; x++)
		{
			unsigned c = i + (int)dofs[x];
			if (shadow[c] != SPACE || c < 22 || c >= 484)
				continue;
			char ci = W->cinfo[c], v, len = 1;
			if (ci < MAX_JUNCTIONS)
				v = ci;
			else if (ci != NONE)
			{
				char e = ci - 0x40;
				v = W->ea[e] == u ? W->eb[e] : W->ea[e];
				len = W->el[e];
			}
			else
			{
				if (ne == MAX_PATHS)
					return;
				char e = ne++;
				unsigned prev = i, cur = c;
				while (W->cinfo[cur] == NONE)
				{
					W->cinfo[cur] = 0x40 + e;
					W->coff[cur] = len;
					char y = 0;
					unsigned t;
					do
						t = cur + (int)dofs[y++];
					while (t == prev || shadow[t] != SPACE);
					prev = cur;
					cur = t;
					if (++len > MAX_PATH_LENGTH)
						return;
				}
				v = W->cinfo[cur];
				W->ea[e] = u;
				W->eb[e] = v;
				W->el[e] = len;
			}
			W->an[(char)(x << 6) | u] = v;
			W->al[(char)(x << 6) | u] = len;
		}
	}
	ring0 = ring1 = NOCELL;
	ok = 1;
}

void pursuit_level(void)
{
	ok = valid = 0;
	if (demo_on || !PURSUIT_BIND())
		return;
	live = 0;
	front = 0;
	back_target = NOCELL;
	tick = jiffy;
	lfsr = 0x5a;

	shadow[PURSUIT_START] = 0x5c;
	pursuit_graph();
	shadow[PURSUIT_START] = SPACE;
	W->cinfo[PURSUIT_START] = START_MARK;
}

// Maintain distance buckets so the search can resume on the next game tick.
static void bucket_put(char u, char nd)
{
	char od = D[u];
	if (od != NONE)
	{
		char p = W->bprev[u], n = W->bnext[u];
		if (p == NONE)
			W->bhead[od & 31] = n;
		else
			W->bnext[p] = n;
		if (n != NONE)
			W->bprev[n] = p;
	}
	else
		live++;
	D[u] = nd;
	char k = nd & 31, h = W->bhead[k];
	W->bnext[u] = h;
	W->bprev[u] = NONE;
	if (h != NONE)
		W->bprev[h] = u;
	W->bhead[k] = u;
}

static void field_start(unsigned cell)
{
	char b = front ^ 1;
	D = W->dist[b];
	for (char i = 0; i < nm; i++)
		D[i] = NONE;
	cur_d = 0;
	char ci = W->cinfo[cell];
	if (ci < MAX_JUNCTIONS)
	{
		tgt_e[b] = NONE;
		bucket_put(ci, 0);
	}
	else
	{
		char e = ci - 0x40, o = W->coff[cell];
		tgt_e[b] = e;
		tgt_o[b] = o;
		bucket_put(W->ea[e], o);
		char lb = W->el[e] - o;
		if (lb < D[W->eb[e]])
			bucket_put(W->eb[e], lb);
	}
}

static void field_step(void)
{
	char s = SETTLE;
	while (s && live)
	{
		char d = cur_d, k, u;
		while ((u = W->bhead[k = d & 31]) == NONE)
			d++;
		cur_d = d;
		char n = W->bnext[u];
		W->bhead[k] = n;
		if (n != NONE)
			W->bprev[n] = NONE;
		live--;
		s--;
		char i = u;
		do
		{
			char v = W->an[i];
			if (v != NONE)
			{
				char nd = cur_d + W->al[i];
				if (nd > cur_d && nd < D[v])
					bucket_put(v, nd);
			}
			i += MAX_JUNCTIONS;
		} while (i >= MAX_JUNCTIONS);
	}
}

// Check for a completed field every 16 ticks. Skip search work on a guard turn.
__noinline void pursuit_service(void)
{
	if (!ok)
		return;
	char j = jiffy;
	if (j == tick)
		return;
	if ((char)(j - tick) > 8)
		tick = j - 1;

	char busy = 0;
	if (!tm[1])
		for (char g = 0; g < nguards; g++)
			if (!gphase[g])
				busy = 1;
	while (tick != j)
	{
		tick++;
		lfsr = (lfsr & 1) ? (lfsr >> 1) ^ 0xb8 : lfsr >> 1;
		if (!(tick & 15) && !live)
		{
			if (back_target != NOCELL)
			{
				front ^= 1;
				valid = 1;
			}
			unsigned pc = (unsigned)(pp - shadow);
			if (W->cinfo[pc] != NONE)
			{
				ring0 = ring1;
				ring1 = pc;
			}
			unsigned tg = bar ? pc : ring0;
			back_target = NOCELL;
			if (tg != NOCELL)
			{
				char ci = W->cinfo[tg];
				if (ci == START_MARK)
					valid = 0;
				else if (ci != NONE)
				{
					back_target = tg;
					field_start(tg);
				}
			}
		}
		else if (live && !(busy && tick == j))
			field_step();
	}
}

#pragma data(dx_main_ro)
static const char ord_t[16] = {0, 1, 2, 3, 1, 0, 3, 2, 2, 0, 3, 1, 3, 1, 2, 0};
static const char nofs[4] = {0, 21, 23, 44};
#pragma data(data)

void pursuit_decide(void)
{
	unsigned c = guard_cell;
	char in_start = pp == shadow + PURSUIT_START;

	guard_choice = -1;
	if (!guard_heading && (c == PURSUIT_START + 22 || (in_start && c == PURSUIT_START + 44)))
		guard_choice = 3;

	if (!valid || in_start)
		return;
	if (W->cinfo[c] >= START_MARK)
		return;
	const char *P = W->cinfo + (c - 22), *Q = W->coff + (c - 22), *S = shadow + (c - 22);
	F = W->dist[front];
	char te = tgt_e[front], to = tgt_o[front];
	char cnt = 0, best = NONE, bd = 0;
	char cand[4];
	char ob = guard_heading << 2;
	for (char k = 0; k < 4; k++)
	{
		char x = ord_t[ob + k], y = nofs[x];
		char ci = P[y];
		if (ci >= START_MARK)
			continue;
		char t = S[y];
		if (t != SPACE && (t & 0xc0) != 0x80)
			continue;
		char v;
		if (ci < MAX_JUNCTIONS)
			v = F[ci];
		else
		{
			char e = ci - 0x40, o = Q[y];
			char fa = F[W->ea[e]];
			v = o + fa;
			if (v < fa)
				v = NONE;
			char fb = F[W->eb[e]];
			char vb = (char)(W->el[e] - o) + fb;
			if (vb < fb)
				vb = NONE;
			if (vb < v)
				v = vb;
			if (te == e)
			{
				char w = o > to ? o - to : to - o;
				if (w < v)
					v = w;
			}
		}
		cand[cnt++] = x;
		if (v < best)
		{
			best = v;
			bd = x;
		}
	}
	if (!cnt || best == NONE)
		return;
	if (!bar)
	{
		char g = guard_index;
		char r = lfsr + (char)(g << 6) + (char)(g << 3) - g + (char)c;
		if (r < SEARCH_BUDGET)
		{
			char i = r >> 4;
			while (i >= cnt)
				i -= cnt;
			guard_choice = cand[i];
			return;
		}
	}
	guard_choice = bd;
}
