# The 3D renderer

`apps/light`: ray marching in compute kernels, straight into the TV's buffer. Read guides/chip.md first.

## Your own picture in one function

A look is a function from a pixel to a colour. `sample.h` is one: a dusk sky over a moving sea.

```c
// apps/light/mine.h
#pragma once
#include "gpuc.h"
FN float3 mine(Frame f, float x, float y)       // linear light
{
    float3 d = view_ray(f, x, y);
    return d.y > 0 ? f3(0.1f, 0.2f, 0.5f) : f3(0.02f, 0.05f, 0.05f);
}
```

    LOOK=mine.h:mine PICTURES=/tmp/pictures bash apps/light/build.sh

This tests the program on your computer, leaves its pictures in `/tmp/pictures`, and writes `build/light.elf`, which shows the look for
30 seconds. `bash apps/light/check_chip.sh apps/light/mine.h mine` counts the instructions.
`gpuc.h` makes one source work as OpenCL C on the chip and as C on the laptop.

## The renderer of Island

| File | What it holds |
|---|---|
| `scene.h` | shapes, surfaces, light and air |
| `scene_people.h`, `scene_houses.h`, `scene_plants.h`, `scene_opening.h` | what stands in the world |
| `scene_tables.h` | the two blocks of memory: Island (the processor writes) and Between (only the chip) |
| `scene.cl` | the six passes |
| `scene_world.h` | from the game's state to that memory |
| `../island-ps5/light_view.h` | the game's side: starts the chip, sets the width, goes back to the simple picture if the chip fails |

The six passes:

1. **near**: one ray for each block of 8 x 8, how far the way is free.
2. **find**: what each pixel sees. Things through a volume of distances and cells of 2 m, the ground through its heights.
3. **light**: sun, moon, lamps, shadows, the surface.
4. **mirror**: water and wet stone.
5. **air**: fog, light around the lamps, the beam of the tower.
6. **finish**: stretches to 1920 x 1080, colours, rain, the game's words on top. Writes the TV's buffer.

The width is a dial: it goes down at once when a picture takes over 11 ms, and up by 128 after 60 pictures with room; 960 at least.

    bash apps/light/scene_preview.sh pictures square 1920       # a picture on your computer, and its costs. Needs ImageMagick.
    bash apps/island-ps5/light_check.sh pictures 40             # the whole game's program on your computer

## What we measured

One console, firmware 14.40, 1920 x 1080 at 60 pictures a second, milliseconds of the chip for a picture:

| Scene | ms |
|---|---|
| title | 4.8 |
| village | 3.4 |
| talk | 2.9 |
| play | 6.2, at most 7.8 |

The title once measured by pass: near 0.04, find 1.25, light 0.77, mirror 1.98, air 0.24, finish 0.27.

## Traps

1. **Most of "find" is the number of steps of a ray, not the shapes.** The first pass and the volume of distances are what make it quick.
2. **The costs that `scene_preview.sh` prints are counted, not measured.** They are good for comparing two versions, not as milliseconds.
3. **Draw the words of the game last and unscaled**, or they get soft when the width goes down.
