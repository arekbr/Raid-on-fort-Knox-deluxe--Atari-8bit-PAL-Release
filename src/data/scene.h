// Each maze has one screen map, four banks of indices into the shared glyph
// dictionary and a table of replacements for the nine vault cells.

#ifndef DX_SCENE_H
#define DX_SCENE_H
#include <atari/types.h>

static const byte dx_scene_dict[] = {
#embed lzo "../../assets/dict.bin"
};
static const byte dx_scene_m0_names[] = {
#embed lzo "../../assets/maze-1/names.bin"
};
static const byte dx_scene_m0_ids0[] = {
#embed lzo "../../assets/maze-1/ids0.bin"
};
static const byte dx_scene_m0_ids1[] = {
#embed lzo "../../assets/maze-1/ids1.bin"
};
static const byte dx_scene_m0_ids2[] = {
#embed lzo "../../assets/maze-1/ids2.bin"
};
static const byte dx_scene_m0_ids3[] = {
#embed lzo "../../assets/maze-1/ids3.bin"
};
static const byte dx_scene_m0_gold[] = {
#embed "../../assets/maze-1/gold.bin"
};
static const byte dx_scene_m1_names[] = {
#embed lzo "../../assets/maze-2/names.bin"
};
static const byte dx_scene_m1_ids0[] = {
#embed lzo "../../assets/maze-2/ids0.bin"
};
static const byte dx_scene_m1_ids1[] = {
#embed lzo "../../assets/maze-2/ids1.bin"
};
static const byte dx_scene_m1_ids2[] = {
#embed lzo "../../assets/maze-2/ids2.bin"
};
static const byte dx_scene_m1_ids3[] = {
#embed lzo "../../assets/maze-2/ids3.bin"
};
static const byte dx_scene_m1_gold[] = {
#embed "../../assets/maze-2/gold.bin"
};
static const byte dx_scene_m2_names[] = {
#embed lzo "../../assets/maze-3/names.bin"
};
static const byte dx_scene_m2_ids0[] = {
#embed lzo "../../assets/maze-3/ids0.bin"
};
static const byte dx_scene_m2_ids1[] = {
#embed lzo "../../assets/maze-3/ids1.bin"
};
static const byte dx_scene_m2_ids2[] = {
#embed lzo "../../assets/maze-3/ids2.bin"
};
static const byte dx_scene_m2_ids3[] = {
#embed lzo "../../assets/maze-3/ids3.bin"
};
static const byte dx_scene_m2_gold[] = {
#embed "../../assets/maze-3/gold.bin"
};
static const byte dx_scene_m3_names[] = {
#embed lzo "../../assets/maze-4/names.bin"
};
static const byte dx_scene_m3_ids0[] = {
#embed lzo "../../assets/maze-4/ids0.bin"
};
static const byte dx_scene_m3_ids1[] = {
#embed lzo "../../assets/maze-4/ids1.bin"
};
static const byte dx_scene_m3_ids2[] = {
#embed lzo "../../assets/maze-4/ids2.bin"
};
static const byte dx_scene_m3_ids3[] = {
#embed lzo "../../assets/maze-4/ids3.bin"
};
static const byte dx_scene_m3_gold[] = {
#embed "../../assets/maze-4/gold.bin"
};
static const byte *const dx_scene_names[4] = {dx_scene_m0_names, dx_scene_m1_names,
                                              dx_scene_m2_names, dx_scene_m3_names};
static const byte *const dx_scene_ids[4][4] = {
    {dx_scene_m0_ids0, dx_scene_m0_ids1, dx_scene_m0_ids2, dx_scene_m0_ids3},
    {dx_scene_m1_ids0, dx_scene_m1_ids1, dx_scene_m1_ids2, dx_scene_m1_ids3},
    {dx_scene_m2_ids0, dx_scene_m2_ids1, dx_scene_m2_ids2, dx_scene_m2_ids3},
    {dx_scene_m3_ids0, dx_scene_m3_ids1, dx_scene_m3_ids2, dx_scene_m3_ids3}};
static const byte *const dx_scene_gold[4] = {dx_scene_m0_gold, dx_scene_m1_gold, dx_scene_m2_gold,
                                             dx_scene_m3_gold};
static const byte dx_scene_block_start[4][4] = {
    {0, 5, 12, 17}, {0, 7, 12, 17}, {0, 8, 13, 18}, {0, 6, 12, 18}};
static const word dx_scene_gold_indices[9][4] = {
    {406, 407, 446, 447}, {408, 409, 448, 449}, {410, 411, 450, 451},
    {526, 527, 566, 567}, {528, 529, 568, 569}, {530, 531, 570, 571},
    {606, 607, 646, 647}, {608, 609, 648, 649}, {610, 611, 650, 651}};

#include "sprites.h"
#endif
