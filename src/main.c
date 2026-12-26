// Raid on Fort Knox - Deluxe Edition for Atari XL/XE (PAL)
// Original VIC-20 game developed by John Moynihan. (C) Commodore 1982.
// Built with Oscar64 by drmortalwombat and contributors.

#pragma stacksize(640)
#pragma heapsize(0)
#pragma section(vfont, 0, , , bss)
#pragma section(vhud, 0, , , bss)
#include <atari/atari.h>
#include <atari/lowram.h>
#include <atari/romram.h>
#include <string.h>
#include "logic.h"
#include "eng_time.h"
#include "input.h"

#include "dx_video.h"
#include "dx_actor.h"
#include "dx_services.h"
#include "dx_demo.h"
#include "dx_flow.h"
#include "dx_audio.h"
#pragma section(wdata, 0)
#pragma section(vwork, 0, , , bss)
#pragma section(dx_main_ro, 0)
#pragma section(dx_audio_ro, 0)
#pragma section(dx_main_state, 0, , , bss)
#pragma section(dxvideo_title, 0)
#pragma section(dx_pm_back, 0, , , bss)
#include "dx_video.c"

// Low RAM is cleared only after taking it over from the operating system.
#pragma region(pool_hud, 0x0800, 0x0d00, , , {vhud})
#pragma region(pool_work, 0x0d00, 0x14f8, , , {vwork})
#pragma region(pool_video, 0x1500, 0x1b00, , , {dxvideo_buffers})
#pragma region(pool_pm_back, 0x1b00, 0x2000, , , {dx_pm_back})
#pragma region(screen_state, 0xbc00, 0xc000, , , {dx_main_state})
#pragma region(low, 0x2080, 0x4000, , , {code, data, bss, wdata})
#pragma region(video, 0x4000, 0x6000, , , {vfont})
#pragma region(main, 0x6000, 0xbc00, , , {code, data, bss, wdata, heap, stack})

// The XEX loader copies these constants under the OS ROM, skipping hardware registers.
#pragma region(ro_title, 0xc000, 0xd000, , , {dxvideo_title, dx_main_ro})
#pragma region(ro_scene, 0xd800, 0xfffa, , , {dxvideo_scene, dx_audio_ro})
#pragma compile("maps.c")
#pragma bss(dx_pm_back)

__export volatile byte dx_pm_back[1280];
#pragma bss(vfont)
__export volatile byte dx_main_arena[8192];
#pragma align(dx_main_arena, 4096)
#pragma bss(vhud)
__export volatile byte dx_main_hud[1280];
#pragma bss(bss)

byte drawn_maze = 255;
static byte drawn_pal = 255, snd_title, snd_pal = 255, m_down, count_n;
static word actor_frame;
static byte actor_valid;

#define DX_KEY_M 0x25

// Repeated polls in the same frame share an actor snapshot.
static void actor_sample(void)
{
	word now = dx_frame_now();
	if (!actor_valid || now != actor_frame)
	{
		actor_frame = now;
		actor_valid = 1;
		dx_actor_snapshot(&dx_actor_input);
		dx_actor_frame();
	}
}

static void backdrop(void)
{
	byte maze = maze_index & 3;
	if (maze != drawn_maze || maze_index != drawn_pal)
	{
		dx_video_level(maze, maze_index & 3);
		drawn_maze = maze;
		drawn_pal = maze_index;
	}
	dx_view_hide();
}

__noinline void ui_splash(void)
{
	dx_demo_restore();
	backdrop();
	dx_view_hud_mode(DX_HUD_SPLASH);
	dx_flow_newgame();
}

__noinline void ui_title(void)
{
	dx_view_hide();
	dx_view_hud_mode(DX_HUD_TITLE);
	dx_title_enter();
	drawn_maze = drawn_pal = 255;
	snd_pal = 255;
	if (!(snd_title && dx_audio_playing()))
	{
		sfx_req = 0;
		dx_audio_play(MUS_TITLE);
		snd_title = 1;
	}
	dx_flow_title();
}

// Only one of the demo, the title scroller and the live pursuit logic owns this workspace
// at a time.
char *pursuit_platform_mem(void)
{
	return (char *)dx_demo_borrow();
}
__noinline void ui_level_start(void)
{
	dx_flow_stop();
	if (dx_title_on)
	{
		dx_title_leave();
		drawn_maze = drawn_pal = 255;
	}
	if ((maze_index & 3) != drawn_maze || maze_index != drawn_pal)
	{
		dx_video_level(maze_index & 3, maze_index & 3);
		drawn_maze = maze_index & 3;
		drawn_pal = maze_index;
	}

	if (demo_on)
		dx_demo_level();
	actor_frame = dx_frame_now();
	actor_valid = 1;
	dx_actor_snapshot(&dx_actor_input);
	dx_actor_start();
	dx_view_hud_mode(DX_HUD_GAME);
	dx_video_frame();
	snd_title = 0;
	sfx_req = 0;
	if (maze_index != snd_pal)
	{
		snd_pal = maze_index;
		dx_audio_intro();
		dx_flow_intro();
	}
	else
	{
		dx_audio_game(1);
	}
	eng_poll();
}

__noinline void ui_bonus(void)
{
	if (demo_on)
		dx_demo_pause();
	dx_view_hide();
	dx_view_hud_mode(DX_HUD_BONUS);
	drawn_maze = drawn_pal = 255;
	sfx_req = 0;
	dx_audio_play(MUS_BONUS);
	dx_flow_bonus();
}

__noinline void ui_death_step(char x)
{
	if (demo_on)
		dx_demo_death(x);
	if (x == 15)
	{
		byte sample_jiffy = dx_actor_input.jiffy, sample_frac = dx_actor_input.frac;
		byte keep_time = actor_valid && dx_frame_now() == actor_frame;
		dx_actor_snapshot(&dx_actor_input);
		if (keep_time)
		{
			dx_actor_input.jiffy = sample_jiffy;
			dx_actor_input.frac = sample_frac;
		}
	}
	dx_actor_death(x);
	actor_sample();
	dx_video_frame();
}

__noinline void ui_over(void)
{
	if (demo_on)
		return;
	dx_view_hud_mode(DX_HUD_OVER);
	drawn_maze = drawn_pal = 255;
	sfx_req = 0;
	dx_audio_play(MUS_OVER);
	dx_flow_over();
}

__noinline void ui_idle(void)
{
	eng_poll1();
	if (keycode == DX_KEY_M)
	{
		if (!m_down)
		{
			m_down = 1;
			dx_audio_bass_toggle();
		}
	}
	else
		m_down = 0;
	if (!dx_title_on)
		actor_sample();
	dx_video_frame_idle();
	dx_view_hud_frame();
	if (demo_on)
		dx_demo_frame(dx_frame_now());
	if (dx_flow_run)
		dx_flow_idle();
}

__noinline void ui_count_step(void)
{
	eng_poll();
	if (!(++count_n & 7))
	{
		dx_wait_frame();
		dx_view_hud_frame();
	}
}

void dx_demo_pump(void)
{
	dx_pump();
}

// Return one menu event in A without disturbing the caller's zero-page loop counter.
void ui_getin(void)
{
	__asm volatile {
		lda dx_demo_go
		beq native
		lda #0
		sta dx_demo_go
		lda #$85
		bne done
	native:
		lda input_ev
		ldx #0
		stx input_ev
	done:
	}
}

__export volatile byte dx_main_stage, dx_main_error;
__export volatile word dx_main_vbis;

__dynstack __noinline void dx_main_vbi_work(void)
{
	byte token = rr_open();
	dx_audio_tick();
	dx_video_vbi_commit();
	dx_main_vbis++;
	rr_close(token);
}

__dynstack __interrupt void dx_main_vbi(void)
{
	dx_main_vbi_work();
}

// Save the foreground temporaries used by the interrupt and exit through XITVBV.
__asm dx_main_bridge {
	lda __tmpy
	pha
	lda __tmp+4
	pha
	lda __tmp+5
	pha
	lda __tmp+6
	pha
	lda __tmp+7
	pha
	lda __tmp+8
	pha
	cld
	jsr dx_main_vbi
	pla
	sta __tmp+8
	pla
	sta __tmp+7
	pla
	sta __tmp+6
	pla
	sta __tmp+5
	pla
	sta __tmp+4
	pla
	sta __tmpy
	jmp $e45f
}
__asm dx_main_halt {
	jmp dx_main_halt
}
static void halt(byte error)
{
	dx_main_error = error;
	__asm {
		jmp dx_main_halt
	}
}

// Point ANTIC at a blank display list before reusing the old screen as game state.
int main(void)
{
	dx_main_stage = 1;
	if (!lr_takeover())
		halt(1);
	dx_main_stage = 2;

	__asm volatile {
		lda #0
		sta 0xd40e
		nop
		nop
	}

	for (word n = 0; n < LR_SIZE; n++)
		LR_BASE[n] = 0;
	dlblank[0] = 0x41;
	dlblank[1] = (byte)(word)dlblank;
	dlblank[2] = (byte)((word)dlblank >> 8);
	dlblank[3] = 0;
	os_sdlst = (word)dlblank;
	antic.dlist = (word)dlblank;
	for (word n = 0; n < LR_SCREEN_SIZE; n++)
		LR_SCREEN_BASE[n] = 0;
	if (!rr_install(0x40))
		halt(2);
	byte token = rr_open();
	dx_demo_init();
	if (!dx_demo_queue((word *)(dx_main_arena + 568)))
		halt(3);
	if (dx_audio_init())
		halt(4);
	if (!dx_video_init(dx_main_arena, dx_main_hud))
		halt(5);
	rr_close(token);
	dx_main_stage = 3;

	__asm {
		lda #6
		ldy #<dx_main_bridge
		ldx #>dx_main_bridge
		jsr $e45c
	}
	os_vdslst = dx_video_dli();
	antic.nmien = 0xc0;
	dx_services_start();
	dx_main_stage = 4;
	token = rr_open();
	logic_main();
	halt(6);
	return 0;
}
