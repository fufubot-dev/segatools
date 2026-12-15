#include <windows.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "hook/pe.h"

#include "hooklib/spike.h"

#include "util/crashlog.h"
#include "util/dprintf.h"

static void spike_hook_read_config(const wchar_t *spike_file);
static void spike_log_get_config_path_no_generate(wchar_t *path, size_t count);
static void spike_log_build_file_path(wchar_t *path, size_t count);
static void spike_log_init_once(void);
static void spike_log_append_a(const char *msg);
static void spike_log_output_a(const char *msg);
static void spike_log_output_w(const wchar_t *msg);
static LONG spike_log_initted;
static bool spike_log_file_enabled = true;
static wchar_t spike_log_file_path[MAX_PATH] = L"";
static wchar_t spike_log_config_path[MAX_PATH] = L"";

#if defined(_M_X64) || defined(__x86_64__)
#define SPIKE_INJECT_LOG_FILE_NAME L"log_inject_x64.txt"
#else
#define SPIKE_INJECT_LOG_FILE_NAME L"log_inject_x86.txt"
#endif

static void spike_log_get_config_path_no_generate(wchar_t *path, size_t count)
{
    DWORD read;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';

    if (spike_log_config_path[0] != L'\0') {
        wcscpy_s(path, count, spike_log_config_path);
        return;
    }

    read = GetEnvironmentVariableW(L"SEGATOOLS_CONFIG_PATH", path, (DWORD) count);

    if (read == 0 || read >= count || path[0] == L'\0') {
        wcscpy_s(path, count, L".\\segatools.ini");
    }
}

static void spike_log_build_file_path(wchar_t *path, size_t count)
{
    wchar_t cfg_path[MAX_PATH];
    wchar_t dir[MAX_PATH];
    size_t len;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';
    spike_log_get_config_path_no_generate(cfg_path, _countof(cfg_path));
    spike_log_file_enabled =
            GetPrivateProfileIntW(L"log", L"file", 0, cfg_path) != 0;

    GetPrivateProfileStringW(
            L"log",
            L"dir",
            L"",
            dir,
            _countof(dir),
            cfg_path);

    if (dir[0] == L'\0') {
        wcscpy_s(path, count, SPIKE_INJECT_LOG_FILE_NAME);
        return;
    }

    CreateDirectoryW(dir, NULL);
    wcscpy_s(path, count, dir);
    len = wcslen(path);

    if (len > 0 && path[len - 1] != L'\\' && path[len - 1] != L'/') {
        wcscat_s(path, count, L"\\");
    }

    wcscat_s(path, count, SPIKE_INJECT_LOG_FILE_NAME);
}

static void spike_log_init_once(void)
{
    LONG init;
    HANDLE f;

    init = InterlockedCompareExchange(&spike_log_initted, 1, 0);

    if (init != 0) {
        return;
    }

    spike_log_build_file_path(spike_log_file_path, _countof(spike_log_file_path));

    if (!spike_log_file_enabled || spike_log_file_path[0] == L'\0') {
        spike_log_initted = 2;
        return;
    }

    f = CreateFileW(
            spike_log_file_path,
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

    if (f != INVALID_HANDLE_VALUE) {
        CloseHandle(f);
    }

    spike_log_initted = 2;
}

static void spike_log_append_a(const char *msg)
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

    spike_log_init_once();

    if (!spike_log_file_enabled || spike_log_file_path[0] == L'\0') {
        return;
    }

    f = CreateFileW(
            spike_log_file_path,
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

static void spike_log_output_a(const char *msg)
{
    OutputDebugStringA(msg);
    spike_log_append_a(msg);
}

static void spike_log_output_w(const wchar_t *msg)
{
    char msg_a[1536];
    int n;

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
        spike_log_append_a(msg_a);
    }
}

/* Spike functions. Their "style" is named after the libc function they bear
   the closest resemblance to. */

static void spike_fn_puts(const char *msg)
{
    char line[512];

    sprintf_s(line, _countof(line), "%s\n", msg);
    spike_log_output_a(line);
}

static void spike_fn_fputs(const char *msg)
{
    spike_log_output_a(msg);
}

static void spike_fn_printf(const char *fmt, ...)
{
    char line[512];
    va_list ap;

    va_start(ap, fmt);
    vsprintf_s(line, _countof(line), fmt, ap);
    strcat(line, "\n");
    spike_log_output_a(line);
}

static void spike_fn_vprintf(
        const char *proc,
        int line_no,
        const char *fmt,
        va_list ap)
{
    char msg[512];
    char line[512];

    vsprintf_s(msg, _countof(msg), fmt, ap);
    sprintf_s(line, _countof(line), "%s:%i: %s", proc, line_no, msg);
    spike_log_output_a(line);
}

static void spike_fn_vwprintf(
        const wchar_t *proc,
        int line_no,
        const wchar_t *fmt,
        va_list ap)
{
    wchar_t msg[512];
    wchar_t line[512];

    vswprintf_s(msg, _countof(msg), fmt, ap);
    swprintf_s(line, _countof(line), L"%s:%i: %s", proc, line_no, msg);
    spike_log_output_w(line);
}

static void spike_fn_perror(
        int a1,
        int a2,
        int error,
        const char *file,
        int line_no,
        const char *msg)
{
    char line[512];

    sprintf_s(
            line,
            _countof(line),
            "%s:%i:%08x: %s\n",
            file,
            line_no,
            error,
            msg);

    spike_log_output_a(line);
}

/* Spike inserters */

static void spike_insert_jmp(ptrdiff_t rva, void *proc)
{
    uint8_t *base;
    uint8_t *target;
    uint8_t *func_ptr;
    uint32_t delta;

    base = (uint8_t *) GetModuleHandleW(NULL);

    target = base + rva;
    func_ptr = proc;
    delta = func_ptr - target - 4; /* -4: EIP delta, after end of target insn */

    pe_patch(target, &delta, sizeof(delta));
}

static void spike_insert_ptr(ptrdiff_t rva, void *ptr)
{
    uint8_t *base;
    uint8_t *target;

    base = (uint8_t *) GetModuleHandleW(NULL);
    target = base + rva;

    pe_patch(target, &ptr, sizeof(ptr));
}

static void spike_insert_log_levels(ptrdiff_t rva, size_t count)
{
    uint8_t *base;
    uint32_t *levels;
    size_t i;

    base = (uint8_t *) GetModuleHandleW(NULL);
    levels = (uint32_t *) (base + rva);

    for (i = 0 ; i < count ; i++) {
        levels[i] = 255;
    }
}

/* Config reader */

void spike_hook_init(const wchar_t *ini_file)
{
    wchar_t module[MAX_PATH];
    wchar_t path[MAX_PATH];
    const wchar_t *basename;
    const wchar_t *slash;

    assert(ini_file != NULL);
    wcsncpy_s(
            spike_log_config_path,
            _countof(spike_log_config_path),
            ini_file,
            _TRUNCATE);
    crashlog_hook_init();
    spike_log_init_once();

    /* Get the filename (strip path) of the host EXE */

    GetModuleFileNameW(NULL, module, _countof(module));
    slash = wcsrchr(module, L'\\');

    if (slash != NULL) {
        basename = slash + 1;
    } else {
        basename = module;
    }

    /* Check our INI file to see if any spikes are configured for this EXE.
       Normally we separate out config reading into a separate module... */

    GetPrivateProfileStringW(
            L"spike",
            basename,
            L"",
            path,
            _countof(path),
            ini_file);

    if (path[0] != L'\0') {
        dprintf("Spiking %S using config from %S\n", basename, path);
        spike_hook_read_config(path);
    }
}

static void spike_hook_read_config(const wchar_t *spike_file)
{
    int match;
    int count;
    int rva;
    char line[80];
    char *ret;
    FILE *f;

    f = _wfopen(spike_file, L"r");

    if (f == NULL) {
        dprintf("Error opening spike file %S\n", spike_file);

        return;
    }

    for (;;) {
        ret = fgets(line, sizeof(line), f);

        if (ret == NULL) {
            break;
        }

        if (line[0] == '#' || line[0] == '\r' || line[0] == '\n') {
            continue;
        }

        match = sscanf(line, "levels %i %i", &rva, &count);

        if (match == 2) {
            spike_insert_log_levels((ptrdiff_t) rva, count);
        }

        match = sscanf(line, "j_vprintf %i", &rva);

        if (match == 1) {
            spike_insert_jmp((ptrdiff_t) rva, spike_fn_vprintf);
        }

        match = sscanf(line, "j_vwprintf %i", &rva);

        if (match == 1) {
            spike_insert_jmp((ptrdiff_t) rva, spike_fn_vwprintf);
        }

        match = sscanf(line, "j_printf %i", &rva);

        if (match == 1) {
            spike_insert_jmp((ptrdiff_t) rva, spike_fn_printf);
        }

        match = sscanf(line, "j_puts %i", &rva);

        if (match == 1) {
            spike_insert_jmp((ptrdiff_t) rva, spike_fn_puts);
        }

        match = sscanf(line, "j_perror %i", &rva);

        if (match == 1) {
            spike_insert_jmp((ptrdiff_t) rva, spike_fn_perror);
        }

        match = sscanf(line, "c_fputs %i", &rva); /* c == "callback" */

        if (match == 1) {
            spike_insert_ptr((ptrdiff_t) rva, spike_fn_fputs);
        }
    }

    dprintf("Spike insertion complete\n");
    fclose(f);
}
