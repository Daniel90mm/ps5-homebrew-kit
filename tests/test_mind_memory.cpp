// machine_open_any against a PS5 that has only DIRECT_MB of direct memory: which size it takes. The stand-ins are test_mind_ps5.cpp's.
#define sceKernelAllocateDirectMemory other_allocate
#define sceKernelMapDirectMemory other_map
#define sceKernelMapNamedFlexibleMemory other_flexible
#include "test_mind_ps5.cpp"
#undef sceKernelAllocateDirectMemory
#undef sceKernelMapDirectMemory
#undef sceKernelMapNamedFlexibleMemory
#include "../apps/mind/machine_ps5.h"

extern "C" {
int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t bytes, size_t, int, int64_t *)
{
    return bytes > strtoull(getenv("DIRECT_MB"), NULL, 10) << 20 ? 0x80020023 : 0;
}
int32_t sceKernelMapDirectMemory(void **address, size_t bytes, int rights, int flags, int64_t, size_t) { return other_flexible(address, bytes, rights, flags, ""); }
int32_t sceKernelMapNamedFlexibleMemory(void **, size_t, int, int, const char *) { return 0x80020023; }
}

int main()
{
    const size_t sizes[] = {40 << 20, 30 << 20, 20 << 20};
    Machine machine;
    const int got = machine_open_any(&machine, 1 << 20, sizes, 3, 30, true, nullptr);
    char line[80];
    snprintf(line, sizeof line, "GOT %d, %zu MB", got, machine.size[GPU] >> 20);
    machine_say(line);
    machine_end(10);
}
