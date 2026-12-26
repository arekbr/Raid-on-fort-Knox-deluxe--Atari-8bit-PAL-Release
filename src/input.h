#ifndef RFK_INPUT_H
#define RFK_INPUT_H

#include <atari/types.h>

extern volatile char joystick;

extern volatile char keycode;

#define INPUT_KEY_NONE 64

#define INPUT_KEY_P 0x0a
#define INPUT_KEY_L 0x00
#define INPUT_KEY_SEMI 0x02
#define INPUT_KEY_PERIOD 0x22
#define INPUT_KEY_SPACE 0x21

extern const char input_keytab[4];

void input_poll(void);

extern volatile byte input_ev;

extern volatile byte dx_input_joy, dx_input_key, dx_input_start;

byte input_getin(void);

#pragma compile("input.c")

#endif
