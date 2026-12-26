#include "input.h"
#include "logic.h"
#include <atari/pia.h>
#include <atari/gtia.h>
#include <atari/pokey.h>
#include <atari/os.h>

volatile char joystick = 0xff;
volatile byte dx_input_joy = 255, dx_input_key = INPUT_KEY_NONE, dx_input_start;

const char input_keytab[4] = {INPUT_KEY_P, INPUT_KEY_L, INPUT_KEY_SEMI, INPUT_KEY_PERIOD};

static volatile char gk_last = INPUT_KEY_NONE;
static volatile char gk_start;
volatile byte input_ev;

// Read the joystick in port 1, START and the keyboard. SKSTAT distinguishes a held key from
// a stale KBCODE.
void input_poll(void)
{
	byte p = pia.porta;
	byte j = 0xe0 | (p & 0x0f);
	if (gtiar.trig[0] & 1)
		j |= 0x10;
	joystick = j;

	byte sk = pokeyr.skstat;
	byte kc = pokeyr.kbcode;
	keycode = (sk & 0x04) ? INPUT_KEY_NONE : (kc & 0x3f);

	os_atract = 0;

	byte r = 0;
	byte s = ~gtiar.consol & CONSOL_START;
	if (s != gk_start)
	{
		gk_start = s;
		if (s)
			r = 0x85;
	}

	if (!(j & 0x10))
		r = 0x85;
	byte k = keycode;
	if (k != gk_last)
	{
		gk_last = k;
		if (k == INPUT_KEY_SPACE && !r)
			r = 0x20;
	}
	if (r && !input_ev)
		input_ev = r;
	dx_input_joy = joystick;
	dx_input_key = keycode;
	dx_input_start = s;
	if (demo_on)
	{
		if ((dx_input_joy & 31) != 31 || dx_input_key != INPUT_KEY_NONE || s)
		{
			demo_abort = 1;
			if (s || !(dx_input_joy & 16))
				demo_fire = 1;
			demo_joy = 255;
		}
		else
			joystick = demo_joy;
	}
}

byte input_getin(void)
{
	input_poll();
	byte r = input_ev;
	input_ev = 0;
	return r;
}
