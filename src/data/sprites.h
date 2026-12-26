// Packed hardware sprite planes. Each image occupies 16 bytes per plane.

#ifndef DX_HW_ACTOR_H
#define DX_HW_ACTOR_H
#define DX_HW_GUARD_OFFSET 1280
#define DX_HW_FLARE_OFFSET 1600
static const byte dx_hw_actor[] = {
#embed "../../assets/sprites.bin"
};
#endif
