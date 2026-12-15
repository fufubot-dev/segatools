#include <windows.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "util/dprintf.h"
#include "util/inject_log_ipc.h"
#include "util/segatools-version.h"

static long dbg_buf_lock_init;
static CRITICAL_SECTION dbg_buf_lock;
static char dbg_buf[16384];
static size_t dbg_buf_pos;

#if defined(_M_X64) || defined(__x86_64__)
#define INJECT_LOG_FILE_NAME L"log_inject_x64.txt"
#else
#define INJECT_LOG_FILE_NAME L"log_inject_x86.txt"
#endif

static LONG inject_log_initted;
static LONG dprintf_banner_emitted;
static bool dprintf_file_enabled = true;
static wchar_t dprintf_log_file_path[MAX_PATH] = L"";

struct dprintf_ipc_state {
    HANDLE mapping;
    struct inject_log_ipc_shared *shared;
    char source[64];
};

static LONG dprintf_ipc_initted;
static struct dprintf_ipc_state dprintf_ipc;

static void dprintf_ipc_init_once(void);
static void dprintf_ipc_append_text(const char *text);
static void dprintf_ipc_append_line(const char *line);
static void dprintf_ipc_get_key_path(char *path, size_t count);
static void dprintf_ipc_get_source(char *out, size_t count);
static void dprintf_emit_version_banner_once(void);
static void dprintf_get_config_path_no_generate(wchar_t *path, size_t count);
static void dprintf_build_log_file_path(wchar_t *path, size_t count);

static void dprintf_get_config_path_no_generate(wchar_t *path, size_t count)
{
    DWORD read;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';
    read = GetEnvironmentVariableW(L"SEGATOOLS_CONFIG_PATH", path, (DWORD) count);

    if (read == 0 || read >= count || path[0] == L'\0') {
        wcscpy_s(path, count, L".\\segatools.ini");
    }
}

static void dprintf_build_log_file_path(wchar_t *path, size_t count)
{
    wchar_t cfg_path[MAX_PATH];
    wchar_t dir[MAX_PATH];
    size_t len;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';
    dprintf_get_config_path_no_generate(cfg_path, _countof(cfg_path));
    dprintf_file_enabled =
            GetPrivateProfileIntW(L"log", L"file", 0, cfg_path) != 0;

    GetPrivateProfileStringW(
            L"log",
            L"dir",
            L"",
            dir,
            _countof(dir),
            cfg_path);

    if (dir[0] == L'\0') {
        wcscpy_s(path, count, INJECT_LOG_FILE_NAME);
        return;
    }

    CreateDirectoryW(dir, NULL);
    wcscpy_s(path, count, dir);
    len = wcslen(path);

    if (len > 0 && path[len - 1] != L'\\' && path[len - 1] != L'/') {
        wcscat_s(path, count, L"\\");
    }

    wcscat_s(path, count, INJECT_LOG_FILE_NAME);
}

static void dprintf_log_init_once(void)
{
    LONG init;
    HANDLE f;

    init = InterlockedCompareExchange(&inject_log_initted, 1, 0);

    if (init != 0) {
        return;
    }

    dprintf_build_log_file_path(dprintf_log_file_path, _countof(dprintf_log_file_path));

    if (!dprintf_file_enabled || dprintf_log_file_path[0] == L'\0') {
        inject_log_initted = 2;
        return;
    }

    f = CreateFileW(
            dprintf_log_file_path,
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

    if (f != INVALID_HANDLE_VALUE) {
        CloseHandle(f);
    }

    inject_log_initted = 2;
}

static void dprintf_ipc_init_once(void)
{
    LONG init;
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    init = InterlockedCompareExchange(&dprintf_ipc_initted, 1, 0);

    if (init != 0) {
        while (dprintf_ipc_initted == 1) {
            Sleep(0);
        }

        return;
    }

    memset(&dprintf_ipc, 0, sizeof(dprintf_ipc));
    dprintf_ipc_get_key_path(key_path, sizeof(key_path));
    inject_log_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);
    dprintf_ipc_get_source(dprintf_ipc.source, sizeof(dprintf_ipc.source));

    dprintf_ipc.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*dprintf_ipc.shared),
            mapping_name);

    if (dprintf_ipc.mapping != NULL) {
        error = GetLastError();
        dprintf_ipc.shared = MapViewOfFile(
                dprintf_ipc.mapping,
                FILE_MAP_ALL_ACCESS,
                0,
                0,
                sizeof(*dprintf_ipc.shared));

        if (dprintf_ipc.shared == NULL) {
            CloseHandle(dprintf_ipc.mapping);
            dprintf_ipc.mapping = NULL;
        } else if (error != ERROR_ALREADY_EXISTS) {
            memset(dprintf_ipc.shared, 0, sizeof(*dprintf_ipc.shared));
        }
    }

    dprintf_ipc_initted = 2;
}

static void dprintf_file_append_a(const char *msg)
{
    HANDLE f;
    DWORD wrote;
    size_t len;

    if (msg == NULL) {
        return;
    }

    len = strlen(msg);
    if (len == 0) {
        return;
    }

    dprintf_log_init_once();

    if (!dprintf_file_enabled || dprintf_log_file_path[0] == L'\0') {
        return;
    }

    f = CreateFileW(
            dprintf_log_file_path,
            FILE_APPEND_DATA,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

    if (f == INVALID_HANDLE_VALUE) {
        return;
    }

    wrote = 0;
    WriteFile(f, msg, (DWORD) len, &wrote, NULL);
    CloseHandle(f);
}

static void dprintf_ipc_append_line(const char *line)
{
    LONG index;
    struct inject_log_ipc_entry *entry;
    char msg[INJECT_LOG_IPC_LINE_LEN];

    dprintf_ipc_init_once();

    if (dprintf_ipc.shared == NULL || line == NULL || line[0] == '\0') {
        return;
    }

    if (dprintf_ipc.source[0] != '\0') {
        snprintf(msg, sizeof(msg), "[%s] %s", dprintf_ipc.source, line);
    } else {
        snprintf(msg, sizeof(msg), "%s", line);
    }

    msg[sizeof(msg) - 1] = '\0';

    index = InterlockedIncrement(&dprintf_ipc.shared->next_seq) - 1;
    entry = &dprintf_ipc.shared->entries[index % INJECT_LOG_IPC_MAX_LINES];

    entry->text[0] = '\0';
    strncpy(entry->text, msg, sizeof(entry->text) - 1);
    entry->text[sizeof(entry->text) - 1] = '\0';
    MemoryBarrier();
    InterlockedExchange(&entry->seq, index + 1);
}

static void dprintf_ipc_append_text(const char *text)
{
    char line[INJECT_LOG_IPC_LINE_LEN];
    size_t len;

    if (text == NULL) {
        return;
    }

    len = 0;

    while (*text != '\0') {
        if (*text == '\r' || *text == '\n') {
            if (len > 0) {
                line[len] = '\0';
                dprintf_ipc_append_line(line);
                len = 0;
            }

            text++;
            continue;
        }

        if (len + 1 >= sizeof(line)) {
            line[len] = '\0';
            dprintf_ipc_append_line(line);
            len = 0;
        }

        line[len++] = *text++;
    }

    if (len > 0) {
        line[len] = '\0';
        dprintf_ipc_append_line(line);
    }
}

static void dprintf_ipc_get_key_path(char *path, size_t count)
{
    DWORD result;

    if (path == NULL || count == 0) {
        return;
    }

    result = GetCurrentDirectoryA((DWORD) count, path);

    if (result == 0 || result >= count) {
        strncpy(path, ".", count - 1);
        path[count - 1] = '\0';
    }
}

static void dprintf_ipc_get_source(char *out, size_t count)
{
    char path[MAX_PATH];
    const char *base;

    if (out == NULL || count == 0) {
        return;
    }

    out[0] = '\0';

    if (GetModuleFileNameA(NULL, path, _countof(path)) == 0) {
        return;
    }

    base = strrchr(path, '\\');

    if (base == NULL) {
        base = strrchr(path, '/');
    }

    base = (base != NULL) ? base + 1 : path;

#if defined(_M_X64) || defined(__x86_64__)
    snprintf(out, count, "%s/x64", base);
#else
    snprintf(out, count, "%s/x86", base);
#endif
    out[count - 1] = '\0';
}

static void dprintf_emit_version_banner_once(void)
{
    char line[160];

    if (InterlockedCompareExchange(&dprintf_banner_emitted, 1, 0) != 0) {
        return;
    }

    dprintf_ipc_init_once();

    if (dprintf_ipc.source[0] != '\0') {
        snprintf(
                line,
                sizeof(line),
                "%s started (%s)",
                SEGATOOLS_VERSION_TEXT,
                dprintf_ipc.source);
    } else {
        snprintf(line, sizeof(line), "%s started", SEGATOOLS_VERSION_TEXT);
    }

    line[sizeof(line) - 1] = '\0';
    dprintf_file_append_a(line);
    dprintf_file_append_a("\n");
    dprintf_ipc_append_line(line);
}

void dprintf(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    dprintfv(fmt, ap);
    va_end(ap);
}

void dprintfv(const char *fmt, va_list ap)
{
    long init;

    /* Static constructors in C are difficult to do in a way that works under
       both GCC and MSVC, so we have to use atomic ops to ensure that the
       buffer mutex is correctly initialized instead. */

    do {
        init = InterlockedCompareExchange(&dbg_buf_lock_init, 0, 1);

        if (init == 0) {
            /* We won the init race, global variable is now set to 1, other
               threads will spin until it becomes -1. */
            InitializeCriticalSection(&dbg_buf_lock);
            dbg_buf_lock_init = -1;
            init = -1;
        }
    } while (init >= 0);

    dprintf_emit_version_banner_once();

    EnterCriticalSection(&dbg_buf_lock);

    {
        int wrote;
        size_t remaining;

        if (dbg_buf_pos + 1 >= sizeof(dbg_buf)) {
            dbg_buf_pos = 0;
            dbg_buf[0] = '\0';
        }

        remaining = sizeof(dbg_buf) - dbg_buf_pos;
        wrote = vsnprintf_s(
                dbg_buf + dbg_buf_pos,
                remaining,
                remaining - 1,
                fmt,
                ap);

        if (wrote < 0) {
            OutputDebugStringA("dprintf: dropped oversized or invalid log message\n");
            dbg_buf_pos = 0;
            dbg_buf[0] = '\0';
            LeaveCriticalSection(&dbg_buf_lock);
            return;
        }

        dbg_buf_pos += (size_t) wrote;
    }

    if (strchr(dbg_buf, '\n') != NULL) {
        OutputDebugStringA(dbg_buf);
        dprintf_file_append_a(dbg_buf);
        dprintf_ipc_append_text(dbg_buf);
        dprintf_hook_invoke(dbg_buf);
        dbg_buf_pos = 0;
        dbg_buf[0] = '\0';
    }

    LeaveCriticalSection(&dbg_buf_lock);
}

void dwprintf(const wchar_t *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    dwprintfv(fmt, ap);
    va_end(ap);
}

void dwprintfv(const wchar_t *fmt, va_list ap)
{
    wchar_t msg[512];
    char msg_a[1536];
    int n;

    _vsnwprintf_s(msg, _countof(msg), _countof(msg) - 1, fmt, ap);
    OutputDebugStringW(msg);

    n = WideCharToMultiByte(
            CP_UTF8,
            0,
            msg,
            -1,
            msg_a,
            _countof(msg_a),
            NULL,
            NULL);

    if (n > 1) {
        dprintf_file_append_a(msg_a);
        dprintf_ipc_append_text(msg_a);
    }
}
