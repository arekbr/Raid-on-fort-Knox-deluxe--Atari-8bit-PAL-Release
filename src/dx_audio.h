#ifndef RFK_DX_AUDIO_H
#define RFK_DX_AUDIO_H
#include <atari/pseq.h>

#define MUS_TITLE 0
#define MUS_BONUS 1
#define MUS_OVER 2
#define MUS_INTRO 3
byte dx_audio_init(void);
PSQ_ASYNC __noinline void dx_audio_tick(void);
void dx_audio_service(void);
void dx_audio_play(byte song);

void dx_audio_intro(void);
void dx_audio_stop(void);
void dx_audio_game(byte on);
void dx_audio_bass_toggle(void);
byte dx_audio_playing(void);
#pragma compile("dx_audio.c")
#endif
