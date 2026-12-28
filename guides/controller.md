# The controller: vibration, triggers, light, touchpad

`apps/dualsense`: `pad.h` is every call, structure and ceiling; `dualsense.h` is named effects for a game.
Example: `apps/controller-lab`.

## The smallest use

```c
#include "dualsense.h"
static struct PadSystem calls;                  // static: a thread uses them
static struct DualSense feel;

int32_t user = 0;
pad_load(&calls, NULL);
if (calls.user_init) calls.user_init(NULL);
if (calls.pad_init) calls.pad_init();
calls.user_foreground(&user);
int32_t pad = calls.pad_open(user, 0, 0, NULL);
if (pad == PAD_ALREADY_OPEN) pad = calls.pad_handle(user, 0, 0);    // borrowed: never close it
ds_open(&feel, &calls, user, pad);              // 1: voice coils, 0: simple rumble, below 0: nothing
ds_settings(&feel, 80, 100, 50, 0);             // vibration, triggers, light in percent; mute

// each frame
static union PadRoom room;                      // more room than the state needs
calls.pad_read(pad, &room);
ds_frame(&feel, room.state.buttons, room.state.connected);
ds_play(&feel, DS_STEP, 0.7f, -1);              // a step on the left
ds_trigger(&feel, DS_RIGHT, DS_WINCH, 1);
ds_light(&feel, DS_LIGHT_LAMP, 0.8f);

// before the program ends
ds_close(&feel);
```

A trigger effect, a level and a light stay until you set another: `DS_FREE` with 0 lets the trigger go, `ds_level(&feel, DS_RAIN, 0)` ends the rain.
Setting the same value in every picture is fine. `apps/spark-tug/main.cpp` does all of it.

Check each call for `NULL`: `pad_load` finds them at run time and leaves out what is missing.

| Call | Values |
|---|---|
| `ds_level` | `DS_RAIN`, `DS_HEARTBEAT`, 0 to 1, go on until 0 |
| `ds_play` | `DS_STEP`, `DS_CLICK`, `DS_CREAK`, `DS_THUD`; loudness; side from -1 to 1 |
| `ds_trigger` | `DS_FREE`, `DS_DOOR`, `DS_OAR`, `DS_WINCH`, `DS_BOW`, `DS_TREMBLE`; amount 0 to 1 |
| `ds_light` | `DS_LIGHT_SYSTEM` gives the bar back; lamp, night, storm, danger, joy, fear, wonder, listen |

For your own effects, `pad.h` has the trigger modes: off; feedback (position 0 to 9, strength 0 to 8); weapon (start 2 to 7, end,
strength); vibration (position, amplitude, Hz); points (10 strengths); slope; vibration points.

## What we measured

One console, firmware 14.40, one controller held by one person, 26 December 2026.

- **Voice coils are a sound port.** `scePadSetVibrationMode(pad, 1)`, then `sceAudioOutOpen(user, 10, 0, 256, 48000, 1)`: 16-bit
  stereo, left and right grip, 256 frames or 5.3 ms a piece. Mode 2 is the simple rumble.
- **A peak of 8192 of 32767 could not be felt. At 26000 everything was felt except the rain.** 26000 is now the ceiling (`MOST_HAPTIC`).
- **Trigger strength 5 of 8 made door, oar and winch feel the same.** The ceiling is now 8. We have no careful comparison at 8 yet.
- The touchpad is 1920 x 1080 and reports two fingers, no more.
- The light bar takes red, green and blue. We stay below 160 of 255 by choice.

## Traps

1. **A virtual controller locked the real one out.** A tool made one for remote control; the system disconnected the real controller,
   and it could not come back by Bluetooth or USB. Open the controller the normal way only, as above.
2. **0x80920004 means already open.** Borrow the handle and do not close it.
3. **Button bit 0x80000000 means that the system has the controller** (its own menu is open). Treat all buttons as up.
4. **Call `ds_frame` every frame.** Without it all goes quiet after 0.5 s, so a hung game does not leave the motors on.
5. **The sound call waits, one piece at a time.** So it has its own thread, and two buffers in turn: the port may still read the last one.
6. **Give `scePadReadState` 512 bytes.** We know 120 of them.
7. **Motion sensors: public sources disagree** about which three numbers are acceleration and which are turning speed. Not tested here.

The ceilings in `pad.h` are our caution, not limits of the hardware. Raise one only while somebody holds the controller.
