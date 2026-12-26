// Coordinate the title, instructions, records and end-of-game sequences.
// Text is queued one row at a time to keep input responsive while drawing.

#include "dx_flow.h"
#include "dx_view.h"
#include "dx_demo.h"
#include "logic.h"
#include "input.h"

#pragma bss(dx_main_state)
volatile byte dx_flow_run, dx_flow_page, dx_flow_job;
byte dx_flow_active, dx_flow_stage;
word dx_flow_t;
word dx_flow_dur[3] = {500, 500, 300};
byte dx_flow_records[5][12];

static byte fresh, banner, wipe;
static word last_frame;
static byte name[3];
static byte rec_magic = 0x5a;
static const char *queue[12];
static byte qx[12], qline[12], qcolor[12], qn, qi, qc;

static void qreset(void)
{
	qn = qi = qc = 0;
}

static void qadd(byte line, byte color, const char *text)
{
	byte count = 0;
	while (text[count])
		count++;
	queue[qn] = text;
	qx[qn] = 20 - count;
	qline[qn] = line;
	qcolor[qn] = color;
	qn++;
}

static void qscript(const char *script)
{
	while (*script)
	{
		byte line = *script++ - 1;
		byte color = *script++ - 1;
		qadd(line, color, script);
		while (*script++)
		{
		}
	}
}

// Only visible characters consume the drawing budget.
static byte qwork(byte budget)
{
	while (qi < qn)
	{
		const char *text = queue[qi];
		byte ch;
		while ((ch = text[qc]) != 0)
		{
			if (ch != ' ')
			{
				if (!budget)
					return 0;
				budget--;
				dx_view_putchar(qx[qi] + qc * 2, qline[qi], ch, qcolor[qi]);
			}
			qc++;
		}
		qc = 0;
		qi++;
	}
	qn = qi = 0;
	return 1;
}

static void qflush(void)
{
	while (!qwork(16))
		dx_pump();
}

static const char instr[] =
    "\001\010HOW TO PLAY\0"
    "\003\002TAKE GOLD FROM THE\0"
    "\004\002VAULTS. CARRY IT\0"
    "\005\002UP THE SHAFT.\0"
    "\006\002ONE BAR AT A TIME\0"
    "\010\013GUARDS SPEED UP\0"
    "\011\013WHEN YOU CARRY GOLD\0"
    "\012\006WATCH THE TIME BAR\0"
    "\013\006EMPTY ALL VAULTS\0"
    "\014\006FOR A BONUS MAZE\0";

#pragma section(dxvideo_scene, 0)
#pragma data(dxvideo_scene)
static const char rec_text[] = "\001\010HIGH SCORES\0";
static const char rec_play[] = "\012\014FIRE/START TO PLAY\0";
#pragma data(data)

static void rec_page(byte highlight)
{
	qscript(rec_text);
	for (byte row = 0; row < 5; row++)
		qadd(2 + row, row == highlight ? 7 : (row == 0 ? 1 : 15),
		     (const char *)dx_flow_records[row]);
}

static void goto_page(byte page)
{
	dx_flow_t = 0;
	if (!page)
	{
		dx_view_hud_mode(DX_HUD_TITLE);
		dx_title_enter();
		dx_flow_page = 0;
		return;
	}
	dx_view_page_open();
	if (dx_title_on)
		dx_title_leave();
	dx_view_hud_mode(DX_HUD_SPLASH);
	if (page == 1)
		qscript(instr);
	else
	{
		rec_page(255);

		qscript(rec_play);
	}
	qflush();
	dx_view_page_show();
	dx_flow_page = page;
}

static void cycle(void)
{
	dx_flow_t++;
	if (dx_raw_key() != 64 || (dx_raw_joy() & 15) != 15)
	{
		if (dx_flow_page)
			goto_page(0);
		else
			dx_flow_t = 0;
		return;
	}
	if (dx_flow_t >= dx_flow_dur[dx_flow_page])
	{
		if (dx_flow_page == 2)
		{
			dx_flow_active = 0;
			dx_demo_start();
		}
		else
			goto_page(dx_flow_page + 1);
	}
}

void dx_flow_title(void)
{
	dx_flow_active = 1;
	dx_flow_page = 0;
	dx_flow_t = 0;
	last_frame = dx_frame_now();
	dx_flow_run = 1;
}

void dx_flow_stop(void)
{
	if (banner)
		dx_view_border(255);
	dx_flow_active = 0;
	dx_flow_page = 0;
	dx_flow_job = 0;
	banner = 0;
	demo_fire = 0;
	qreset();
}

void dx_flow_idle(void)
{
	word frame = dx_frame_now();
	if (frame == last_frame)
		return;
	last_frame = frame;
	if (banner)
	{
		banner--;
		dx_view_border((banner & 8) ? 6 : 0);
		if (!banner)
			dx_view_border(255);
	}
	if (dx_flow_job == 1)
	{
		if (wipe < 16)
		{
			byte first = wipe * 13;
			byte height = wipe == 15 ? 5 : 13;
			dx_view_clear_band(first, height);
			wipe++;
			dx_view_page_show();
		}
		if (wipe == 16)
			dx_flow_job = 2;
	}
	else if (dx_flow_job == 2)
	{
		byte done = qwork(5);
		dx_view_page_show();
		if (done)
			dx_flow_job = 0;
	}
	else if (dx_flow_active)
	{
		if (demo_fire)
			dx_demo_go = 1;
		else
			cycle();
	}
	if (!dx_flow_active && !dx_flow_job && !banner)
		dx_flow_run = 0;
}

static char *cat(char *dest, const char *text)
{
	while (*text)
		*dest++ = *text++;
	return dest;
}

void dx_flow_newgame(void)
{
	if (rec_magic == 0x5a)
	{
		rec_magic = 0;
		for (byte row = 0; row < 5; row++)
		{
			cat((char *)dx_flow_records[row], "0 --- 00000");
			dx_flow_records[row][0] = '1' + row;
			dx_flow_records[row][11] = 0;
		}
	}
	fresh = 1;
	dx_flow_active = 0;
	banner = 0;
	dx_flow_run = 0;
	dx_flow_job = 0;
	dx_flow_page = 0;
	qreset();
}

void dx_flow_intro(void)
{
	if (fresh)
	{
		fresh = 0;
		dx_flow_stage = nguards;
	}
	banner = 100;
	dx_flow_run = 1;
}

static char bonus1[12], bonus2[14];
void dx_flow_bonus(void)
{
	dx_flow_stage++;
	banner = 0;
	dx_flow_active = 0;
	char *dest = bonus1;
	*dest++ = '+';
	*dest++ = '0' + nguards;
	dest = cat(dest, "00 POINTS");
	*dest = 0;
	dest = cat(bonus2, "NEXT MAZE");
	*dest = 0;
	qreset();
	qscript("\004\010BONUS MAZE\0\006\002VAULTS EMPTY\0");
	qadd(7, 5, bonus1);
	qadd(9, 14, bonus2);
	wipe = 0;
	dx_flow_job = 1;
	dx_flow_run = 1;
}

static void wait_n(word frames)
{
	for (word i = 0; i < frames; i++)
	{
		dx_wait_frame();
		dx_view_hud_frame();
	}
}

static void draw_name(byte pos, byte flash)
{
	for (byte i = 0; i < 3; i++)
	{
		byte color = i < pos ? 1 : 11;
		if (i == pos)
			color = flash ? 7 : 1;
		dx_view_putchar(15 + i * 4, 9, name[i], color);
	}
	dx_view_page_show();
}

static void entry(void)
{
	byte pos = 0, last = 0, hold = 0;
	byte armed = 0;
	word left = 1002;
	name[0] = name[1] = name[2] = 'A';
	draw_name(0, 1);
	while (pos < 3 && left)
	{
		wait_n(1);
		left--;
		byte joy = (byte)~dx_raw_joy() & 31;

		byte key = dx_raw_key();
		if (key == INPUT_KEY_P)
			joy |= 1;
		if (key == INPUT_KEY_PERIOD)
			joy |= 2;
		if (key == INPUT_KEY_L)
			joy |= 4;
		if (key == INPUT_KEY_SPACE || dx_input_start)
			joy |= 16;
		if (!armed)
		{
			if (!joy)
				armed = 1;
			continue;
		}
		byte dirs = joy & 15, action = 0;
		if (dirs != (last & 15))
		{
			hold = 0;
			action = dirs;
		}
		else if (dirs)
		{
			hold++;
			if (hold >= 15)
			{
				hold = 11;
				action = dirs;
			}
		}
		if (action & 1)
		{
			name[pos] = name[pos] == 'Z' ? 'A' : name[pos] + 1;
		}
		if (action & 2)
			name[pos] = name[pos] == 'A' ? 'Z' : name[pos] - 1;
		if ((action & 4) && pos)
			pos--;
		if ((joy & 16) && !(last & 16))
			pos++;
		last = joy;
		draw_name(pos, (left >> 3) & 1);
	}
}

void dx_flow_over(void)
{
	if (demo_on)
		return;
	dx_view_hide();
	dx_flow_active = 0;
	banner = 0;
	dx_flow_job = 0;
	qreset();
	byte rank = 5;
	for (byte row = 0; row < 5 && rank == 5; row++)
	{
		byte digits = 5;
		for (byte digit = 0; digit < digits; digit++)
		{
			byte a = score_line[digit], b = dx_flow_records[row][6 + digit];
			if (a != b)
			{
				if (a > b)
					rank = row;
				break;
			}
		}
	}
	char score[6];
	for (byte i = 0; i < 5; i++)
	{
		score[i] = score_line[i];

		if (!rank)
			score_line[16 + i] = score_line[i];
	}
	score[5] = 0;
	dx_view_page_open();
	qscript("\002\013GAME OVER\0\004\020YOUR SCORE\0");
	qadd(4, 1, score);
	if (rank < 5)
		qscript(
		    "\007\010NEW HIGH SCORE\0\010\002ENTER INITIALS\0\013\003P/. EDIT   L "
			"BACK\0\014\020FIRE/SPACE = NEXT\0");
	else
		qscript("\010\014TRY AGAIN!\0");
	qflush();
	dx_view_page_show();
	if (rank < 5)
	{
		entry();
		for (byte row = 4; row > rank; row--)
			for (byte i = 2; i < 11; i++)
				dx_flow_records[row][i] = dx_flow_records[row - 1][i];
		for (byte i = 0; i < 3; i++)
			dx_flow_records[rank][2 + i] = name[i];
		for (byte i = 0; i < 5; i++)
			dx_flow_records[rank][6 + i] = score_line[i];
		wait_n(25);
		dx_view_page_open();
		rec_page(rank);
		qflush();
		dx_view_page_show();
	}
	wait_n(150);
}

#pragma bss(bss)
