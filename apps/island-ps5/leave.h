// The log and the way out (leave.c). Everything that is said goes to the program's output, to the PS5's log, and to a file.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int log_open(const char *path);                                     // a new file for each start; 0: it cannot be written
__attribute__((format(printf, 1, 2))) void say(const char *format, ...);
int in_app_slot(int count, char **words);                           // call it first
// Asks the system to close the app; close everything before. Lets no new job of the graphics chip start, from any file, and waits
// up to 2 seconds for those that run (../gpu-memory/running.h). gpu.h's own ways out do the same.
__attribute__((noreturn)) void leave(int code);
// SIGTERM, the alarm and faults take the same way with this code. before: called with the signal's number when the chip is idle.
void leave_on_signals(int code, void (*before)(int number));
#ifdef __cplusplus
}
#endif
