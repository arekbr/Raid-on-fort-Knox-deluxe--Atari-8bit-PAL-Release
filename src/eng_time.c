// Poll input, process game ticks and publish sound changes between display updates.

#include "eng_time.h"
#include "logic.h"
#include "input.h"

void dx_audio_service(void);

word et_exec, et_late, et_drop;

static void et_one(void)
{
	zc_adv();
	if (tick_mask)
	{
		if (tick_late)
			et_drop++;
		else
			et_late++;
	}
	else
		et_exec++;

	if (dx_step_live && !tick_mask && !tm[0] && pcount)
		dx_step_owed();
	zc_tick();
}

__noinline void eng_poll(void)
{
	input_poll();
	zc_sample();
	while (zc_due())
		et_one();
	dx_audio_service();
}

__noinline void eng_poll1(void)
{
	input_poll();

	zc_now();
	if (zc_now_f == zc_lp_f && zc_now_g == zc_lp_g && zc_now_l < zc_wait_l)
	{
		dx_audio_service();
		return;
	}
	zc_sample();
	if (zc_due())
	{
		et_one();
		if (tick_mask)
			while (zc_due())
				et_one();
	}
	{
		byte dl = zc_nx_f - zc_now_f;
		byte dh = zc_nx_g - zc_now_g;
		if (zc_nx_f < zc_now_f)
			dh--;
		word w = 0;
		if (!dh)
		{
			if (!dl)
				w = zc_nx_l;
			else if (dl == 1)
				w = 0xffff;
		}
		zc_wait_l = w;
	}
	dx_audio_service();
}
