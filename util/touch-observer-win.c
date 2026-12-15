#include <windows.h>
#include <process.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "touch-observer.h"

static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION gate;
static bool ready;
static volatile LONG running;
static volatile LONG lost;
static volatile LONG release_hints;
static HANDLE worker, stop_event, mapping, shared_mutex;
static struct touch_observer_frame *view;
static struct touch_observer_frame state;
static uint64_t last_instance;
static uint32_t stale_ms = 250;
static uint8_t press = 20, release = 10;

static BOOL CALLBACK init(PINIT_ONCE unused, PVOID arg, PVOID *context)
{
    (void) unused; (void) arg; (void) context;
    ready = InitializeCriticalSectionEx(&gate, 0, 0) != 0;
    return TRUE;
}

static void publish(struct touch_observer_frame *frame)
{
    DWORD result = WaitForSingleObject(shared_mutex, 0);
    if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED) {
        memcpy(view, frame, sizeof(*frame));
        ReleaseMutex(shared_mutex);
    }
}

static unsigned int __stdcall pump(void *unused)
{
    (void) unused;
    struct touch_observer_frame next;
    while (WaitForSingleObject(stop_event, 8) == WAIT_TIMEOUT) {
        if (!TryEnterCriticalSection(&gate)) continue;
        LONG hints = InterlockedExchange(&release_hints, 0);
        for (unsigned int i = 0; i < state.source_count; i++) {
            if (hints & (1 << i)) {
                touch_observer_clear(&state.sources[i],
                        (state.sources[i].flags & ~TOUCH_OBSERVER_VALID) |
                        TOUCH_OBSERVER_EXPIRED);
            }
            touch_observer_expire(&state.sources[i], GetTickCount64(), stale_ms);
        }
        state.sequence++;
        state.published_ms = GetTickCount64();
        state.dropped = (uint32_t) InterlockedCompareExchange(&lost, 0, 0);
        memcpy(&next, &state, sizeof(next));
        LeaveCriticalSection(&gate);
        publish(&next);
    }
    EnterCriticalSection(&gate);
    for (unsigned int i = 0; i < state.source_count; i++) {
        touch_observer_clear(&state.sources[i], 0);
    }
    state.enabled = 0;
    state.sequence++;
    state.published_ms = GetTickCount64();
    memcpy(&next, &state, sizeof(next));
    LeaveCriticalSection(&gate);
    publish(&next); /* If a reader is stalled, its own expiry releases inputs. */
    return 0;
}

void touch_observer_stop(void)
{
    InterlockedExchange(&running, 0);
    if (worker == NULL) return;
    SetEvent(stop_event);
    /* This optional worker only copies 6 KiB and uses zero-timeout IPC. It
       never waits for hardware, network peers, or a reader-owned mutex. */
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker); worker = NULL;
    UnmapViewOfFile(view); view = NULL;
    CloseHandle(mapping); mapping = NULL;
    CloseHandle(shared_mutex); shared_mutex = NULL;
    CloseHandle(stop_event); stop_event = NULL;
}

void touch_observer_start(const char *role, const wchar_t *config_path)
{
    char name[128], mutex_name[140];
    if (!GetPrivateProfileIntW(L"touch-websocket", L"enable", 0, config_path)) {
        touch_observer_stop();
        return;
    }
    if (worker != NULL) return;
    InitOnceExecuteOnce(&once, init, NULL, NULL);
    if (!ready) return;
    int configured_press = GetPrivateProfileIntW(
            L"touch-websocket", L"pressThreshold", 20, config_path);
    int configured_release = GetPrivateProfileIntW(
            L"touch-websocket", L"releaseThreshold", 10, config_path);
    int configured_stale = GetPrivateProfileIntW(
            L"touch-websocket", L"staleMs", 250, config_path);
    press = (uint8_t) (configured_press >= 1 && configured_press <= 255
            ? configured_press : 20);
    release = (uint8_t) (configured_release >= 0 && configured_release < press
            ? configured_release : 0);
    stale_ms = configured_stale >= 50 && configured_stale <= 10000
            ? (uint32_t) configured_stale : 250;
    snprintf(name, sizeof(name), "Local\\SegatoolsTouch.v1.%lu.%s",
            GetCurrentProcessId(), role);
    snprintf(mutex_name, sizeof(mutex_name), "%s.lock", name);
    shared_mutex = CreateMutexA(NULL, FALSE, mutex_name);
    mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
            0, sizeof(state), name);
    if (shared_mutex && mapping) {
        view = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(state));
    }
    stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!shared_mutex || !mapping || !view || !stop_event) goto fail;
    EnterCriticalSection(&gate);
    /* Preserve source names across a game stop/start, reset all state/counters. */
    char names[TOUCH_OBSERVER_SOURCES][64];
    for (unsigned int i = 0; i < TOUCH_OBSERVER_SOURCES; i++) {
        memcpy(names[i], state.sources[i].name, sizeof(names[i]));
    }
    memset(&state, 0, sizeof(state));
    memcpy(state.magic, "CHUTCH1", 8);
    state.schema = TOUCH_OBSERVER_SCHEMA; state.size = sizeof(state);
    state.pid = GetCurrentProcessId();
    state.instance = GetTickCount64();
    if (state.instance <= last_instance) state.instance = last_instance + 1;
    last_instance = state.instance;
    state.enabled = 1;
    for (unsigned int i = 0; i < TOUCH_OBSERVER_SOURCES; i++) {
        memcpy(state.sources[i].name, names[i], sizeof(names[i]));
        if (names[i][0]) state.source_count = i + 1;
    }
    InterlockedExchange(&lost, 0); InterlockedExchange(&release_hints, 0);
    LeaveCriticalSection(&gate);
    worker = (HANDLE) _beginthreadex(NULL, 0, pump, NULL, 0, NULL);
    if (!worker) goto fail;
    InterlockedExchange(&running, 1);
    return;
fail:
    if (view) UnmapViewOfFile(view);
    if (mapping) CloseHandle(mapping);
    if (shared_mutex) CloseHandle(shared_mutex);
    if (stop_event) CloseHandle(stop_event);
    view = NULL; mapping = shared_mutex = stop_event = NULL;
}

void touch_observer_name(unsigned int index, const char *name)
{
    InitOnceExecuteOnce(&once, init, NULL, NULL);
    if (!ready || index >= TOUCH_OBSERVER_SOURCES) return;
    EnterCriticalSection(&gate);
    snprintf(state.sources[index].name, sizeof(state.sources[index].name), "%s", name);
    if (state.source_count <= index) state.source_count = index + 1;
    LeaveCriticalSection(&gate);
}

void touch_observer_report(unsigned int index, const uint8_t *pressure,
        uint64_t hardware_ms, uint32_t flags)
{
    if (!InterlockedCompareExchange(&running, 0, 0)
            || index >= TOUCH_OBSERVER_SOURCES) return;
    if (!TryEnterCriticalSection(&gate)) {
        InterlockedIncrement(&lost);
        InterlockedOr(&release_hints, (LONG) (1 << index));
        return;
    }
    touch_observer_update(&state.sources[index], pressure, GetTickCount64(),
            hardware_ms, flags, press, release);
    if (state.source_count <= index) state.source_count = index + 1;
    LeaveCriticalSection(&gate);
}
