#include "hooklib/path.h"
#include "hooklib/serial.c"

#include "custom_serial_hook.h"

HANDLE passthrough_handles[1024];
int passthrough_handles_size;
static SRWLOCK passthrough_handles_lock = SRWLOCK_INIT;
static BOOL (WINAPI *orig_CloseHandle)(HANDLE fd);
static BOOL WINAPI custom_CloseHandle(HANDLE fd);

/* RS232 API hooks */

static BOOL WINAPI custom_ClearCommBreak(HANDLE fd);
static BOOL WINAPI custom_ClearCommError(
    HANDLE fd,
    uint32_t *errors,
    COMSTAT *status);
static BOOL WINAPI custom_EscapeCommFunction(HANDLE fd, uint32_t func);
static BOOL WINAPI custom_GetCommMask(HANDLE fd, uint32_t *out);
static BOOL WINAPI custom_GetCommState(HANDLE fd, DCB *dcb);
static BOOL WINAPI custom_GetCommTimeouts(HANDLE fd, COMMTIMEOUTS *dest);
static BOOL WINAPI custom_PurgeComm(HANDLE fd, uint32_t flags);
static BOOL WINAPI custom_SetCommMask(HANDLE fd, uint32_t mask);
static BOOL WINAPI custom_SetCommState(HANDLE fd, const DCB *dcb);
static BOOL WINAPI custom_SetCommTimeouts(HANDLE fd, COMMTIMEOUTS *timeouts);
static BOOL WINAPI custom_SetupComm(HANDLE fd, uint32_t in_q, uint32_t out_q);
static BOOL WINAPI custom_SetCommBreak(HANDLE fd);

/* Link pointers */

static BOOL(WINAPI *orig_ClearCommBreak)(HANDLE fd);
static BOOL(WINAPI *orig_ClearCommError)(
    HANDLE fd,
    uint32_t *errors,
    COMSTAT *status);
static BOOL(WINAPI *orig_EscapeCommFunction)(HANDLE fd, uint32_t func);
static BOOL(WINAPI *orig_GetCommMask)(HANDLE fd, uint32_t *out);
static BOOL(WINAPI *orig_GetCommState)(HANDLE fd, DCB *dcb);
static BOOL(WINAPI *orig_GetCommTimeouts)(HANDLE fd, COMMTIMEOUTS *dest);
static BOOL(WINAPI *orig_PurgeComm)(HANDLE fd, uint32_t flags);
static BOOL(WINAPI *orig_SetCommMask)(HANDLE fd, uint32_t mask);
static BOOL(WINAPI *orig_SetCommState)(HANDLE fd, const DCB *dcb);
static BOOL(WINAPI *orig_SetCommTimeouts)(HANDLE fd, COMMTIMEOUTS *timeouts);
static BOOL(WINAPI *orig_SetupComm)(HANDLE fd, uint32_t in_q, uint32_t out_q);
static BOOL(WINAPI *orig_SetCommBreak)(HANDLE fd);

static struct hook_symbol custom_serial_syms[] = {
    {
        .name = "ClearCommError",
        .patch = custom_ClearCommError,
        .link = (void **)&orig_ClearCommError,
    },
    {
        .name = "EscapeCommFunction",
        .patch = custom_EscapeCommFunction,
        .link = (void **)&orig_EscapeCommFunction,
    },
    {
        .name = "GetCommMask",
        .patch = custom_GetCommMask,
        .link = (void **)&orig_GetCommMask,
    },
    {
        .name = "GetCommState",
        .patch = custom_GetCommState,
        .link = (void **)&orig_GetCommState,
    },
    {
        .name = "GetCommTimeouts",
        .patch = custom_GetCommTimeouts,
        .link = (void **)&orig_GetCommTimeouts,
    },
    {
        .name = "PurgeComm",
        .patch = custom_PurgeComm,
        .link = (void **)&orig_PurgeComm,
    },
    {
        .name = "SetCommMask",
        .patch = custom_SetCommMask,
        .link = (void **)&orig_SetCommMask,
    },
    {
        .name = "SetCommState",
        .patch = custom_SetCommState,
        .link = (void **)&orig_SetCommState,
    },
    {
        .name = "SetCommTimeouts",
        .patch = custom_SetCommTimeouts,
        .link = (void **)&orig_SetCommTimeouts,
    },
    {
        .name = "SetupComm",
        .patch = custom_SetupComm,
        .link = (void **)&orig_SetupComm,
    },
    {
        .name = "SetCommBreak",
        .patch = custom_SetCommBreak,
        .link = (void **)&orig_SetCommBreak,
    },
    {
        .name = "ClearCommBreak",
        .patch = custom_ClearCommBreak,
        .link = (void **)&orig_ClearCommBreak,
    },
    {
        .name = "CloseHandle",
        .patch = custom_CloseHandle,
        .link = (void **)&orig_CloseHandle,
    },
};

void custom_serial_hook_init(const struct serial_config *cfg)
{
    if (serial_hook_initted)
    {
        return;
    }

    if (cfg->enable)
    {
        int size = 0;
        char passthrough_config[255];
        char *com_port;

        strncpy(passthrough_config, cfg->passthrough, sizeof(passthrough_config) - 1);
        passthrough_config[sizeof(passthrough_config) - 1] = '\0';

        com_port = strtok(passthrough_config, " \t,;");
        while (com_port != NULL && size < SERIAL_PASSTHROUGH_MAX_PORTS)
        {
            if (_strnicmp(com_port, "\\\\.\\COM", 7) == 0) {
                snprintf(
                        serial_passthrough_filenames[size],
                        SERIAL_PASSTHROUGH_NAME_LEN,
                        "%s",
                        com_port);
            } else if (_strnicmp(com_port, "COM", 3) == 0) {
                snprintf(
                        serial_passthrough_filenames[size],
                        SERIAL_PASSTHROUGH_NAME_LEN,
                        "\\\\.\\%s",
                        com_port);
            } else {
                snprintf(
                        serial_passthrough_filenames[size],
                        SERIAL_PASSTHROUGH_NAME_LEN,
                        "\\\\.\\COM%s",
                        com_port);
            }
            serial_passthrough_filenames[size][SERIAL_PASSTHROUGH_NAME_LEN - 1] = '\0';
            size++;

            com_port = strtok(NULL, " \t,;");
        }
        serial_passthrough_filenames_size = size;
    }
    else
    {
        serial_passthrough_filenames_size = 0;
    }

    hook_table_apply(NULL, "kernel32.dll", custom_serial_syms, _countof(custom_serial_syms));
    serial_hook_initted = true;
}

static void custom_serial_add_handle(HANDLE fd)
{
    if (fd == NULL || fd == INVALID_HANDLE_VALUE) {
        return;
    }

    AcquireSRWLockExclusive(&passthrough_handles_lock);
    for (int i = 0; i < passthrough_handles_size; i++) {
        if (passthrough_handles[i] == fd) {
            ReleaseSRWLockExclusive(&passthrough_handles_lock);
            return;
        }
    }
    if (passthrough_handles_size < (int) _countof(passthrough_handles)) {
        passthrough_handles[passthrough_handles_size++] = fd;
    }
    ReleaseSRWLockExclusive(&passthrough_handles_lock);
}

void custom_serial_track_handle_a(const char *filename, HANDLE fd)
{
    char normalized[SERIAL_PASSTHROUGH_NAME_LEN];
    const char *cmp_name = filename;

    if (filename == NULL || fd == NULL || fd == INVALID_HANDLE_VALUE ||
            serial_passthrough_filenames_size <= 0) {
        return;
    }

    if (_strnicmp(filename, "COM", 3) == 0) {
        snprintf(normalized, sizeof(normalized), "\\\\.\\%s", filename);
        normalized[sizeof(normalized) - 1] = '\0';
        cmp_name = normalized;
    }

    for (int i = 0; i < serial_passthrough_filenames_size; i++) {
        if (_stricmp(cmp_name, serial_passthrough_filenames[i]) == 0) {
            custom_serial_add_handle(fd);
            return;
        }
    }
}

void custom_serial_track_handle_w(const wchar_t *filename, HANDLE fd)
{
    char ascii[SERIAL_PASSTHROUGH_NAME_LEN];
    int len;

    if (filename == NULL || fd == NULL || fd == INVALID_HANDLE_VALUE ||
            serial_passthrough_filenames_size <= 0) {
        return;
    }

    len = WideCharToMultiByte(
            CP_ACP,
            0,
            filename,
            -1,
            ascii,
            (int) sizeof(ascii),
            NULL,
            NULL);
    if (len <= 0) {
        return;
    }

    ascii[sizeof(ascii) - 1] = '\0';
    custom_serial_track_handle_a(ascii, fd);
}

void custom_serial_untrack_handle(HANDLE fd)
{
    if (fd == NULL || fd == INVALID_HANDLE_VALUE) {
        return;
    }

    AcquireSRWLockExclusive(&passthrough_handles_lock);
    for (int i = 0; i < passthrough_handles_size; i++) {
        if (passthrough_handles[i] == fd) {
            passthrough_handles[i] = passthrough_handles[--passthrough_handles_size];
            break;
        }
    }
    ReleaseSRWLockExclusive(&passthrough_handles_lock);
}

static BOOL WINAPI custom_CloseHandle(HANDLE fd)
{
    if (passthrough_handles_size > 0) {
        custom_serial_untrack_handle(fd);
    }
    if (orig_CloseHandle != NULL) {
        return orig_CloseHandle(fd);
    }
    return CloseHandle(fd);
}

BOOL is_passthrough_handle(HANDLE fd)
{
    BOOL found = FALSE;

    if (fd == NULL || fd == INVALID_HANDLE_VALUE || passthrough_handles_size == 0) {
        return FALSE;
    }

    AcquireSRWLockShared(&passthrough_handles_lock);
    for (int i = 0; i < passthrough_handles_size; i++)
    {
        if (fd == passthrough_handles[i]) {
            found = TRUE;
            break;
        }
    }
    ReleaseSRWLockShared(&passthrough_handles_lock);
    return found;
}

static BOOL WINAPI custom_ClearCommBreak(HANDLE fd)
{
    if (is_passthrough_handle(fd))
        return orig_ClearCommBreak(fd);
    else
        return my_ClearCommBreak(fd);
}
static BOOL WINAPI custom_ClearCommError(
    HANDLE fd,
    uint32_t *errors,
    COMSTAT *status)
{
    if (is_passthrough_handle(fd))
        return orig_ClearCommError(fd, errors, status);
    else
        return my_ClearCommError(fd, errors, status);
}
static BOOL WINAPI custom_EscapeCommFunction(HANDLE fd, uint32_t func)
{
    if (is_passthrough_handle(fd))
        return orig_EscapeCommFunction(fd, func);
    else
        return my_EscapeCommFunction(fd, func);
}
static BOOL WINAPI custom_GetCommMask(HANDLE fd, uint32_t *out)
{
    if (is_passthrough_handle(fd))
        return orig_GetCommMask(fd, out);
    else
        return my_GetCommMask(fd, out);
}
static BOOL WINAPI custom_GetCommState(HANDLE fd, DCB *dcb)
{
    if (is_passthrough_handle(fd))
        return orig_GetCommState(fd, dcb);
    else
        return my_GetCommState(fd, dcb);
}
static BOOL WINAPI custom_GetCommTimeouts(HANDLE fd, COMMTIMEOUTS *dest)
{
    if (is_passthrough_handle(fd))
        return orig_GetCommTimeouts(fd, dest);
    else
        return my_GetCommTimeouts(fd, dest);
}
static BOOL WINAPI custom_PurgeComm(HANDLE fd, uint32_t flags)
{
    if (is_passthrough_handle(fd))
        return orig_PurgeComm(fd, flags);
    else
        return my_PurgeComm(fd, flags);
}
static BOOL WINAPI custom_SetCommMask(HANDLE fd, uint32_t mask)
{
    if (is_passthrough_handle(fd))
        return orig_SetCommMask(fd, mask);
    else
        return my_SetCommMask(fd, mask);
}
static BOOL WINAPI custom_SetCommState(HANDLE fd, const DCB *dcb)
{
    if (is_passthrough_handle(fd))
        return orig_SetCommState(fd, dcb);
    else
        return my_SetCommState(fd, dcb);
}
static BOOL WINAPI custom_SetCommTimeouts(HANDLE fd, COMMTIMEOUTS *timeouts)
{
    if (is_passthrough_handle(fd))
        return orig_SetCommTimeouts(fd, timeouts);
    else
        return my_SetCommTimeouts(fd, timeouts);
}
static BOOL WINAPI custom_SetupComm(HANDLE fd, uint32_t in_q, uint32_t out_q)
{
    if (is_passthrough_handle(fd))
        return orig_SetupComm(fd, in_q, out_q);
    else
        return my_SetupComm(fd, in_q, out_q);
}
static BOOL WINAPI custom_SetCommBreak(HANDLE fd)
{
    if (is_passthrough_handle(fd))
        return orig_SetCommBreak(fd);
    else
        return my_SetCommBreak(fd);
}
