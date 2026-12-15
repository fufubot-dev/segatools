#pragma once

#include <stddef.h>
#include <stdint.h>

#define TOUCH_OBSERVER_SCHEMA 1
#define TOUCH_OBSERVER_SOURCES 16
#define TOUCH_OBSERVER_CONNECTED 1
#define TOUCH_OBSERVER_VALID 2
#define TOUCH_OBSERVER_HARDWARE_TIME 4
#define TOUCH_OBSERVER_EXPIRED 8
#define TOUCH_OBSERVER_NATIVE_SOURCE 16

/* Fixed-width, pointer-free ABI shared by x86, x64 and the external bridge.
   Pressure retains chuniio ABI cell order; it is not an LED or hand ID. */
struct touch_observer_source {
    char name[64];
    uint32_t flags;
    uint32_t generation;
    uint64_t callback_ms;
    uint64_t hardware_ms;
    uint32_t sequence;
    uint32_t pressed;
    uint8_t pressure[32];
    uint32_t downs[32];
    uint32_t ups[32];
};

struct touch_observer_frame {
    char magic[8];
    uint32_t schema;
    uint32_t size;
    uint32_t source_count;
    uint32_t pid;
    uint64_t instance;
    uint64_t sequence;
    uint64_t published_ms;
    uint32_t enabled;
    uint32_t dropped;
    uint32_t reserved[2];
    struct touch_observer_source sources[TOUCH_OBSERVER_SOURCES];
};

_Static_assert(sizeof(struct touch_observer_source) == 384, "source ABI");
_Static_assert(offsetof(struct touch_observer_frame, sources) == 64, "header ABI");
_Static_assert(sizeof(struct touch_observer_frame) == 6208, "frame ABI");

void touch_observer_update(
        struct touch_observer_source *source, const uint8_t *pressure,
        uint64_t now, uint64_t hardware_ms, uint32_t flags,
        uint8_t press, uint8_t release);
void touch_observer_clear(struct touch_observer_source *source, uint32_t flags);
void touch_observer_expire(
        struct touch_observer_source *source, uint64_t now, uint32_t stale_ms);

#ifdef _WIN32
#include <windows.h>

/* Only start/stop perform lifecycle work. Report copies fixed-size state using
   TryEnterCriticalSection; there are no sockets, waits, allocation or callbacks. */
void touch_observer_start(const char *role, const wchar_t *config_path);
void touch_observer_stop(void);
void touch_observer_name(unsigned int index, const char *name);
void touch_observer_report(unsigned int index, const uint8_t *pressure,
        uint64_t hardware_ms, uint32_t flags);
#endif
