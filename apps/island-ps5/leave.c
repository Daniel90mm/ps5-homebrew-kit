// The way out of the app slot, and the log. The way out is gpu.h's own, so that there is one copy of it: this file is all that
// the island takes from there. shaders.h is empty here, because the game draws without the graphics chip.
#include <stdarg.h>
#ifndef NAME
#define NAME "island"                   // in front of each line of the program's output
#endif
#include "../gpu-memory/gpu.h"
#include "leave.h"

static FILE *book;

int log_open(const char *path) { return (book = fopen(path, "w")) != NULL; }

void say(const char *format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    SAY("%s", text);
    fflush(stdout);
    if (book) fprintf(book, "%s\n", text), fflush(book);
}

int in_app_slot(int count, char **words)
{
    app_slot_mode = getenv("BEAKLAB_APP_SLOT") != NULL || sceKernelGetDirectMemorySize() > 0;
    for (int i = 1; i < count; i++) app_slot_mode |= !strcmp(words[i], "--app-slot");
    return app_slot_mode;
}

void leave(int code)
{
    say(jobs_end() ? "no job runs any more" : "THE CHIP STILL WORKS ON A JOB: ending anyway");
    say("leaving with code %d", code);
    app_end(code);
}

void leave_on_signals(int code, void (*before)(int number)) { end_on_signals(code, before); }
