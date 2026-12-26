#ifndef DX_TITLE_MODEL_H
#define DX_TITLE_MODEL_H
#include <atari/types.h>
#define DX_TITLE_ACTORS 1
#define DX_TITLE_LEVEL 2
#define DX_TITLE_COLUMN 4
#define DX_TITLE_CLEAR 8
#define DX_TITLE_GUARD 0
#define DX_TITLE_THIEF 1
#define DX_TITLE_FLARE 2

typedef struct DXTitleObject
{
	int x2, y;
	byte frame, kind, visible;
} DXTitleObject;
typedef struct DXTitleState
{
	DXTitleObject object[6];
	byte active, dirty, level, scroll_char, scroll_bit, column[8];
} DXTitleState;
extern DXTitleState dx_title_state;
extern const byte dx_title_font[520];
extern const byte dx_title_scroll_text[252];
void dx_title_model_enter(word frame, byte level);
void dx_title_model_frame(word frame, byte level);
void dx_title_model_leave(void);
#pragma compile("dx_title_model.c")
#endif
