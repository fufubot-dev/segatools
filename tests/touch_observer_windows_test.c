/* Synthetic Windows-only mapping/lifecycle smoke test. No game or device IO. */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "util/touch-observer.h"

static HANDLE reader_mapping, reader_mutex;
static const struct touch_observer_frame *reader_view;

static struct touch_observer_frame read_frame(void)
{
    struct touch_observer_frame result;
    DWORD wait = WaitForSingleObject(reader_mutex, 100);
    assert(wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED);
    memcpy(&result, reader_view, sizeof(result));
    assert(ReleaseMutex(reader_mutex));
    return result;
}

static struct touch_observer_frame send_until(uint32_t mask, uint8_t *pressure)
{
    ULONGLONG deadline = GetTickCount64() + 1000;
    struct touch_observer_frame frame;
    do {
        touch_observer_report(0, pressure, GetTickCount64(),
                TOUCH_OBSERVER_CONNECTED | TOUCH_OBSERVER_VALID |
                TOUCH_OBSERVER_HARDWARE_TIME | TOUCH_OBSERVER_NATIVE_SOURCE);
        Sleep(10);
        frame = read_frame();
        if (frame.enabled && frame.source_count == 1 && frame.sources[0].pressed == mask) return frame;
    } while (GetTickCount64() < deadline);
    assert(!"observer failed to publish synthetic state");
    return frame;
}

int main(void)
{
    wchar_t directory[MAX_PATH], config[MAX_PATH];
    char name[128], lock_name[140];
    uint8_t pressure[32] = {0};
    assert(GetTempPathW(MAX_PATH, directory));
    assert(GetTempFileNameW(directory, L"stw", 0, config));
    assert(WritePrivateProfileStringW(L"touch-websocket", L"enable", L"1", config));
    assert(WritePrivateProfileStringW(L"touch-websocket", L"staleMs", L"50", config));
    touch_observer_start("smoke", config);
    touch_observer_name(0, "synthetic.dll");
    Sleep(30); /* Start with no consumer. */
    snprintf(name, sizeof(name), "Local\\SegatoolsTouch.v1.%lu.smoke", GetCurrentProcessId());
    snprintf(lock_name, sizeof(lock_name), "%s.lock", name);
    reader_mapping = OpenFileMappingA(FILE_MAP_READ, FALSE, name);
    reader_mutex = OpenMutexA(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, lock_name);
    assert(reader_mapping && reader_mutex);
    reader_view = MapViewOfFile(reader_mapping, FILE_MAP_READ, 0, 0, 6208);
    assert(reader_view);

    pressure[31] = 90;
    struct touch_observer_frame held = send_until((uint32_t) 1 << 31, pressure);
    assert(memcmp(held.magic, "CHUTCH1", 8) == 0 && held.size == 6208);
    /* A reader holding the cross-process mutex cannot block the game report. */
    assert(WaitForSingleObject(reader_mutex, 100) == WAIT_OBJECT_0);
    ULONGLONG start = GetTickCount64();
    for (int i = 0; i < 1000; i++) {
        touch_observer_report(0, pressure, GetTickCount64(), 23);
    }
    assert(GetTickCount64() - start < 500);
    Sleep(80); /* Publication and sample become old despite the reader lock. */
    assert(ReleaseMutex(reader_mutex));
    Sleep(20);
    struct touch_observer_frame expired = read_frame();
    assert(expired.sources[0].pressed == 0);

    held = send_until((uint32_t) 1 << 31, pressure);
    uint64_t epoch = held.instance;
    touch_observer_stop();
    assert(read_frame().enabled == 0);
    touch_observer_start("smoke", config);
    held = send_until((uint32_t) 1 << 31, pressure);
    assert(held.instance != epoch);
    pressure[31] = 0;
    struct touch_observer_frame up = send_until(0, pressure);
    assert(up.sources[0].ups[31] >= 1);
    assert(WritePrivateProfileStringW(L"touch-websocket", L"enable", L"0", config));
    touch_observer_start("smoke", config); /* Disabled config stops/frees writer. */
    assert(read_frame().enabled == 0);

    UnmapViewOfFile(reader_view);
    CloseHandle(reader_mapping);
    CloseHandle(reader_mutex);
    assert(OpenFileMappingA(FILE_MAP_READ, FALSE, name) == NULL);
    assert(DeleteFileW(config));
    puts("Windows synthetic observer lifecycle: PASS");
    return 0;
}
