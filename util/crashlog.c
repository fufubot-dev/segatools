#include <windows.h>

#include <stdbool.h>
#include <stdio.h>
#include <wchar.h>

#include "util/crashlog.h"

#ifndef STATUS_HEAP_CORRUPTION
#define STATUS_HEAP_CORRUPTION ((DWORD)0xC0000374)
#endif

static LONG crashlog_initted;
static LONG crashlog_file_initted;
static LONG crashlog_logged;
static bool crashlog_file_enabled = true;
static wchar_t crashlog_file_path[MAX_PATH] = L"";

static LONG CALLBACK crashlog_unhandled_filter(EXCEPTION_POINTERS *ep);
static LONG CALLBACK crashlog_vectored_handler(EXCEPTION_POINTERS *ep);
static void crashlog_get_config_path_no_generate(wchar_t *path, size_t count);
static void crashlog_build_file_path(wchar_t *path, size_t count);
static void crashlog_write(const char *tag, EXCEPTION_POINTERS *ep);

static void crashlog_get_config_path_no_generate(wchar_t *path, size_t count)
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

static void crashlog_build_file_path(wchar_t *path, size_t count)
{
    wchar_t cfg_path[MAX_PATH];
    wchar_t dir[MAX_PATH];
    size_t len;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';
    crashlog_get_config_path_no_generate(cfg_path, _countof(cfg_path));
    crashlog_file_enabled =
            GetPrivateProfileIntW(L"log", L"file", 0, cfg_path) != 0;

    GetPrivateProfileStringW(
            L"log",
            L"dir",
            L"",
            dir,
            _countof(dir),
            cfg_path);

    if (dir[0] == L'\0') {
        wcscpy_s(path, count, L"segatools-crash.log");
        return;
    }

    CreateDirectoryW(dir, NULL);
    wcscpy_s(path, count, dir);
    len = wcslen(path);

    if (len > 0 && path[len - 1] != L'\\' && path[len - 1] != L'/') {
        wcscat_s(path, count, L"\\");
    }

    wcscat_s(path, count, L"segatools-crash.log");
}

void crashlog_hook_init(void)
{
    LONG init;

    do {
        init = InterlockedCompareExchange(&crashlog_initted, 1, 0);

        if (init == 0) {
            AddVectoredExceptionHandler(1, crashlog_vectored_handler);
            SetUnhandledExceptionFilter(crashlog_unhandled_filter);
            crashlog_initted = 2;
            init = 2;
        }
    } while (init == 1);
}

static void crashlog_write(const char *tag, EXCEPTION_POINTERS *ep)
{
    SYSTEMTIME st;
    char line[1024];
    DWORD wrote;
    HANDLE f;
    HANDLE first;
    LONG file_init;
    int n;
    DWORD code;
    PVOID addr;

    GetLocalTime(&st);
    wrote = 0;
    code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : NULL;

    file_init = InterlockedCompareExchange(&crashlog_file_initted, 1, 0);

    if (file_init == 0) {
        crashlog_build_file_path(crashlog_file_path, _countof(crashlog_file_path));

        if (!crashlog_file_enabled || crashlog_file_path[0] == L'\0') {
            InterlockedExchange(&crashlog_file_initted, 2);
            return;
        }

        first = CreateFileW(crashlog_file_path,
                GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                NULL,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL,
                NULL);

        if (first != INVALID_HANDLE_VALUE) {
            CloseHandle(first);
        }

        InterlockedExchange(&crashlog_file_initted, 2);
    } else if (file_init == 1) {
        while (InterlockedCompareExchange(&crashlog_file_initted, 2, 2) != 2) {
            Sleep(0);
        }
    }

    if (!crashlog_file_enabled || crashlog_file_path[0] == L'\0') {
        return;
    }

    f = CreateFileW(crashlog_file_path,
            FILE_APPEND_DATA,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

    if (f == INVALID_HANDLE_VALUE) {
        return;
    }

    n = _snprintf_s(line,
            _countof(line),
            _TRUNCATE,
            "[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s pid=%lu tid=%lu code=0x%08lX addr=%p\r\n",
            (unsigned) st.wYear,
            (unsigned) st.wMonth,
            (unsigned) st.wDay,
            (unsigned) st.wHour,
            (unsigned) st.wMinute,
            (unsigned) st.wSecond,
            (unsigned) st.wMilliseconds,
            tag ? tag : "exception",
            (unsigned long) GetCurrentProcessId(),
            (unsigned long) GetCurrentThreadId(),
            (unsigned long) code,
            addr);

    if (n > 0) {
        WriteFile(f, line, (DWORD) n, &wrote, NULL);
    }

    if (ep && ep->ContextRecord) {
#if defined(_M_X64)
        n = _snprintf_s(line,
                _countof(line),
                _TRUNCATE,
                "RIP=%p RSP=%p RBP=%p RAX=%p RBX=%p RCX=%p RDX=%p RSI=%p RDI=%p\r\n",
                (void *) ep->ContextRecord->Rip,
                (void *) ep->ContextRecord->Rsp,
                (void *) ep->ContextRecord->Rbp,
                (void *) ep->ContextRecord->Rax,
                (void *) ep->ContextRecord->Rbx,
                (void *) ep->ContextRecord->Rcx,
                (void *) ep->ContextRecord->Rdx,
                (void *) ep->ContextRecord->Rsi,
                (void *) ep->ContextRecord->Rdi);
#elif defined(_M_IX86)
        n = _snprintf_s(line,
                _countof(line),
                _TRUNCATE,
                "EIP=%p ESP=%p EBP=%p EAX=%p EBX=%p ECX=%p EDX=%p ESI=%p EDI=%p\r\n",
                (void *) ep->ContextRecord->Eip,
                (void *) ep->ContextRecord->Esp,
                (void *) ep->ContextRecord->Ebp,
                (void *) ep->ContextRecord->Eax,
                (void *) ep->ContextRecord->Ebx,
                (void *) ep->ContextRecord->Ecx,
                (void *) ep->ContextRecord->Edx,
                (void *) ep->ContextRecord->Esi,
                (void *) ep->ContextRecord->Edi);
#else
        n = _snprintf_s(line, _countof(line), _TRUNCATE, "ContextRecord present\r\n");
#endif

        if (n > 0) {
            WriteFile(f, line, (DWORD) n, &wrote, NULL);
        }
    }

    n = _snprintf_s(line, _countof(line), _TRUNCATE, "----\r\n");

    if (n > 0) {
        WriteFile(f, line, (DWORD) n, &wrote, NULL);
    }

    CloseHandle(f);
}

static LONG CALLBACK crashlog_unhandled_filter(EXCEPTION_POINTERS *ep)
{
    crashlog_write("unhandled", ep);

    return EXCEPTION_CONTINUE_SEARCH;
}

static LONG CALLBACK crashlog_vectored_handler(EXCEPTION_POINTERS *ep)
{
    DWORD code;

    if (!ep || !ep->ExceptionRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    code = ep->ExceptionRecord->ExceptionCode;

    if ((code == STATUS_HEAP_CORRUPTION
            || code == EXCEPTION_ACCESS_VIOLATION
            || code == EXCEPTION_ILLEGAL_INSTRUCTION
            || code == EXCEPTION_STACK_OVERFLOW
            || code == EXCEPTION_IN_PAGE_ERROR)
            && InterlockedCompareExchange(&crashlog_logged, 1, 0) == 0) {
        if (code == STATUS_HEAP_CORRUPTION) {
            crashlog_write("vectored_heap_corruption", ep);
        } else {
            crashlog_write("vectored_fatal", ep);
        }
    }

    return EXCEPTION_CONTINUE_SEARCH;
}
