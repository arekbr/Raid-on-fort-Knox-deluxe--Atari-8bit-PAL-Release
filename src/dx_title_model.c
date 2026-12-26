// Advance the thief, guards, flares and scrolling text once per video frame.

#include "dx_title_model.h"
#pragma data(dxvideo_title)
#include "data/motion.h"
const byte dx_title_font[520] = {
#embed "../assets/font.bin"
};

#pragma section(dxvideo_scene, 0)
#pragma data(dxvideo_scene)
const byte dx_title_scroll_text[] = {
#embed "../build/scroll.bin"
};
#pragma data(dxvideo_title)
#define scroll_text dx_title_scroll_text
#pragma bss(dx_main_state)
DXTitleState dx_title_state;
static word last_frame;
static byte ticks, direction[3], flare_phase[3];
static const byte flare_seq[24] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3,
                                   3, 3, 3, 2, 2, 2, 1, 1, 1, 0, 0, 0};

#pragma data(data)
#pragma bss(bss)

static void hide(byte i)
{
	DXTitleObject *p = dx_title_state.object + i;
	p->x2 = p->y = 0;
	p->frame = 255;
	p->visible = 0;
}

static void sprites(void)
{
	byte anim = (ticks >> 3) & 3;
	ticks++;
	for (byte i = 0; i < 3; i++)
	{
		DXTitleObject *p = dx_title_state.object + i;
		byte move = i == 2 || (ticks & 1);
		if (move)
		{
			if (direction[i] && p->x2 >= dx_title_xmax[i])
				direction[i] = 0;
			else if (!direction[i] && p->x2 <= dx_title_xmin[i])
				direction[i] = 1;
			if (direction[i])
				p->x2++;
			else
				p->x2--;
		}
		byte base;
		if (i == 2)
		{
			if (direction[i])
				base = DX_TITLE_THIEF_CARRY_R;
			else
				base = DX_TITLE_THIEF_CARRY_L;
		}
		else
		{
			if (direction[i])
				base = DX_TITLE_GUARD_R;
			else
				base = DX_TITLE_GUARD_L;
		}
		p->frame = base + anim;
		p->visible = 1;
	}
	for (byte i = 0; i < 3; i++)
	{
		byte phase = flare_phase[i];
		flare_phase[i]++;
		if (flare_phase[i] >= 96)
			flare_phase[i] = 0;
		DXTitleObject *p = dx_title_state.object + i + 3;
		if (phase < 24)
		{
			p->x2 = dx_title_flare_x[i];
			p->y = dx_title_y[i + 3];
			p->frame = flare_seq[phase];
			p->visible = 1;
		}
		else
			hide(i + 3);
	}
}

static void scroll(void)
{
	byte ch = scroll_text[dx_title_state.scroll_char];
	if (ch >= 'A' && ch <= 'Z')
		ch -= 64;
	const byte *glyph = dx_title_font + (word)ch * 8;
	byte mask = 128 >> dx_title_state.scroll_bit;
	for (byte y = 0; y < 8; y++)
	{
		if (glyph[y] & mask)
			dx_title_state.column[y] = 1;
		else
			dx_title_state.column[y] = 0;
	}
	dx_title_state.scroll_bit++;
	if (dx_title_state.scroll_bit == 8)
	{
		dx_title_state.scroll_bit = 0;
		dx_title_state.scroll_char++;
		if (dx_title_state.scroll_char == DX_TITLE_SCROLL_LENGTH)
			dx_title_state.scroll_char = 0;
	}
}

void dx_title_model_enter(word frame, byte level)
{
	last_frame = frame;
	ticks = 0;
	for (byte i = 0; i < 3; i++)
	{
		DXTitleObject *p = dx_title_state.object + i;
		p->x2 = dx_title_xmin[i];
		if (i == 1)
			p->x2 += 8;
		p->y = dx_title_y[i];
		p->kind = DX_TITLE_GUARD;
		if (i == 2)
			p->kind = DX_TITLE_THIEF;
		direction[i] = 1;
		flare_phase[i] = i * 32;
		dx_title_state.object[i + 3].kind = DX_TITLE_FLARE;
	}
	dx_title_state.scroll_char = dx_title_state.scroll_bit = 0;
	for (byte y = 0; y < 8; y++)
		dx_title_state.column[y] = 0;
	dx_title_state.level = level;
	dx_title_state.active = 1;
	dx_title_state.dirty = DX_TITLE_ACTORS | DX_TITLE_LEVEL | DX_TITLE_CLEAR;
	sprites();
}

void dx_title_model_frame(word frame, byte level)
{
	dx_title_state.dirty = 0;
	if (!dx_title_state.active)
		return;
	if (level != dx_title_state.level)
	{
		dx_title_state.level = level;
		dx_title_state.dirty |= DX_TITLE_LEVEL;
	}
	if (frame == last_frame)
		return;
	last_frame = frame;
	sprites();
	scroll();
	dx_title_state.dirty |= DX_TITLE_ACTORS | DX_TITLE_COLUMN;
}

void dx_title_model_leave(void)
{
	dx_title_state.active = 0;
	for (byte i = 0; i < 6; i++)
		hide(i);
	dx_title_state.dirty = DX_TITLE_ACTORS | DX_TITLE_CLEAR;
}
