// The machine of machine.h on the PS5: two pools of memory for the graphics chip, jobs, and the heat rule.
#pragma once
#include "machine.h"

#ifdef __cplusplus
extern "C" {
#define NEVER_RETURNS [[noreturn]]
#else
#define NEVER_RETURNS _Noreturn
#endif

// Loads the graphics library, tries one small job and takes the memory. Ends the program with a line in the log if one of
// these fails (gpu.h). The system ends it after the seconds given, whatever hangs.
void machine_open(struct Machine *machine, size_t shared, size_t graphics, unsigned seconds, bool app_slot);
// The same with the first of count sizes of graphics memory, from the largest down, that the PS5 does not refuse. Returns which.
// Only a refusal leads to the next size: a call for memory that never returns still hangs here.
// alive: called after each 64 MB that were cleared, for a watch that ends a program in which nothing moves; or NULL.
int machine_open_any(struct Machine *machine, size_t shared, const size_t *graphics, int count, unsigned seconds, bool app_slot, void (*alive)(void));
int machine_celsius(void);              // the hottest sensor that answers; 0: none does
// No new job starts, from whichever file, also chip.c's slices and pictures, and those that run get up to 2 seconds.
// machine_end and leave() do this by themselves (../gpu-memory/running.h).
void machine_finish(void);
void machine_end_on_signals(int code);  // SIGTERM, the alarm and faults end the program like machine_end(code). Call it first.
void machine_say(const char *line);     // to the PS5's log
NEVER_RETURNS void machine_end(int code);

#ifdef __cplusplus
}
#endif
