// ANTIC display lists, character banks, player/missile graphics and the HUD.
// Only the vertical blank handler switches the display to a completed frame.

#include "dx_video.h"
#include "dx_view.h"
#include "dx_actor.h"
#include "dx_title_model.h"
#include "logic.h"
#include <atari/atari.h>
#include <atari/cscache.h>
#include <atari/pmbatch.h>
#include <atari/pmdirect.h>
#define PM_COMMIT pmd_commit
#define PM_PREPARE() pmd_prepare(&pm, &pf, &pl, PMG_FIRST, PMG_LAST)
#include <atari/ccmono.h>

#define SOFT_COUNT 4
#include <string.h>
#include <oscar.h>
#include "dx_demo.h"

#include "dx_zx0.h"
#pragma section(dxvideo_scene, 0)
#pragma section(dxvideo_title, 0)
#pragma data(dxvideo_scene)

#include "data/scene.h"
#pragma data(dxvideo_title)
#include "data/picture.h"
#pragma data(data)

#define V_NONE 255
#define V_BLANK 2
#define V_BITMAP 3

#define BODY_Y 47

#define PMG_FIRST BODY_Y
#define PMG_LAST (BODY_Y + 200)
#define TITLE_PY(y) ((y) - (BODY_Y - 30))
#define TOP_ROWS 14
#define BOTTOM_ROWS 15

#pragma section(dxvideo_buffers, 0, , , bss)
#pragma bss(dxvideo_buffers)

static volatile byte *va, *vh;
static CCState vc;
static CCEntry history[2 * CC_HISTORY_ENTRIES];
static CCImage cache[SOFT_COUNT];
static byte cache_key[SOFT_COUNT][3];
static byte data_cache[SOFT_COUNT * 96];
#pragma bss(bss)
static struct PMDState pm;
static struct PMDPacket pf;
static struct PMDLayout pl;
#pragma bss(dxvideo_buffers)
static volatile byte dl0[80], dl1[80], dle[256];
#pragma align(dl0, 128)
#pragma align(dl1, 128)
#pragma align(dle, 256)
static volatile byte dlblank[4];

static byte font_block[4];
#pragma align(dlblank, 4)
static volatile byte font_band[26], c0_band[26], c1_band[26], c2_band[26];
#pragma align(font_band, 32)
#pragma align(c0_band, 32)
#pragma align(c1_band, 32)
#pragma align(c2_band, 32)
static volatile byte band, title_raster, footer_band, footer0, footer1, footer2;
static volatile byte pending, front;
static byte mode, scene_map, scene_theme, hud_mode, title_first;
static byte top_split, bottom_split, top_gap, bottom_gap;
static byte drawn[9], gl_phase, gl_vault, gl_cell, gl_pos;
static byte bottom_want[20], bottom_cache[20], top_cache[20], bar_drawn;
static byte bottom_dirty, hud_level, hud_lives, hud_guards;
static volatile byte hscroll_active;
static byte hscroll_footer;
static word last_frame;
static byte page_visible, page_ink[13], commands[8][4], command_n, clear_first, clear_height;
static byte border_override, border_color;
static byte gold_cache[2][9];

static void title_hud(void);
static void hud_rebuild(void);
byte dx_title_on;
volatile byte dx_video_error;
#pragma bss(bss)
#pragma data(dxvideo_scene)
static const byte wide[16] = {0, 1, 4, 5, 16, 17, 20, 21, 64, 65, 68, 69, 80, 81, 84, 85};
static const byte semantic[16] = {0,    12,   0x38, 0x9a, 0x66, 0xc8, 0x84, 0x1c,
                                  0x28, 0x26, 0x3c, 6,    8,    0xca, 0x8c, 10};

static const byte theme_ink[4] = {6, 0x86, 0x68, 0x28};
static const byte bar_partial[4] = {0, 8, 12, 14};
#pragma data(data)

#define HS_WORK ((volatile byte *)dx_demo_workspace.data.workspace)
#define HS_FONT (HS_WORK + 768)
#define HS_NAMES(n) (HS_WORK + (word)(n) * 48)
struct HScroll
{
	byte pending, phase, front;
	word pos;
	int coarse;
};
#define HS ((volatile struct HScroll *)(HS_WORK + 96))
#define HS_TEXT_IDS (HS_WORK + 96 + sizeof(struct HScroll))

// ANTIC scrolls between character boundaries. Refill the hidden line only when a column
// changes.
static void hscroll_produce(byte advance)
{
	if (advance)
	{
		HS->pos++;
		if (HS->pos == 2168)
			HS->pos = 160;
	}
	if (HS->pending != V_NONE)
		return;
	word pos = HS->pos;
	int coarse = pos ? (int)((pos - 1) >> 4) : -1;
	byte next = HS->front;
	if (coarse != HS->coarse)
	{
		next ^= 1;
		int half = coarse * 4 - 40;
		byte i = 0;
		if (half < 0)
		{
			i = (byte)(0 - half);
			if (i > 48)
				i = 48;
			memset((void *)HS_NAMES(next), 64, i);
			half = 0;
		}
		word at = (word)half;
		while (at >= 502)
			at -= 502;
		byte n = 48 - i;
		word available = 502 - at;
		if (available < n)
			n = (byte)available;
		memcpy((void *)(HS_NAMES(next) + i), (const void *)(HS_TEXT_IDS + at), n);
		i += n;
		if (i < 48)
			memcpy((void *)(HS_NAMES(next) + i), (const void *)HS_TEXT_IDS, 48 - i);
		HS->coarse = coarse;
	}
	HS->phase = (byte)(0 - pos) & 15;
	HS->pending = next;
}

// Expand each glyph into two halves. These tables occupy the idle demo workspace.
static bool hscroll_cold(void)
{
	byte *work = dx_demo_borrow();
	if (work != (byte *)HS_WORK)
		return false;
	for (byte c = 0; c < 64; c++)
		for (byte r = 0; r < 8; r++)
		{
			byte v = dx_title_font[(word)c * 8 + r];
			HS_FONT[(word)c * 16 + r] = wide[v >> 4] << 1;
			HS_FONT[(word)c * 16 + 8 + r] = wide[v & 15] << 1;
		}
	for (byte i = 0; i < 251; i++)
	{
		byte c = dx_title_scroll_text[i];
		if (c >= 'A' && c <= 'Z')
			c -= 64;
		else if (c >= 64)
			c = 32;
		HS_TEXT_IDS[(word)i * 2] = c * 2;
		HS_TEXT_IDS[(word)i * 2 + 1] = c * 2 + 1;
	}
	memset((void *)HS, 0, sizeof(struct HScroll));
	HS->pending = V_NONE;
	HS->front = 1;
	HS->coarse = 32767;
	hscroll_produce(0);
	return true;
}

static void idle_pending(void)
{
	while (pending != V_NONE)
		dx_pump();
}

// Wait until ANTIC has passed the rows that the foreground will modify.
static void after_beam(byte first, byte height)
{
	word end = (word)first + height + 1;
	while ((word)antic.vcount * 2 < end)
		dx_pump();
}

static void hud_window(byte first, byte height)
{
	if (first >= 128)
	{
		byte deadline = (first - 128) >> 1;
		if (antic.vcount < deadline)
			return;
	}
	after_beam(first, height);
}

static __noinline void hud_window_one(void)
{
	after_beam(40, 5);
}

static __noinline void hud_window_wide(void)
{
	while (antic.vcount >= 112)
		dx_pump();
	while (antic.vcount < 23)
		dx_pump();
}

static volatile byte *hud_row(byte bottom, byte y)
{
	return vh + (bottom ? 640 : 0) + (word)y * 40 +
	       (y >= (bottom ? bottom_split : top_split) ? (bottom ? bottom_gap : top_gap) : 0);
}

static byte ink(byte n, byte color)
{
	byte v = wide[n];
	if (color == 1)
		return v;
	if (color == 2)
		return v << 1;
	return v | (v << 1);
}
static byte font_code(byte ch)
{
	if (ch == 0x80)
		return 64;
	if (ch >= 'A' && ch <= 'Z')
		return ch - 64;
	if (ch >= 64)
		return 32;
	return ch;
}

static void hud_char(byte bottom, byte col, byte ch, byte color)
{
	const byte *g = dx_title_font + (word)font_code(ch) * 8;
	if (front != V_BLANK)
		after_beam(bottom ? 31 : 16, bottom ? 8 : 14);
	for (byte r = 0; r < (bottom ? 8 : 7); r++)
	{
		byte a = ink(g[r] >> 4, color), b = ink(g[r] & 15, color);
		byte y = bottom ? r : r * 2;
		volatile byte *p = hud_row(bottom, y) + (word)col * 2;
		p[0] = a;
		p[1] = b;
		if (!bottom)
		{
			p = hud_row(0, y + 1) + (word)col * 2;
			p[0] = a;
			p[1] = b;
		}
	}
	if (bottom)
		bottom_cache[col] = ch;
	else
		top_cache[col] = ch;
	dx_pump();
}

static void hud_reset(void)
{
	bottom_dirty = 1;
	for (word i = 0; i < 1280; i++)
		vh[i] = 0;
	for (byte i = 0; i < 20; i++)
		top_cache[i] = bottom_cache[i] = 255;
	bar_drawn = 0;
	for (byte x = 0; x < 40; x++)
	{
		byte color = x < 12 ? 1 : (x < 24 ? 2 : 3);
		hud_row(1, 14)[x] = ink(10, color);
	}
	const char *s = "SCORE       HI      ";
	for (byte i = 0; i < 20; i++)
		hud_char(0, i, s[i], i >= 6 && i <= 10 || i >= 15 ? 2 : 1);
}

static void palette(void)
{
	byte p0 = theme_ink[scene_theme & 3], p1 = 12, p2 = 28;
	for (byte n = 0; n < 26; n++)
	{
		font_band[n] = (byte)(((word)va >> 8) + ((n & 3) << 2));
		if (title_raster)
		{
			p0 = dx_title_e_pal[n];
			p1 = dx_title_e_pal[25 + n];
			p2 = dx_title_e_pal[50 + n];
		}
		c0_band[n] = p0;
		c1_band[n] = p1;
		c2_band[n] = p2;
	}
	byte bottom = mode == V_BITMAP ? 13 : 25;
	if (mode == V_BITMAP)
		for (byte n = 0; n < 13; n++)
		{
			c0_band[n] = page_ink[n];
			c1_band[n] = 12;
			c2_band[n] = 28;
		}
	c0_band[bottom] = title_raster ? 0 : 0x38;
	c1_band[bottom] = title_raster ? 12 : 28;
	c2_band[bottom] = title_raster ? 28 : 0xc8;
	footer_band = bottom - 1;
	footer0 = c0_band[bottom];
	footer1 = c1_band[bottom];
	footer2 = c2_band[bottom];
	footer_band = 255;
}

static volatile byte *emit_hud(volatile byte *p, byte bottom)
{
	byte rows = bottom ? BOTTOM_ROWS : TOP_ROWS;

	if (!bottom && !title_raster)
	{
		for (byte y = 0; y < TOP_ROWS; y += 2)
		{
			word a = (word)hud_row(0, y);
			*p++ = 0x4d;
			*p++ = (byte)a;
			*p++ = (byte)(a >> 8);
		}
		return p;
	}

	for (byte y = 0; y < rows; y++)
	{
		byte f = 0x0e;
		if (!bottom && y == rows - 1)
			f |= 0x80;
		if (!y || y == (bottom ? bottom_split : top_split))
		{
			word a = (word)hud_row(bottom, y);
			*p++ = f | 0x40;
			*p++ = (byte)a;
			*p++ = (byte)(a >> 8);
		}
		else
			*p++ = f;
	}
	return p;
}

static const byte hud_low_mode[BOTTOM_ROWS] = {0x4e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e,
                                               0x00, 0x4d, 0x0d, 0x0e, 0xff, 0xff, 0xce};
static volatile byte *emit_hud_low(volatile byte *p)
{
	if (title_raster)
		return p;
	*p++ = 0x80;
	for (byte y = 0; y < BOTTOM_ROWS; y++)
	{
		byte f = hud_low_mode[y];
		if (f == 0xff)
			continue;
		if (f && y == bottom_split)
			f |= 0x40;
		*p++ = f;
		if (f & 0x40)
		{
			word a = (word)hud_row(1, y);
			*p++ = (byte)a;
			*p++ = (byte)(a >> 8);
		}
	}
	*p++ = 0x00;
	return p;
}

#define TE_ARENA 172
#define TE_WORK 6
#define TE_HUD 6
static void build_dl(byte back)
{
	volatile byte *start = back == V_BITMAP ? dle : (back ? dl1 : dl0), *p = start;
	*p++ = title_raster ? 0x70 : 0xf0;
	p = emit_hud(p, 0);
	p = emit_hud_low(p);

	byte m = title_raster ? 7 : 15;
	for (byte r = 0; r < (back == V_BITMAP ? (title_raster ? DX_TITLE_E_LINES : 200) : 25); r++)
	{
		byte f = back == V_BITMAP ? 0x0e : (r == 24 ? 0x04 : 0x84);

		if (back < 2 && !title_raster && r < 24 && r + 1 != font_block[1] &&
		    r + 1 != font_block[2] && r + 1 != font_block[3])
			f = 0x04;
		if (back == V_BITMAP && (r & m) == m)
			f |= 0x80;
		if (!r || (back == V_BITMAP &&
		           (r == 102 || (title_raster && (r == TE_ARENA || r == TE_ARENA + TE_WORK)))))
		{
			word a = (word)va + (back == V_BITMAP ? 16 + (word)r * 40 : 4096 + (word)back * 1024);
			if (title_raster && r == TE_ARENA)
				a = (word)(HS_WORK + 1792);
			if (title_raster && r == TE_ARENA + TE_WORK)
				a = (word)(vh + 640);
			*p++ = f | 0x40;
			*p++ = (byte)a;
			*p++ = (byte)(a >> 8);
		}
		else
			*p++ = f;
	}
	if (title_raster)
	{
		*p++ = 0xf0;
		*p++ = 0xf0;
	}
	if (title_raster)
	{
		hscroll_footer = p - start;
		word a = (word)HS_NAMES(0);
		*p++ = 0x54;
		*p++ = (byte)a;
		*p++ = (byte)(a >> 8);
		for (byte y = 8; y < 15; y++)
		{
			if (y == 8 || y == bottom_split)
			{
				a = (word)hud_row(1, y);
				*p++ = 0x4e;
				*p++ = (byte)a;
				*p++ = (byte)(a >> 8);
			}
			else
				*p++ = 0x0e;
		}
	}
	else
		;
	*p++ = 0x41;
	*p++ = (byte)(word)start;
	*p++ = (byte)((word)start >> 8);
	if (p - start > (back == V_BITMAP ? 256 : 80))
		dx_video_error |= 1;
}

static void publish(byte back)
{
	idle_pending();
	pending = back;
}
static void blank(void)
{
	idle_pending();
	pending = V_BLANK;
	idle_pending();
	page_visible = 0;
	hscroll_active = 0;
	antic.hscrol = 0;
	os_vdslst = dx_video_dli();
}

__dynstack __noinline void dx_video_vbi_commit(void)
{
	band = hscroll_active ? 0 : 100;
	if (hscroll_active && HS->pending < 2)
	{
		byte n = HS->pending;
		if (n != HS->front)
		{
			word a = (word)HS_NAMES(n);
			byte off = hscroll_footer;
			dle[off + 1] = (byte)a;
			dle[off + 2] = (byte)(a >> 8);
			HS->front = n;
		}
		antic.hscrol = HS->phase;
		HS->pending = V_NONE;
	}

	os_color[0] = 6;
	os_color[1] = 12;
	os_color[2] = 28;
	os_color[4] = border_color;
	if (pending != V_NONE)
	{
		byte b = pending;
		if (b < 2 && PM_COMMIT(&pm, &pf))
		{
			dx_video_error |= 2;
			pending = V_NONE;
			return;
		}
		word a;
		if (b == V_BLANK)
		{
			a = (word)dlblank;
			os_sdmctl = 0x22;
			gtia.gractl = 0;
		}
		else if (b == V_BITMAP)
		{
			a = (word)dle;
			os_sdmctl = 0x22;
			gtia.gractl = 0;
		}

		else
		{
			a = title_raster ? (word)dle : (b ? (word)dl1 : (word)dl0);
			os_sdmctl = 0x3e;
		}
		antic.dmactl = os_sdmctl;
		os_sdlst = a;
		antic.dlist = a;
		front = b;
		pending = V_NONE;
	}
}

// Switch character sets and colors on the scanline boundary without calling C.
__asm video_dli_raw {
	pha
	txa
	pha
	ldx band
	bpl vd_full

	sta 0xd40a
	lda font_band-128,x
	sta 0xd409
	cpx #128
	bne vd_lnext
	lda c0_band
	sta 0xd016
	lda c1_band
	sta 0xd017
	lda c2_band
	sta 0xd018
vd_lnext:
	inc band
	jmp vd_done
vd_full:
	cpx #26
	bcs vd_border
	sta 0xd40a
	lda font_band,x
	sta 0xd409
	lda c0_band,x
	sta 0xd016
	lda c1_band,x
	sta 0xd017
	lda c2_band,x
	sta 0xd018
vd_footer_check:
	cpx footer_band
	beq vd_footer
vd_inc:
	inc band
vd_done:
	pla
	tax
	pla
	rti
vd_border:
	cpx #27
	bne vd_bord
	jmp vd_split
vd_bord:
	lda #0
	sta 0xd40a
	nop
	nop
	nop
	sta 0xd01a

	lda #27
	sta band
	jmp vd_done
vd_footer:

	tya
	pha
vd_footer_wait:
	lda 0xd40b
	cmp #114
	bcc vd_footer_wait
	sta 0xd40a
	lda footer0
	ldx footer1
	ldy footer2
	sta 0xd40a
	nop
	nop
	nop
	sta 0xd016
	stx 0xd017
	sty 0xd018
	pla
	tay
	inc band
	jmp vd_done
vd_split:

	tya
	pha
	lda footer0
	ldx footer1
	ldy footer2
	sta 0xd40a
	nop
	nop
	nop
	sta 0xd016
	stx 0xd017
	sty 0xd018
	pla
	tay
	lda front
	cmp #2
	lda #0
	bcs vd_spage
	lda #128
vd_spage:
	sta band
	jmp vd_done
}
__noinline DXVideoDLI dx_video_dli(void)
{
	return (DXVideoDLI)video_dli_raw;
}

// The bitmap title uses a separate palette for each band.
__asm title_dli_raw {
	pha
	txa
	pha
	ldx band
	bmi ht_special
	sta 0xd40a
	lda c0_band,x
	sta 0xd016
	lda c1_band,x
	sta 0xd017
	lda c2_band,x
	sta 0xd018
	inc band
	cpx #24
	bne ht_exit
	lda #128
	sta band
	jmp ht_exit
ht_special:
	lda #12
	sta 0xd40a
	sta 0xd017
	lda #>(dx_demo_workspace + 768)
	sta 0xd409
ht_exit:
	pla
	tax
	pla
	rti
}

static void init_compositor(void)
{
	CCConfig cfg = {va,
	                va + 4096,
	                va + 5120,
	                (byte *)va + 4096,
	                history,
	                history + CC_HISTORY_ENTRIES,
	                (byte *)va + 6144};
	if (!cc_init(&vc, &cfg))
		dx_video_error |= 4;
	(&vc)->poll = dx_pump;
	if (pmd_init(&pm, va + 6144, (volatile byte *)0x1800))
		dx_video_error |= 8;
}

static void load_game(void)
{
	byte *dict = (byte *)va + 3712;
	oscar_expand_lzo(dict, dx_scene_dict);
	dx_pump();
	for (byte bank = 0; bank < 4; bank++)
	{
		volatile byte *dst = va + (word)bank * 1024;
		oscar_expand_lzo((byte *)dst, dx_scene_ids[scene_map][bank]);
		byte n = 80;
		while (n)
		{
			n--;
			const byte *src = dict + (word)dst[n] * 8;
			for (byte y = 0; y < 8; y++)
				dst[(word)n * 8 + y] = src[y];
		}
		dx_pump();
	}
	oscar_expand_lzo((byte *)va + 4096, dx_scene_names[scene_map]);
	dx_pump();
	for (byte b = 0; b < 4; b++)
		font_block[b] = dx_scene_block_start[scene_map][b];
	init_compositor();
	memset(gold_cache, 255, sizeof(gold_cache));
}

static void load_title_e(void)
{
	dx_zx0_unpack(dx_title_e_zx0, va + 16);
	dx_pump();
	byte *t = (byte *)va + 16 + TE_ARENA * 40;
	memcpy((byte *)HS_WORK + 1792, t, TE_WORK * 40);
	t += TE_WORK * 40;
	memcpy((byte *)vh + 640, t, TE_HUD * 40);
	if (pmd_init(&pm, va + 6144, (volatile byte *)0x1800))
		dx_video_error |= 8;
}

static const byte *guard_mono(byte frame)
{
	return dx_hw_actor + DX_HW_GUARD_OFFSET + (word)(frame - 32) * 16;
}
static const byte *hero_planes(byte frame)
{
	if (frame >= 52)
		frame -= 20;
	return dx_hw_actor + (word)frame * 32;
}
static void translate_mono(byte slot, byte frame, int x)
{
	byte phase = (byte)x & 3;
	if (cache_key[slot][0] == frame && cache_key[slot][1] == 1 && cache[slot].phase == phase)
		return;
	cache[slot].mask = nullptr;
	if (cc_mono(cache + slot, guard_mono(frame), 15, phase))
		dx_video_error |= 16;
	else
	{
		cache_key[slot][0] = frame;
		cache_key[slot][1] = 1;
	}
}

static void hardware_plane(byte slot, int x, int y, const byte *source)
{
	pl.y[slot] = BODY_Y + y;
	pl.height[slot] = 15;
	byte horizontal = 255;
	if (x < 0)
	{
		if (x <= -8)
			horizontal = 0;
		else
			horizontal >>= (byte)-x;
	}
	else if (x > 152)
	{
		if (x >= 160)
			horizontal = 0;
		else
			horizontal <<= (byte)(x - 152);
	}
	pl.rows[slot] = source;
	pl.horizontal[slot] = horizontal;
	if (slot < 4)
		pl.regs.hposp[slot] = 48 + x;
	else
		for (byte i = 0; i < 4; i++)
			pl.regs.hposm[i] = 48 + x + 6 - i * 2;

	if (dx_title_on)
		dx_pump();
}

static void pm_clear(void)
{
	for (byte i = 0; i < 5; i++)
	{
		pl.height[i] = 0;
		pl.y[i] = 0;
	}
	for (byte i = 0; i < 4; i++)
	{
		pl.regs.sizep[i] = 0;
		pl.regs.colpm[i] = 28;
		pl.regs.hposp[i] = pl.regs.hposm[i] = 0;
	}
	pl.regs.sizem = 0;
	pl.regs.prior = 0x11;
	pl.regs.colpf3 = 28;
}

static byte game_gold_state(byte cell)
{
	static const word at[9] = {202, 203, 204, 246, 247, 248, 290, 291, 292};
	byte ch = shadow[at[cell]];
	return ch == 0x51 ? 0 : (ch == 0x57 ? 1 : 2);
}

static const byte gold_off[9] = {0, 1, 2, 44, 45, 46, 88, 89, 90};
static const byte gold_glint_pos[12] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3};
static void gold_tick(void)
{
	const char *vault = shadow + 202;
	for (byte c = 0; c < 9; c++)
	{
		byte ch = vault[gold_off[c]], s = 2;
		if (ch == 0x51)
			s = 0;
		else if (ch == 0x57)
			s = 1;
		if (drawn[c] != s)
		{
			drawn[c] = s;
			break;
		}
	}
	gl_cell = 255;
	if (gl_phase >= 6 && gl_phase < 18)
	{
		gl_cell = gl_vault < 3 ? gl_vault : gl_vault + 3;
		gl_pos = gold_glint_pos[gl_phase - 6];
	}
	gl_phase++;
	if (gl_phase == 24)
	{
		gl_phase = 0;
		gl_vault++;
		if (gl_vault == 6)
			gl_vault = 0;
		gl_cell = 255;
	}
}

static inline void gold_codes(byte c, byte *codes)
{
	const byte *p = dx_scene_gold[scene_map] + (word)(c * 3 + drawn[c]) * 4;
	for (byte i = 0; i < 4; i++)
		codes[i] = p[i];
	if (c == gl_cell && drawn[c] < 2)
	{
		byte eligible = c < 3 ? c : c - 3;
		codes[gl_pos < 2 ? 2 : 3] =
		    dx_scene_gold[scene_map][108 + (eligible * 2 + drawn[c]) * 4 + gl_pos];
	}
}

static __noinline byte gold_cell(byte c)
{
	byte codes[4];
	gold_codes(c, codes);
	word cell = dx_scene_gold_indices[c][0];
	if (vc.ids || cell >= 1000 - 41 || codes[0] >= CC_STATIC_LIMIT || codes[1] >= CC_STATIC_LIMIT ||
	    codes[2] >= CC_STATIC_LIMIT || codes[3] >= CC_STATIC_LIMIT)
		return CC_BAD;
	volatile byte *dst = vc.screens[vc.back] + cell;
	dst[0] = codes[0];
	dst[1] = codes[1];
	dst[40] = codes[2];
	dst[41] = codes[3];
	return CC_OK;
}

// Each back buffer has its own nine-cell cache. Update a key only after the tile has been
// written.
static void gold_patch(void)
{
	byte *cache = gold_cache[vc.back];
	for (byte c = 0; c < 9; c++)
	{
		byte key = drawn[c];
		if (c == gl_cell && key < 2)
			key |= (gl_pos + 1) << 2;
		if (cache[c] == key)
			continue;
		if (gold_cell(c))
			dx_video_error |= 32;
		else
			cache[c] = key;
	}
}

bool dx_video_init(volatile byte *arena, volatile byte *hud)
{
	if (!arena || !hud || (word)hud < 0x800 || ((word)arena & 4095) || (word)arena >= 0xa000 ||
	    (word)hud >= 0xbb01)
		return false;
	if ((word)hud < (word)arena + 8192 && (word)hud + 1280 > (word)arena)
		return false;
	va = arena;
	vh = hud;
	word n = 4096 - ((word)hud & 4095);
	top_split = n / 40;
	top_gap = n % 40;
	n = 4096 - (((word)hud + 640) & 4095);
	bottom_split = n / 40;
	bottom_gap = n % 40;
	dx_video_error = 0;
	mode = front = V_BLANK;
	pending = V_NONE;
	title_raster = dx_title_on = 0;
	title_first = 0;
	scene_map = scene_theme = 0;
	hscroll_active = 0;
	hscroll_footer = 0;
	border_override = 255;
	border_color = 0;
	dlblank[0] = 0x41;
	dlblank[3] = 0;
	dlblank[1] = (byte)(word)dlblank;
	dlblank[2] = (byte)((word)dlblank >> 8);
	for (byte i = 0; i < SOFT_COUNT; i++)
	{
		for (byte k = 0; k < 3; k++)
			cache_key[i][k] = 255;
		cache[i].data = data_cache + (word)i * 96;
		cache[i].mask = nullptr;
		if (cc_cache_init(cache + i, 3))
			return false;
	}
	hud_reset();
	dx_view_hud_mode(DX_HUD_SPLASH);
	for (byte n = 0; n < 13; n++)
		page_ink[n] = 6;
	command_n = clear_height = page_visible = 0;
	last_frame = dx_frame_now();
	return true;
}

void dx_video_level(byte map, byte theme)
{
	if (map > 3 || theme > 3)
	{
		dx_video_error |= 1;
		return;
	}
	blank();
	dx_title_on = title_raster = 0;
	title_first = 0;
	scene_map = map & 3;
	scene_theme = theme & 3;
	mode = 0;
	load_game();
	for (byte c = 0; c < 9; c++)
		drawn[c] = game_gold_state(c);
	gl_phase = gl_vault = 0;
	gl_cell = 255;
	palette();
	build_dl(0);
	build_dl(1);
	last_frame = dx_frame_now() - 1;
}

static void scene_begin(byte back)
{
	vc.back = back & 1;
	vc.ids = 0;

	if (dx_step_live)
		return;
	dx_pump();
}

void dx_view_hide(void)
{
	idle_pending();
	if (mode < 2)
	{
		byte back = front < 2 ? front ^ 1 : 0;
		scene_begin(back);
		if (!title_raster)
			gold_patch();
		pm_clear();
		if (!PM_PREPARE())
		{
			publish(back);
			idle_pending();
		}
	}
}

static byte player_own(void)
{
	if (dx_actors.dying)
	{
		if (dx_actors.age >= 8 && dx_actors.age < 32 && (dx_actors.age & 2))
			return 3;
		return 2;
	}
	return carry ? 3 : 2;
}

void dx_video_frame(void)
{
	word now = dx_frame_now();
	if (mode >= 2)
		return;
	if (now == last_frame)
	{
		if (dx_title_on)
		{
			dx_title_model_frame(now, level);
			if (dx_title_state.dirty & DX_TITLE_LEVEL)
				title_hud();
		}
		return;
	}
	last_frame = now;
	idle_pending();
	byte back = front < 2 ? front ^ 1 : 0;
	scene_begin(back);
	pm_clear();
	if (dx_title_on)
	{
		if (title_first)
		{
			dx_title_model_enter(now, level);
			title_first = 0;
		}
		else
			dx_title_model_frame(now, level);
		title_hud();
		DXTitleObject *thief = dx_title_state.object + 2;
		int px = thief->x2 / 2, py = TITLE_PY(thief->y);
		const byte *hero = hero_planes(thief->frame);
		hardware_plane(0, px, py, hero);
		hardware_plane(1, px, py, hero + 16);
		pl.regs.colpm[0] = 0x12;
		pl.regs.colpm[1] = 0x1c;
		pl.regs.prior = 0x31;
		pl.regs.colpf3 = DX_TITLE_E_FLARE;
		for (byte i = 0; i < 2; i++)
		{
			DXTitleObject *o = dx_title_state.object + i;
			if (o->visible)
				hardware_plane(i + 2, o->x2 / 2, TITLE_PY(o->y), guard_mono(o->frame));
		}
		for (byte i = 3; i < 6; i++)
		{
			DXTitleObject *o = dx_title_state.object + i;
			if (o->visible)
				hardware_plane(4, o->x2 / 2, TITLE_PY(o->y),
				               dx_hw_actor + DX_HW_FLARE_OFFSET + (word)o->frame * 16);
		}
	}
	else
	{
		if (now & 1)
			gold_tick();
		gold_patch();
		DXActorOut *hero = dx_actors.out;
		int px = hero->visible ? hero->x : -100, py = hero->visible ? hero->y : -100;
		pl.regs.prior = 0x31;
		pl.regs.colpm[0] = 0x12;
		pl.regs.colpm[1] = player_own() == 3 ? 0x1c : 0x0c;
		if (hero->visible)
		{
			const byte *source = hero_planes(hero->frame);
			hardware_plane(0, px, py, source);
			hardware_plane(1, px, py, source + 16);
		}
		for (byte i = 1; i <= RFK_MAX_GUARDS; i++)
		{
			DXActorOut *o = dx_actors.out + i;
			if (o->visible)
				hardware_plane(i + 1, o->x, o->y, guard_mono(o->frame));
		}
		dx_pump();
	}
	if (PM_PREPARE())
		dx_video_error |= 128;
	else
		publish(back);
}

void dx_video_frame_idle(void)
{
	if (!dx_title_on && pending != V_NONE)
		return;
	dx_video_frame();
}

static void title_hud(void)
{
	byte dirty = dx_title_state.dirty;
	if (dirty & DX_TITLE_LEVEL)
	{
		const char *s = "LEVEL   ";
		if (front != V_BLANK)
			hud_window(238, 7);
		for (byte c = 0; c < 8; c++)
		{
			byte ch = c == 6 ? '0' + dx_title_state.level : s[c];
			const byte *g = dx_title_font + (word)font_code(ch) * 8;
			for (byte r = 0; r < 7; r++)
			{
				volatile byte *p = hud_row(1, r + 8) + (word)c * 2;
				byte v = g[r];
				p[0] = ink(v >> 4, 3);
				p[1] = ink(v & 15, 3);
			}
		}
	}
	if (dirty & DX_TITLE_COLUMN)
	{
		hscroll_produce(1);
	}
}

void dx_title_enter(void)
{
	blank();
	mode = 0;
	dx_title_on = title_raster = 1;
	hud_reset();
	for (word i = 0; i < 640; i++)
		vh[640 + i] = 0;
	if (!hscroll_cold())
	{
		dx_video_error |= 128;
		dx_title_on = title_raster = 0;
		return;
	}
	load_title_e();
	title_first = 1;
	palette();
	build_dl(V_BITMAP);
	os_vdslst = (DXVideoDLI)title_dli_raw;
	hscroll_active = 1;
	last_frame = dx_frame_now() - 1;
	dx_video_frame();
}

void dx_title_leave(void)
{
	if (hscroll_active)
		blank();
	dx_title_on = title_raster = title_first = 0;
	dx_title_model_leave();

	if (front != V_BLANK)
		after_beam(16, 30);
	hud_reset();
	dx_view_hud_mode(hud_mode == DX_HUD_TITLE ? DX_HUD_SPLASH : hud_mode);
	if (mode == V_BITMAP)
		palette();
}

void dx_view_hud_mode(byte value)
{
	bottom_dirty = 1;
	hud_mode = value;
	const char *s = "";
	if (value == DX_HUD_SPLASH)
		s = "RAID ON FORT KNOX";
	else if (value == DX_HUD_BONUS)
		s = "BONUS MAZE";
	else if (value == DX_HUD_OVER)
		s = "GAME OVER";
	else if (value == DX_HUD_GAME)
		s = "LEVEL       GUARDS";
	byte i = 0;
	while (*s && i < 20)
		bottom_want[i++] = *s++;
	while (i < 20)
		bottom_want[i++] = 32;
}

void dx_view_hud_frame(void)
{
	for (byte j = 0; j < 5; j++)
	{
		byte ch = score_line[j];
		if (ch != top_cache[6 + j])
			hud_char(0, 6 + j, ch, 2);
		ch = score_line[16 + j];
		if (ch != top_cache[15 + j])
			hud_char(0, 15 + j, ch, 2);
	}
	if (hud_mode == DX_HUD_TITLE)
		return;
	if (hud_mode == DX_HUD_GAME &&
	    (bottom_dirty || hud_level != level || hud_lives != (byte)lives || hud_guards != nguards))
	{
		bottom_dirty = 1;
		hud_level = level;
		hud_lives = (byte)lives;
		hud_guards = nguards;
		bottom_want[6] = '0' + level;
		byte n = lives < 0 ? 0 : lives + 1;
		for (byte k = 0; k < 3; k++)
			bottom_want[9 + k] = n > k ? 0x80 : 32;
		bottom_want[8] = n > 3 ? 0x80 : 32;
		bottom_want[19] = '0' + nguards;
	}
	if (bottom_dirty)
	{
		byte budget = 6, k = 0;
		for (; k < 20 && budget; k++)
			if (bottom_want[k] != bottom_cache[k])
			{
				hud_char(1, k, bottom_want[k], k < 6 ? 1 : (k < 12 ? 2 : 3));
				budget--;
			}
		if (k == 20)
			bottom_dirty = 0;
	}
	byte n = bar;
	if (n > 159)
		n = 159;
	if (n > bar_drawn && n - bar_drawn > 48)
		n = bar_drawn + 48;
	else if (bar_drawn > n && bar_drawn - n > 48)
		n = bar_drawn - 48;
	if (n != bar_drawn)
	{
		byte first = (n < bar_drawn ? n : bar_drawn) >> 2;
		byte last = ((n > bar_drawn ? n : bar_drawn) - 1) >> 2;
		if (front != V_BLANK)
		{
			if (first == last)
				hud_window_one();
			else
				hud_window_wide();
		}
		byte full = n >> 2, partial = bar_partial[n & 3];

		byte columns[13], count = last - first + 1;
		for (byte i = 0; i < count; i++)
		{
			byte x = first + i;
			byte bits = x < full ? 15 : (x == full ? partial : 0);
			columns[i] = ink(bits, x < 12 ? 1 : (x < 24 ? 2 : 3));
		}
		if (count == 1)
		{
			volatile byte *p = hud_row(1, 9) + first;
			byte value = columns[0];
			for (byte y = 9; y < 14; y++)
			{
				*p = value;
				p += 40;
				if (y + 1 == bottom_split)
					p += bottom_gap;
			}
		}
		else
			for (byte y = 9; y < 14; y++)
			{
				volatile byte *p = hud_row(1, y) + first;
				for (byte i = 0; i < count; i++)
					p[i] = columns[i];
			}
		bar_drawn = n;
	}
}

void dx_view_border(byte color)
{
	border_override = color;
	border_color = color == 255 ? 0 : semantic[color & 15];
}

static void page_prepare(byte color)
{
	mode = V_BITMAP;
	title_raster = 0;
	command_n = clear_height = 0;
	for (byte n = 0; n < 13; n++)
		page_ink[n] = color;
	palette();
	build_dl(V_BITMAP);
	page_visible = 0;
}

void dx_view_page_open(void)
{
	blank();
	mode = V_BITMAP;
	title_raster = 0;
	for (word i = 0; i < 8000; i++)
	{
		va[16 + i] = 0;
		if (!(i & 255))
			dx_pump();
	}
	page_prepare(6);
}

// Convert the maze background to a bitmap before overlaying text.
static bool page_convert(void)
{
	dx_view_hide();
	blank();
	for (word i = 0; i < 1000; i++)
	{
		byte code = va[4096 + (word)vc.back * 1024 + i];
		if (code >= 80)
		{
			dx_video_error |= 128;
			mode = V_BLANK;
			hud_rebuild();
			return false;
		}
		vh[i] = code;
	}
	byte *dict = dx_demo_borrow();
	if (!dict)
	{
		dx_video_error |= 128;
		mode = V_BLANK;
		hud_rebuild();
		return false;
	}
	oscar_expand_lzo(dict, dx_scene_dict);
	dx_pump();
	for (byte bank = 0; bank < 4; bank++)
	{
		oscar_expand_lzo((byte *)vh + 1000, dx_scene_ids[scene_map][bank]);
		for (byte r = font_block[bank]; r < (bank < 3 ? font_block[bank + 1] : 25); r++)
		{
			for (byte y = 0; y < 8; y++)
			{
				for (byte col = 0; col < 40; col++)
				{
					byte code = vh[(word)r * 40 + col], id = vh[1000 + code];
					va[16 + ((word)r * 8 + y) * 40 + col] = dict[(word)id * 8 + y];
				}
				dx_pump();
			}
		}
	}
	page_prepare(theme_ink[scene_theme & 3]);
	hud_rebuild();
	return true;
}

static byte text_role(byte color)
{
	return color == 1 ? 2 : (color == 7 ? 3 : 1);
}
static void page_glyph(byte cx, byte line, byte ch, byte color)
{
	if (cx > 38 || line > 11)
		return;
	byte role = text_role(color);
	const byte *g = dx_title_font + (word)font_code(ch) * 8;
	if (page_visible)
		after_beam(BODY_Y + line * 16, 16);
	if (role == 1)
	{
		page_ink[line] = semantic[color & 15];
		byte n = line;
		c0_band[n] = page_ink[line];
	}
	for (byte r = 0; r < 8; r++)
	{
		byte a = ink(g[r] >> 4, role), b = ink(g[r] & 15, role);
		volatile byte *d = va + 16 + ((word)line * 16 + r * 2) * 40 + cx;
		d[0] = a;
		d[1] = b;
		d[40] = a;
		d[41] = b;
	}
}

void dx_view_putchar(byte cx, byte line, byte ch, byte color)
{
	if (cx > 38 || line > 11)
		return;
	if (mode != V_BITMAP)
		dx_view_page_open();
	idle_pending();
	if (!page_visible)
		page_glyph(cx, line, ch, color);
	else
	{
		if (command_n == 8)
		{
			dx_video_error |= 1;
			return;
		}
		byte *p = commands[command_n++];
		p[0] = cx;
		p[1] = line;
		p[2] = ch;
		p[3] = color;
	}
}

static void page_clear(byte first, byte height)
{
	if (first >= 200)
		return;
	if ((word)first + height > 200)
		height = 200 - first;
	if (page_visible)
		after_beam(BODY_Y + first, height);
	for (byte y = 0; y < height; y++)
	{
		memset((byte *)va + 16 + ((word)first + y) * 40, 0, 40);
		if (!(y & 3))
			dx_pump();
	}
}

void dx_view_clear_band(byte first, byte height)
{
	if (!height || first >= 200)
		return;
	if (mode < 2)
	{
		if (!page_convert())
			return;
	}
	else if (mode != V_BITMAP)
		dx_view_page_open();
	idle_pending();
	if (!page_visible)
		page_clear(first, height);
	else
	{
		if (clear_height)
			dx_video_error |= 1;
		clear_first = first;
		clear_height = height;
	}
}

void dx_view_page_show(void)
{
	if (mode != V_BITMAP)
		return;
	idle_pending();
	if (clear_height)
	{
		page_clear(clear_first, clear_height);
		clear_height = 0;
	}
	for (byte n = 0; n < command_n; n++)
	{
		byte *p = commands[n];
		page_glyph(p[0], p[1], p[2], p[3]);
	}
	command_n = 0;
	if (!page_visible)
	{
		publish(V_BITMAP);
		page_visible = 1;
	}
}

static void hud_rebuild(void)
{
	for (word i = 0; i < 1280; i++)
		vh[i] = 0;
	for (byte i = 0; i < 20; i++)
	{
		hud_char(0, i, top_cache[i], i >= 6 && i <= 10 || i >= 15 ? 2 : 1);
		hud_char(1, i, bottom_cache[i], i < 6 ? 1 : (i < 12 ? 2 : 3));
	}
	for (byte x = 0; x < 40; x++)
	{
		byte color = x < 12 ? 1 : (x < 24 ? 2 : 3), bits = 0;
		for (byte p = 0; p < 4; p++)
			if ((word)x * 4 + p < bar_drawn)
				bits |= 8 >> p;
		for (byte y = 9; y < 14; y++)
			hud_row(1, y)[x] = ink(bits, color);
		hud_row(1, 14)[x] = ink(10, color);
	}
}
