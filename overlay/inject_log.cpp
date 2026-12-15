#include "overlay/inject_log.h"

#include <windows.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "overlay/overlay-panel.h"
#include "util/inject_log_ipc.h"

struct overlay_inject_log_state {
    HANDLE mapping;
    struct inject_log_ipc_shared *shared;
    LONG next_index;
    char last_line[INJECT_LOG_IPC_LINE_LEN];
    bool initialized;
};

static struct overlay_inject_log_state overlay_inject_log;

static void overlay_inject_log_try_open(void);
static void overlay_inject_log_get_key_path(char *path, size_t count);

void overlay_inject_log_init(void)
{
    if (overlay_inject_log.initialized) {
        return;
    }

    memset(&overlay_inject_log, 0, sizeof(overlay_inject_log));
    overlay_inject_log.initialized = true;
}

void overlay_inject_log_poll(void)
{
    LONG published;

    overlay_inject_log_init();
    overlay_inject_log_try_open();

    if (overlay_inject_log.shared == NULL) {
        return;
    }

    published = overlay_inject_log.shared->next_seq;

    if (published - overlay_inject_log.next_index > INJECT_LOG_IPC_MAX_LINES) {
        overlay_inject_log.next_index = published - INJECT_LOG_IPC_MAX_LINES;
    }

    while (overlay_inject_log.next_index < published) {
        struct inject_log_ipc_entry *entry;
        LONG expected_seq;
        char line[INJECT_LOG_IPC_LINE_LEN];

        entry = &overlay_inject_log.shared->entries[
                overlay_inject_log.next_index % INJECT_LOG_IPC_MAX_LINES];
        expected_seq = overlay_inject_log.next_index + 1;

        if (entry->seq != expected_seq) {
            break;
        }

        strncpy(line, entry->text, sizeof(line) - 1);
        line[sizeof(line) - 1] = '\0';

        if (line[0] != '\0'
                && strcmp(line, overlay_inject_log.last_line) != 0) {
            overlay_log_message(NULL, line);
            strncpy(
                    overlay_inject_log.last_line,
                    line,
                    sizeof(overlay_inject_log.last_line) - 1);
            overlay_inject_log.last_line[
                    sizeof(overlay_inject_log.last_line) - 1] = '\0';
        }

        overlay_inject_log.next_index++;
    }
}

static void overlay_inject_log_try_open(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];

    if (overlay_inject_log.shared != NULL) {
        return;
    }

    overlay_inject_log_get_key_path(key_path, sizeof(key_path));
    inject_log_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    overlay_inject_log.mapping = OpenFileMappingA(
            FILE_MAP_READ,
            FALSE,
            mapping_name);

    if (overlay_inject_log.mapping == NULL) {
        return;
    }

    overlay_inject_log.shared = (struct inject_log_ipc_shared *) MapViewOfFile(
            overlay_inject_log.mapping,
            FILE_MAP_READ,
            0,
            0,
            sizeof(*overlay_inject_log.shared));

    if (overlay_inject_log.shared == NULL) {
        CloseHandle(overlay_inject_log.mapping);
        overlay_inject_log.mapping = NULL;

        return;
    }

    overlay_inject_log.next_index = overlay_inject_log.shared->next_seq;

    if (overlay_inject_log.next_index > INJECT_LOG_IPC_MAX_LINES) {
        overlay_inject_log.next_index -= INJECT_LOG_IPC_MAX_LINES;
    } else {
        overlay_inject_log.next_index = 0;
    }
}

static void overlay_inject_log_get_key_path(char *path, size_t count)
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
