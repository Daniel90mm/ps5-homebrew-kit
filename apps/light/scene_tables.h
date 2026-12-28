// Where scene.h finds its tables: two blocks of memory for both the processor and the chip (scene.cl, scene_world.h).
#pragma once
#include "scene.h"

enum { NEAR_X = (TV_X + NEAR_SIZE - 1) / NEAR_SIZE, NEAR_Y = (TV_Y + NEAR_SIZE - 1) / NEAR_SIZE };
typedef struct Island {                              // the processor writes, the chip reads
    Scene scene;
    uint2 shade[TILES_X * TILES_Z];                  // these two change with every picture, the rest hardly ever
    uint4 cells[TILES_X * TILES_Z];
    Solid things[MOST_THINGS];
    uint ground[GROUND_X * GROUND_Z];
    uint2 volume[VOXELS_X * VOXELS_Y * VOXELS_Z], solid[VOXELS_X * VOXELS_Y * VOXELS_Z];
} Island;
// Only the chip. found: metres as bits, what (12 bits) and wet share (8 bits, from 24). light: pack_light.
typedef struct Between { float near_[NEAR_X * NEAR_Y]; uint2 found[TV_X * TV_Y]; uint light[TV_X * TV_Y]; } Between;

FN Land land_of(GLOBAL const Island *i)
{
    Land l; l.scene = &i->scene; l.ground = i->ground; l.volume = i->volume; l.solid = i->solid; l.cells = i->cells; l.things = i->things; l.shade = i->shade;
    return l;
}
