#ifndef DX_VIDEO_H
#define DX_VIDEO_H
#include <atari/types.h>

bool dx_video_init(volatile byte *arena, volatile byte *hud);
void dx_video_level(byte map, byte theme);
void dx_video_frame(void);

void dx_video_frame_idle(void);
__dynstack __noinline void dx_video_vbi_commit(void);
typedef void (*DXVideoDLI)(void);
__noinline DXVideoDLI dx_video_dli(void);

extern volatile byte dx_video_error;

#endif
