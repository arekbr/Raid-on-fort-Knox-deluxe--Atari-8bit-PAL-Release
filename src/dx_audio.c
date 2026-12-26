// The foreground queues changes. The vertical blank interrupt clocks the
// sequencer, which owns all four POKEY channels.

#include "dx_audio.h"
#include "data/music.h"
#include "data/pitch.h"

extern volatile char vsnd[5], sfx_req;
extern char gspeed;
#define OFF 0
#define MUSIC 1
#define GAME 2

#pragma section(dx_main_ro, 0)
#pragma data(dx_main_ro)
static const byte siren_sop[128] = {
    56, 56, 55, 55, 54, 54, 53, 53, 52, 52, 52, 51, 51, 50, 50, 49, 49, 48, 48, 48, 47, 47,
    46, 46, 45, 45, 44, 44, 43, 43, 43, 42, 42, 41, 41, 40, 40, 39, 39, 39, 38, 38, 37, 37,
    36, 36, 35, 35, 34, 34, 34, 33, 33, 32, 32, 31, 31, 30, 30, 30, 29, 29, 28, 28, 27, 27,
    26, 26, 25, 25, 25, 24, 24, 23, 23, 22, 22, 21, 21, 21, 20, 20, 19, 19, 18, 18, 17, 17,
    17, 16, 16, 15, 15, 14, 14, 13, 13, 12, 12, 12, 11, 11, 10, 10, 9,  9,  8,  8,  8,  7,
    7,  6,  6,  5,  5,  4,  4,  3,  3,  3,  2,  2,  1,  1,  0,  0,  0,  56,
};
#pragma data(data)
static byte intro_armed;
static byte ready, wanted, active, music_id, transport;
static byte bass_on, applied_bass, fx_pending, stepflip, step_wait, step_generation;
static byte control_valid, last1, last2, lastvol, lasttempo, lastbass;
static struct PSQControls controls;

static volatile byte ctl_ticks;
static byte ctl_busy, ctl_busy_tick;

byte dx_audio_init(void)
{
	byte status = psq_init(&dx_music_bank);
	ready = status == PSQ_OK;
	if (!ready)
		return status;
	intro_armed = 0;
	wanted = active = OFF;
	music_id = transport = fx_pending = stepflip = step_wait = 0;
	bass_on = applied_bass = 1;
	control_valid = 0;
	sfx_req = 0;
	ctl_busy = 0;
	return PSQ_OK;
}

PSQ_ASYNC __noinline void dx_audio_tick(void)
{
	if (ready)
	{
		psq_tick();
		ctl_ticks++;
	}
}
static void intent(byte mode)
{
	intro_armed = 0;
	wanted = mode;
	transport = 1;
	fx_pending = step_wait = 0;
	sfx_req = 0;
}

void dx_audio_play(byte song)
{
	if (song > 3)
		return;
	music_id = song;
	intent(MUSIC);
}

void dx_audio_intro(void)
{
	dx_audio_play(MUS_INTRO);
	intro_armed = 1;
}
void dx_audio_stop(void)
{
	intent(OFF);
}
void dx_audio_game(byte on)
{
	intent(on ? GAME : OFF);
	if (on)
		stepflip = 0;
}
void dx_audio_bass_toggle(void)
{
	bass_on ^= 1;
}
byte dx_audio_playing(void)
{
	return wanted == MUSIC && (transport || psq_playing());
}

static byte publish_controls(byte mode, byte force)
{
	byte one = (byte)vsnd[1], two = (byte)vsnd[2], vol = (byte)vsnd[4] & 15;
	byte speed = (byte)gspeed;
	if (speed > 3)
		speed = 3;
	byte rate = mode == GAME ? dx_music_gspeed[speed] : 1;
	if (!force && control_valid && one == last1 && two == last2 && vol == lastvol &&
	    rate == lasttempo && bass_on == lastbass)
		return 1;
	if (ctl_busy && ctl_busy_tick == ctl_ticks)
		return 0;

	byte tick_before = ctl_ticks;
	controls.mask = 7;
	controls.tempo = rate;
	for (byte c = 0; c < 3; c++)
	{
		controls.voice[c].divider = 0;
		controls.voice[c].audc = 0xa0;
		controls.voice[c].enabled = 0;
	}
	if (mode == GAME)
	{
		byte amplitude = vol ? (vol == 15 ? 15 : vol + 1) : 0;
		controls.voice[2].enabled = 1;
		controls.voice[2].divider = pokey_alt[one & 127];
		controls.voice[2].audc = 0xa0 | ((one & 128) ? amplitude : 0);
		if (!bass_on)
		{
			controls.voice[1].enabled = 1;
			controls.voice[1].divider = siren_sop[two & 127];
			controls.voice[1].audc = 0xa0 | ((two & 128) ? amplitude : 0);
		}
	}
	if (psq_controls(&controls) != PSQ_OK)
	{
		ctl_busy = 1;
		ctl_busy_tick = tick_before;
		return 0;
	}
	ctl_busy = 0;
	last1 = one;
	last2 = two;
	lastvol = vol;
	lasttempo = rate;
	lastbass = bass_on;
	control_valid = 1;
	return 1;
}

void dx_audio_service(void)
{
	if (active == GAME && !sfx_req && !step_wait && !transport && !intro_armed && !fx_pending &&
	    applied_bass == bass_on && control_valid && (byte)vsnd[1] == last1 &&
	    (byte)vsnd[2] == last2 && ((byte)vsnd[4] & 15) == lastvol && bass_on == lastbass)
	{
		byte speed = (byte)gspeed;
		if (speed > 3)
			speed = 3;
		if (dx_music_gspeed[speed] == lasttempo)
			return;
	}
	if (!ready)
		return;

	if (step_wait && !psq_pending())
	{
		if (psq_fx_generation() != step_generation)
			stepflip ^= 1;
		step_wait = 0;
	}
	byte request = (byte)sfx_req;

	if (intro_armed &&
	    ((request >= 1 && request <= 6) || (!transport && !psq_pending() && !psq_playing())))
	{
		dx_audio_game(1);
	}
	sfx_req = 0;
	if (wanted == GAME && request >= 1 && request <= 6)
	{
		fx_pending = request;
	}
	if (transport)
	{
		if (psq_pending())
		{
			return;
		}
		if (!publish_controls(wanted, 1))
			return;
		byte status;
		if (wanted == MUSIC)
			status = psq_play(DX_MUS_TITLE + music_id);
		else if (wanted == GAME && bass_on)
			status = psq_play(DX_MUS_BASS);
		else
			status = psq_stop();
		if (status == PSQ_OK)
		{
			active = wanted;
			transport = 0;
			applied_bass = bass_on;

			control_valid = 0;
		}
		return;
	}
	if (active != GAME)
		return;
	byte current = publish_controls(GAME, 0);
	if (psq_pending())
		return;
	if (applied_bass != bass_on)
	{
		if (!current)
			return;

		byte song = bass_on ? DX_MUS_BASS : DX_MUS_STEP;
		if (psq_base(song, 2) == PSQ_OK)
			applied_bass = bass_on;
		return;
	}
	if (fx_pending)
	{
		byte request = fx_pending;
		byte song = request;
		if (request == DX_MUS_STEP)
			song = stepflip ? DX_MUS_STEP : DX_MUS_STEP2;
		byte mask = 0;
		for (byte c = 0; c < 3; c++)
			if (dx_songs[song].track[c].count)
				mask |= 1 << c;
		byte generation = psq_fx_generation();
		if (psq_fx_mask(song, dx_music_priority[request], mask) == PSQ_OK)
		{
			fx_pending = 0;
			if (request == DX_MUS_STEP)
			{
				step_generation = generation;
				step_wait = 1;
			}
		}
	}
}
