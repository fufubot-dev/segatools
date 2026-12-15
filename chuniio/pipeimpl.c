#include <windows.h>

#include <process.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "chuniio/leddata.h"
#include "chuniio/pipeimpl.h"

static bool pipe_update[LED_BOARDS_TOTAL];
static struct _chuni_led_data_buf_t pipe_write_buf[LED_BOARDS_TOTAL];
static SRWLOCK pipe_write_lock = SRWLOCK_INIT;
static HANDLE pipe_update_event;
static volatile LONG pipe_initialized;

static HRESULT pipe_create(LPHANDLE hPipe, LPCWSTR lpszPipename, DWORD dwBufSize)
{
    *hPipe = CreateNamedPipeW(
            lpszPipename,
            PIPE_ACCESS_OUTBOUND,
            PIPE_TYPE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES,
            dwBufSize,
            0,
            0,
            NULL);

    if (*hPipe == INVALID_HANDLE_VALUE) {
        return E_FAIL;
    }

    return S_OK;
}

static HRESULT pipe_write(HANDLE hPipe, LPCVOID lpBuffer, DWORD dwSize)
{
    DWORD cbWritten = 0;

    if (!WriteFile(hPipe, lpBuffer, dwSize, &cbWritten, NULL) || cbWritten != dwSize) {
        DWORD last_err = GetLastError();
        return (last_err == ERROR_BROKEN_PIPE) ? E_ABORT : E_FAIL;
    }

    return S_OK;
}

static unsigned int __stdcall chuni_io_led_pipe_thread_proc(void *ctx)
{
    static const LPCWSTR lpszPipename = L"\\\\.\\pipe\\chuni_led";
    struct _chuni_led_data_buf_t local_buf[LED_BOARDS_TOTAL];
    bool local_pending[LED_BOARDS_TOTAL];
    (void) ctx;

    for (;;) {
        HANDLE hPipe = INVALID_HANDLE_VALUE;
        bool fConnected;

        if (pipe_create(&hPipe, lpszPipename, LED_OUTPUT_TOTAL_SIZE_MAX) != S_OK) {
            Sleep(100);
            continue;
        }

        fConnected = ConnectNamedPipe(hPipe, NULL)
                ? true
                : (GetLastError() == ERROR_PIPE_CONNECTED);

        while (fConnected) {
            bool any_pending = false;

            AcquireSRWLockExclusive(&pipe_write_lock);
            for (int i = 0; i < LED_BOARDS_TOTAL; i++) {
                local_pending[i] = pipe_update[i];
                if (pipe_update[i]) {
                    local_buf[i] = pipe_write_buf[i];
                    pipe_update[i] = false;
                    any_pending = true;
                }
            }
            ReleaseSRWLockExclusive(&pipe_write_lock);

            if (!any_pending) {
                WaitForSingleObject(pipe_update_event, 100);
                continue;
            }

            for (int i = 0; i < LED_BOARDS_TOTAL; i++) {
                if (!local_pending[i]) {
                    continue;
                }

                if (pipe_write(
                        hPipe,
                        &local_buf[i],
                        (DWORD) (LED_OUTPUT_HEADER_SIZE + local_buf[i].data_len)) != S_OK) {
                    fConnected = false;
                    break;
                }
            }
        }

        FlushFileBuffers(hPipe);
        DisconnectNamedPipe(hPipe);
        CloseHandle(hPipe);
    }

    return 0;
}

HRESULT led_pipe_init(void)
{
    uintptr_t thread;

    if (InterlockedCompareExchange(&pipe_initialized, 1, 0) != 0) {
        return S_OK;
    }

    pipe_update_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (pipe_update_event == NULL) {
        InterlockedExchange(&pipe_initialized, 0);
        return E_FAIL;
    }

    AcquireSRWLockExclusive(&pipe_write_lock);
    for (int i = 0; i < LED_BOARDS_TOTAL; i++) {
        pipe_update[i] = false;
    }
    ReleaseSRWLockExclusive(&pipe_write_lock);

    thread = _beginthreadex(NULL, 0, chuni_io_led_pipe_thread_proc, NULL, 0, NULL);
    if (thread == 0) {
        CloseHandle(pipe_update_event);
        pipe_update_event = NULL;
        InterlockedExchange(&pipe_initialized, 0);
        return E_FAIL;
    }

    CloseHandle((HANDLE) thread);
    return S_OK;
}

void led_pipe_update(const struct _chuni_led_data_buf_t *data)
{
    if (data == NULL || data->board >= LED_BOARDS_TOTAL || pipe_update_event == NULL) {
        return;
    }

    AcquireSRWLockExclusive(&pipe_write_lock);
    memcpy(&pipe_write_buf[data->board], data, sizeof(struct _chuni_led_data_buf_t));
    pipe_update[data->board] = true;
    ReleaseSRWLockExclusive(&pipe_write_lock);

    SetEvent(pipe_update_event);
}
