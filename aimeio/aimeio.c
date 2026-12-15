#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <process.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

#include <errno.h>

#include "aimeio/aimeio.h"
#include "util/crc.h"
#include "util/card_overlay_ipc.h"
#include "util/dprintf.h"
#include "util/env.h"
#include "util/fg-detect.h"

#define UDP_PORT 40121

// Forward declaration for dynamic GetAdaptersAddresses
typedef ULONG (WINAPI *LPGETADAPTERSADDRESSES)(ULONG, ULONG, PVOID, PIP_ADAPTER_ADDRESSES, PULONG);

static SOCKET udp_sock = INVALID_SOCKET;
static uint32_t broadcast_addrs[16];
static int broadcast_addr_count = 0;
static bool udp_thread_active = false;

// Explicit declaration for some environments if needed
// extern FILE *_wfopen(const wchar_t *filename, const wchar_t *mode);

struct aime_io_config {
    wchar_t aime_path[MAX_PATH];
    wchar_t mifare_path[MAX_PATH];
    wchar_t felica_path[MAX_PATH];
    bool felica_gen;
    bool aime_gen;
    bool led_broadcast;
    uint8_t vk_scan;
    bool foreground_only;
    bool foreground_keyboard_only;
    wchar_t foreground_window_title[MAX_PATH];
};

#include "board/brokenithm-shm.h"


static struct aime_io_config aime_io_cfg;
static bool aime_io_fgdet_enabled;
static uint8_t aime_io_aime_id[10];
static uint8_t aime_io_mifare_block[32];
static uint8_t aime_io_felica_id[8];
static uint8_t aime_io_felica_pmm[8];
static bool aime_io_aime_id_present;
static bool aime_io_mifare_block_present;
static bool aime_io_felica_id_present;
static bool aime_io_felica_pmm_present;
static bool aime_io_radio_on = true;
static bool aime_io_update_mode;
static uint8_t aime_io_last_hex_status;


static uint32_t card_present_until = 0;
static uint32_t card_cooldown_until = 0;
static int saved_card_type = -1;
static uint8_t saved_aime_id[10];
static uint8_t saved_felica_id[8];
static uint8_t saved_felica_pmm[8];
static uint8_t saved_mifare_block[32];

static HANDLE FileMappingHandle = NULL;
static struct IPCMemoryInfo *FileMapping = NULL;

struct aime_io_card_overlay_state {
    HANDLE mapping;
    struct card_overlay_ipc_shared *shared;
    LONG last_command_seq;
    LONG last_reader_control_command_seq;
    bool initialized;
};

static struct aime_io_card_overlay_state aime_io_card_overlay;

static HRESULT aime_io_read_id_file(
        const wchar_t *path,
        uint8_t *bytes,
        size_t nbytes);
static HRESULT aime_io_generate_felica(
        const wchar_t *path,
        uint8_t *bytes,
        size_t nbytes);
static HRESULT aime_io_generate_aime(
        const wchar_t *path,
        uint8_t *bytes,
        size_t nbytes);
static void aime_io_card_overlay_init(void);
static void aime_io_card_overlay_get_key_path(char *path, size_t count);
static void aime_io_card_overlay_publish_files(void);
static void aime_io_card_overlay_publish_active(
        int card_type,
        int source_type,
        const char *primary,
        const char *secondary,
        bool present,
        DWORD until);
static void aime_io_card_overlay_publish_message(const char *message);
static void aime_io_card_overlay_clear_felica_details(void);
static void aime_io_card_overlay_write_wide_path(char *dst, size_t dst_count, const wchar_t *src);
static void aime_io_card_overlay_format_hex(
        const uint8_t *bytes,
        size_t nbytes,
        char *out,
        size_t out_count);
static void aime_io_card_overlay_publish_vfd_state(
        const struct aime_io_vfd_state *state);
static void aime_io_card_overlay_publish_vfd_text(
        const uint8_t *text,
        size_t text_len,
        const struct aime_io_vfd_state *state);
static int aime_io_vfd_get_codepage(uint8_t encoding);
static void aime_io_vfd_copy_display_text(
        char *dst,
        size_t dst_count,
        const uint8_t *text,
        size_t text_len,
        uint8_t encoding);
static HRESULT aime_io_card_overlay_read_file_text(
        const wchar_t *path,
        size_t expected_nbytes,
        char *out,
        size_t out_count);
static bool aime_io_background_keyboard_block_active(void);
static void aime_io_reset_present_flags(void);
static void aime_io_set_aime_card(
        const uint8_t *bytes,
        int source_type,
        DWORD now,
        const char *source_label);
static void aime_io_set_felica_card(
        const uint8_t *idm,
        const uint8_t *pmm,
        int source_type,
        DWORD now,
        const char *source_label);
static void aime_io_set_mifare_card(
        const uint8_t *block,
        size_t nbytes,
        int source_type,
        DWORD now,
        const char *source_label);
static HRESULT aime_io_scan_aime_file(DWORD now);
static HRESULT aime_io_scan_mifare_file(DWORD now);
static HRESULT aime_io_scan_felica_file(DWORD now);
static HRESULT aime_io_scan_random_felica(DWORD now);
static size_t aime_io_parse_hex_text(
        const char *text,
        uint8_t *bytes,
        size_t max_bytes);
static HRESULT aime_io_handle_manual_command(
        LONG command_type,
        const char *text,
        DWORD now);
static void aime_io_handle_overlay_command(DWORD now);
static void aime_io_card_overlay_publish_reader_state(void);
static void aime_io_card_overlay_publish_reader_controls(const char *status);
static void aime_io_handle_reader_control_command(DWORD now);


static void initSharedMemory()
{
    if (FileMapping) return;

    FileMappingHandle = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, BROKENITHM_SHM_NAME);
    if (!FileMappingHandle) {
        return;
    }

    FileMapping = (struct IPCMemoryInfo *)MapViewOfFile(FileMappingHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(struct IPCMemoryInfo));
    if (FileMapping) {
        dprintf("AimeIO DLL: Shared memory connected\n");
    }
}

static void aime_io_card_overlay_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (aime_io_card_overlay.initialized) {
        return;
    }

    memset(&aime_io_card_overlay, 0, sizeof(aime_io_card_overlay));
    aime_io_card_overlay_get_key_path(key_path, sizeof(key_path));
    card_overlay_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    aime_io_card_overlay.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*aime_io_card_overlay.shared),
            mapping_name);

    if (aime_io_card_overlay.mapping == NULL) {
        aime_io_card_overlay.initialized = true;
        return;
    }

    error = GetLastError();
    aime_io_card_overlay.shared = (struct card_overlay_ipc_shared *) MapViewOfFile(
            aime_io_card_overlay.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*aime_io_card_overlay.shared));

    if (aime_io_card_overlay.shared == NULL) {
        CloseHandle(aime_io_card_overlay.mapping);
        aime_io_card_overlay.mapping = NULL;
        aime_io_card_overlay.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(aime_io_card_overlay.shared, 0, sizeof(*aime_io_card_overlay.shared));
    }

    aime_io_card_overlay.last_command_seq = aime_io_card_overlay.shared->command_seq;
    aime_io_card_overlay.last_reader_control_command_seq =
            aime_io_card_overlay.shared->reader_control_command_seq;
    aime_io_card_overlay.initialized = true;
}

static void aime_io_card_overlay_get_key_path(char *path, size_t count)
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

static void aime_io_card_overlay_publish_files(void)
{
    HRESULT hr;

    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    aime_io_card_overlay_write_wide_path(
            aime_io_card_overlay.shared->aime_path,
            sizeof(aime_io_card_overlay.shared->aime_path),
            aime_io_cfg.aime_path);
    aime_io_card_overlay_write_wide_path(
            aime_io_card_overlay.shared->mifare_path,
            sizeof(aime_io_card_overlay.shared->mifare_path),
            aime_io_cfg.mifare_path);
    aime_io_card_overlay_write_wide_path(
            aime_io_card_overlay.shared->felica_path,
            sizeof(aime_io_card_overlay.shared->felica_path),
            aime_io_cfg.felica_path);

    hr = aime_io_card_overlay_read_file_text(
            aime_io_cfg.aime_path,
            sizeof(aime_io_aime_id),
            aime_io_card_overlay.shared->aime_file,
            sizeof(aime_io_card_overlay.shared->aime_file));
    if (FAILED(hr)) {
        strncpy(
                aime_io_card_overlay.shared->aime_file,
                "(invalid)",
                sizeof(aime_io_card_overlay.shared->aime_file) - 1);
        aime_io_card_overlay.shared->aime_file[
                sizeof(aime_io_card_overlay.shared->aime_file) - 1] = '\0';
    }

    hr = aime_io_card_overlay_read_file_text(
            aime_io_cfg.mifare_path,
            sizeof(aime_io_mifare_block),
            aime_io_card_overlay.shared->mifare_file,
            sizeof(aime_io_card_overlay.shared->mifare_file));
    if (FAILED(hr)) {
        strncpy(
                aime_io_card_overlay.shared->mifare_file,
                "(invalid)",
                sizeof(aime_io_card_overlay.shared->mifare_file) - 1);
        aime_io_card_overlay.shared->mifare_file[
                sizeof(aime_io_card_overlay.shared->mifare_file) - 1] = '\0';
    }

    hr = aime_io_card_overlay_read_file_text(
            aime_io_cfg.felica_path,
            sizeof(aime_io_felica_id),
            aime_io_card_overlay.shared->felica_file,
            sizeof(aime_io_card_overlay.shared->felica_file));
    if (FAILED(hr)) {
        strncpy(
                aime_io_card_overlay.shared->felica_file,
                "(invalid)",
                sizeof(aime_io_card_overlay.shared->felica_file) - 1);
        aime_io_card_overlay.shared->felica_file[
                sizeof(aime_io_card_overlay.shared->felica_file) - 1] = '\0';
    }

    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static void aime_io_card_overlay_publish_active(
        int card_type,
        int source_type,
        const char *primary,
        const char *secondary,
        bool present,
        DWORD until)
{
    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    aime_io_card_overlay.shared->active_type = card_type;
    aime_io_card_overlay.shared->active_source = source_type;
    aime_io_card_overlay.shared->active_present = present;
    aime_io_card_overlay.shared->active_until = until;

    if (primary != NULL) {
        strncpy(
                aime_io_card_overlay.shared->active_primary,
                primary,
                sizeof(aime_io_card_overlay.shared->active_primary) - 1);
        aime_io_card_overlay.shared->active_primary[
                sizeof(aime_io_card_overlay.shared->active_primary) - 1] = '\0';
    } else {
        aime_io_card_overlay.shared->active_primary[0] = '\0';
        aime_io_card_overlay_clear_felica_details();
    }

    if (secondary != NULL) {
        strncpy(
                aime_io_card_overlay.shared->active_secondary,
                secondary,
                sizeof(aime_io_card_overlay.shared->active_secondary) - 1);
        aime_io_card_overlay.shared->active_secondary[
                sizeof(aime_io_card_overlay.shared->active_secondary) - 1] = '\0';
    } else {
        aime_io_card_overlay.shared->active_secondary[0] = '\0';
        aime_io_card_overlay_clear_felica_details();
    }

    if (card_type != CARD_OVERLAY_CARD_FELICA) {
        aime_io_card_overlay_clear_felica_details();
    }

    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static void aime_io_card_overlay_clear_felica_details(void)
{
    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    aime_io_card_overlay.shared->felica_idm[0] = '\0';
    aime_io_card_overlay.shared->felica_pmm[0] = '\0';
    aime_io_card_overlay.shared->felica_minime_access_code[0] = '\0';
    aime_io_card_overlay.shared->felica_real_access_code[0] = '\0';
}

static void aime_io_card_overlay_publish_message(const char *message)
{
    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    if (message != NULL) {
        strncpy(
                aime_io_card_overlay.shared->message,
                message,
                sizeof(aime_io_card_overlay.shared->message) - 1);
        aime_io_card_overlay.shared->message[
                sizeof(aime_io_card_overlay.shared->message) - 1] = '\0';
    } else {
        aime_io_card_overlay.shared->message[0] = '\0';
    }

    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static void aime_io_card_overlay_publish_reader_state(void)
{
    char hex_status[16];

    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    aime_io_card_overlay.shared->aime_radio_on = aime_io_radio_on ? 1 : 0;
    aime_io_card_overlay.shared->aime_update_mode = aime_io_update_mode ? 1 : 0;
    aime_io_card_overlay.shared->aime_hex_status = aime_io_last_hex_status;

    snprintf(
            hex_status,
            sizeof(hex_status),
            "0x%02X",
            (unsigned int) aime_io_last_hex_status);
    hex_status[sizeof(hex_status) - 1] = '\0';

    if (aime_io_card_overlay.shared->aime_last_hex[0] == '\0') {
        strncpy(
                aime_io_card_overlay.shared->aime_last_hex,
                hex_status,
                sizeof(aime_io_card_overlay.shared->aime_last_hex) - 1);
        aime_io_card_overlay.shared->aime_last_hex[
                sizeof(aime_io_card_overlay.shared->aime_last_hex) - 1] = '\0';
    }

    InterlockedIncrement(&aime_io_card_overlay.shared->aime_extra_status_seq);
    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static void aime_io_card_overlay_publish_reader_controls(const char *status)
{
    struct overlay_control_item *item;

    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    strncpy(
            aime_io_card_overlay.shared->reader_control_title,
            "Reader Controls",
            sizeof(aime_io_card_overlay.shared->reader_control_title) - 1);
    aime_io_card_overlay.shared->reader_control_title[
            sizeof(aime_io_card_overlay.shared->reader_control_title) - 1] = '\0';

    memset(
            aime_io_card_overlay.shared->reader_controls,
            0,
            sizeof(aime_io_card_overlay.shared->reader_controls));
    aime_io_card_overlay.shared->reader_control_item_count = 6;
    aime_io_card_overlay.shared->reader_control_input_flags =
            CARD_OVERLAY_READER_INPUT_FLAG_HEX;
    strncpy(
            aime_io_card_overlay.shared->reader_control_input_label,
            "Card Input",
            sizeof(aime_io_card_overlay.shared->reader_control_input_label) - 1);
    aime_io_card_overlay.shared->reader_control_input_label[
            sizeof(aime_io_card_overlay.shared->reader_control_input_label) - 1] = '\0';

    item = &aime_io_card_overlay.shared->reader_controls[0];
    item->id = 1;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->group, "Card Actions", sizeof(item->group) - 1);
    strncpy(item->label, "Aime File", sizeof(item->label) - 1);

    item = &aime_io_card_overlay.shared->reader_controls[1];
    item->id = 2;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->group, "Card Actions", sizeof(item->group) - 1);
    strncpy(item->label, "FeliCa File", sizeof(item->label) - 1);

    item = &aime_io_card_overlay.shared->reader_controls[2];
    item->id = 3;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->group, "Card Actions", sizeof(item->group) - 1);
    strncpy(item->label, "Mifare File", sizeof(item->label) - 1);

    item = &aime_io_card_overlay.shared->reader_controls[3];
    item->id = 4;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->group, "Card Actions", sizeof(item->group) - 1);
    strncpy(item->label, "Random FeliCa", sizeof(item->label) - 1);

    item = &aime_io_card_overlay.shared->reader_controls[4];
    item->id = 7;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->group, "Card Actions", sizeof(item->group) - 1);
    strncpy(item->label, "Swipe Auto", sizeof(item->label) - 1);

    item = &aime_io_card_overlay.shared->reader_controls[5];
    item->id = 6;
    item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
    item->value = aime_io_radio_on ? 1 : 0;
    strncpy(item->group, "Reader", sizeof(item->group) - 1);
    strncpy(item->label, "Reader Radio", sizeof(item->label) - 1);

    if (status != NULL) {
        strncpy(
                aime_io_card_overlay.shared->reader_control_status,
                status,
                sizeof(aime_io_card_overlay.shared->reader_control_status) - 1);
        aime_io_card_overlay.shared->reader_control_status[
                sizeof(aime_io_card_overlay.shared->reader_control_status) - 1] = '\0';
    }

    InterlockedIncrement(&aime_io_card_overlay.shared->reader_control_publish_seq);
    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static void aime_io_card_overlay_publish_vfd_state(
        const struct aime_io_vfd_state *state)
{
    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL || state == NULL) {
        return;
    }

    aime_io_card_overlay.shared->vfd_encoding = state->encoding;
    aime_io_card_overlay.shared->vfd_text_speed = state->text_speed;
    aime_io_card_overlay.shared->vfd_scroll_enabled = state->scroll_enabled;
    aime_io_card_overlay.shared->vfd_rotate = state->rotate;
    aime_io_card_overlay.shared->vfd_brightness = state->brightness;
    aime_io_card_overlay.shared->vfd_screen_on = state->screen_on;
    aime_io_card_overlay.shared->vfd_h_scroll = state->h_scroll;
    aime_io_card_overlay.shared->vfd_cursor_x = state->cursor_x;
    aime_io_card_overlay.shared->vfd_cursor_y = state->cursor_y;
    aime_io_card_overlay.shared->vfd_wnd_x0 = state->wnd_x0;
    aime_io_card_overlay.shared->vfd_wnd_y0 = state->wnd_y0;
    aime_io_card_overlay.shared->vfd_wnd_x1 = state->wnd_x1;
    aime_io_card_overlay.shared->vfd_wnd_y1 = state->wnd_y1;
    aime_io_card_overlay.shared->vfd_clear_seq = state->clear_seq;
    InterlockedIncrement(&aime_io_card_overlay.shared->vfd_status_seq);
    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static int aime_io_vfd_get_codepage(uint8_t encoding)
{
    switch (encoding) {
    case VFD_ENC_GB2312:
        return 936;
    case VFD_ENC_BIG5:
        return 950;
    case VFD_ENC_SHIFT_JIS:
        return 932;
    case VFD_ENC_KSC5601:
        return 949;
    default:
        return 0;
    }
}

static void aime_io_vfd_copy_display_text(
        char *dst,
        size_t dst_count,
        const uint8_t *text,
        size_t text_len,
        uint8_t encoding)
{
    int codepage;
    int wide_len;
    WCHAR wide[256];
    int utf8_len;
    size_t i;
    size_t copy_len;

    if (dst == NULL || dst_count == 0) {
        return;
    }

    dst[0] = '\0';

    if (text == NULL || text_len == 0) {
        return;
    }

    codepage = aime_io_vfd_get_codepage(encoding);

    if (codepage != 0) {
        wide_len = MultiByteToWideChar(
                codepage,
                MB_USEGLYPHCHARS,
                (LPCCH) text,
                (int) text_len,
                wide,
                _countof(wide) - 1);

        if (wide_len > 0) {
            wide[wide_len] = L'\0';
            utf8_len = WideCharToMultiByte(
                    CP_UTF8,
                    0,
                    wide,
                    wide_len,
                    dst,
                    (int) dst_count - 1,
                    NULL,
                    NULL);

            if (utf8_len > 0) {
                dst[utf8_len] = '\0';
                return;
            }
        }
    }

    copy_len = text_len;

    if (copy_len >= dst_count) {
        copy_len = dst_count - 1;
    }

    for (i = 0; i < copy_len; i++) {
        unsigned char ch;

        ch = text[i];
        dst[i] = (ch >= 0x20 && ch < 0x7f) ? (char) ch : '.';
    }

    dst[copy_len] = '\0';
}

static void aime_io_card_overlay_publish_vfd_text(
        const uint8_t *text,
        size_t text_len,
        const struct aime_io_vfd_state *state)
{
    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    if (state != NULL) {
        aime_io_card_overlay_publish_vfd_state(state);
    }

    aime_io_vfd_copy_display_text(
            aime_io_card_overlay.shared->vfd_text,
            sizeof(aime_io_card_overlay.shared->vfd_text),
            text,
            text_len,
            state != NULL ? state->encoding : VFD_ENC_SHIFT_JIS);
    InterlockedIncrement(&aime_io_card_overlay.shared->vfd_status_seq);
    InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
}

static void aime_io_card_overlay_write_wide_path(char *dst, size_t dst_count, const wchar_t *src)
{
    int n;

    if (dst == NULL || dst_count == 0) {
        return;
    }

    dst[0] = '\0';

    if (src == NULL || src[0] == L'\0') {
        return;
    }

    n = WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int) dst_count, NULL, NULL);

    if (n <= 0) {
        dst[0] = '\0';
        return;
    }

    dst[dst_count - 1] = '\0';
}

static void aime_io_card_overlay_format_hex(
        const uint8_t *bytes,
        size_t nbytes,
        char *out,
        size_t out_count)
{
    size_t i;
    size_t pos;

    if (out == NULL || out_count == 0) {
        return;
    }

    out[0] = '\0';

    if (bytes == NULL) {
        return;
    }

    pos = 0;

    for (i = 0; i < nbytes && pos + 2 < out_count; i++) {
        int wrote;

        wrote = snprintf(out + pos, out_count - pos, "%02X", bytes[i]);

        if (wrote <= 0) {
            break;
        }

        pos += wrote;
    }

    out[out_count - 1] = '\0';
}

static HRESULT aime_io_card_overlay_read_file_text(
        const wchar_t *path,
        size_t expected_nbytes,
        char *out,
        size_t out_count)
{
    HRESULT hr;
    uint8_t bytes[32];

    if (out == NULL || out_count == 0) {
        return E_INVALIDARG;
    }

    out[0] = '\0';

    if (expected_nbytes > sizeof(bytes)) {
        return E_INVALIDARG;
    }

    hr = aime_io_read_id_file(path, bytes, expected_nbytes);

    if (hr == S_FALSE) {
        strncpy(out, "(missing)", out_count - 1);
        out[out_count - 1] = '\0';
        return hr;
    }

    if (FAILED(hr)) {
        return hr;
    }

    aime_io_card_overlay_format_hex(bytes, expected_nbytes, out, out_count);

    return S_OK;
}

static void aime_io_reset_present_flags(void)
{
    aime_io_aime_id_present = false;
    aime_io_mifare_block_present = false;
    aime_io_felica_id_present = false;
    aime_io_felica_pmm_present = false;
}

static void aime_io_set_aime_card(
        const uint8_t *bytes,
        int source_type,
        DWORD now,
        const char *source_label)
{
    char primary[CARD_OVERLAY_TEXT_LEN];
    char message[CARD_OVERLAY_TEXT_LEN];

    memcpy(saved_aime_id, bytes, sizeof(saved_aime_id));
    memcpy(aime_io_aime_id, bytes, sizeof(aime_io_aime_id));
    saved_card_type = 0;
    card_present_until = now + 200;
    card_cooldown_until = 0;
    aime_io_reset_present_flags();
    aime_io_aime_id_present = true;

    aime_io_card_overlay_format_hex(bytes, sizeof(saved_aime_id), primary, sizeof(primary));
    snprintf(message, sizeof(message), "Aime swipe ready%s%s",
            source_label != NULL ? " (" : "",
            source_label != NULL ? source_label : "");
    if (source_label != NULL) {
        strncat(message, ")", sizeof(message) - strlen(message) - 1);
    }

    aime_io_card_overlay_publish_active(
            CARD_OVERLAY_CARD_AIME,
            source_type,
            primary,
            NULL,
            true,
            card_present_until);
    aime_io_card_overlay_publish_message(message);
}

static void aime_io_set_felica_card(
        const uint8_t *idm,
        const uint8_t *pmm,
        int source_type,
        DWORD now,
        const char *source_label)
{
    char primary[CARD_OVERLAY_TEXT_LEN];
    char secondary[CARD_OVERLAY_TEXT_LEN];
    char message[CARD_OVERLAY_TEXT_LEN];
    static const uint8_t generic_pmm[8] = {0x00, 0xf1, 0x00, 0x00, 0x00, 0x01, 0x43, 0x00};

    memcpy(saved_felica_id, idm, sizeof(saved_felica_id));
    memcpy(aime_io_felica_id, idm, sizeof(aime_io_felica_id));

    if (pmm != NULL) {
        memcpy(saved_felica_pmm, pmm, sizeof(saved_felica_pmm));
        memcpy(aime_io_felica_pmm, pmm, sizeof(aime_io_felica_pmm));
    } else {
        memcpy(saved_felica_pmm, generic_pmm, sizeof(saved_felica_pmm));
        memcpy(aime_io_felica_pmm, generic_pmm, sizeof(aime_io_felica_pmm));
    }

    saved_card_type = 1;
    card_present_until = now + 200;
    card_cooldown_until = 0;
    aime_io_reset_present_flags();
    aime_io_felica_id_present = true;
    aime_io_felica_pmm_present = true;

    aime_io_card_overlay_format_hex(idm, sizeof(saved_felica_id), primary, sizeof(primary));
    aime_io_card_overlay_format_hex(saved_felica_pmm, sizeof(saved_felica_pmm), secondary, sizeof(secondary));
    snprintf(message, sizeof(message), "FeliCa swipe ready%s%s",
            source_label != NULL ? " (" : "",
            source_label != NULL ? source_label : "");
    if (source_label != NULL) {
        strncat(message, ")", sizeof(message) - strlen(message) - 1);
    }

    aime_io_card_overlay_publish_active(
            CARD_OVERLAY_CARD_FELICA,
            source_type,
            primary,
            secondary,
            true,
            card_present_until);
    aime_io_card_overlay_publish_message(message);
}

static void aime_io_set_mifare_card(
        const uint8_t *block,
        size_t nbytes,
        int source_type,
        DWORD now,
        const char *source_label)
{
    char primary[CARD_OVERLAY_TEXT_LEN];
    char message[CARD_OVERLAY_TEXT_LEN];

    memset(saved_mifare_block, 0, sizeof(saved_mifare_block));
    memset(aime_io_mifare_block, 0, sizeof(aime_io_mifare_block));
    memcpy(saved_mifare_block, block, nbytes);
    memcpy(aime_io_mifare_block, block, nbytes);

    saved_card_type = 2;
    card_present_until = now + 200;
    card_cooldown_until = 0;
    aime_io_reset_present_flags();
    aime_io_mifare_block_present = true;

    aime_io_card_overlay_format_hex(
            saved_mifare_block,
            sizeof(saved_mifare_block),
            primary,
            sizeof(primary));
    snprintf(message, sizeof(message), "Mifare swipe ready%s%s",
            source_label != NULL ? " (" : "",
            source_label != NULL ? source_label : "");
    if (source_label != NULL) {
        strncat(message, ")", sizeof(message) - strlen(message) - 1);
    }

    aime_io_card_overlay_publish_active(
            CARD_OVERLAY_CARD_MIFARE,
            source_type,
            primary,
            NULL,
            true,
            card_present_until);
    aime_io_card_overlay_publish_message(message);
}

static HRESULT aime_io_scan_aime_file(DWORD now)
{
    HRESULT hr;

    hr = aime_io_read_id_file(
            aime_io_cfg.aime_path,
            aime_io_aime_id,
            sizeof(aime_io_aime_id));

    if (hr != S_OK) {
        return hr;
    }

    aime_io_set_aime_card(aime_io_aime_id, CARD_OVERLAY_SOURCE_FILE, now, "aime.txt");
    return S_OK;
}

static HRESULT aime_io_scan_mifare_file(DWORD now)
{
    HRESULT hr;

    hr = aime_io_read_id_file(
            aime_io_cfg.mifare_path,
            aime_io_mifare_block,
            sizeof(aime_io_mifare_block));

    if (hr != S_OK) {
        return hr;
    }

    aime_io_set_mifare_card(
            aime_io_mifare_block,
            sizeof(aime_io_mifare_block),
            CARD_OVERLAY_SOURCE_FILE,
            now,
            "mifare.txt");
    return S_OK;
}

static HRESULT aime_io_scan_felica_file(DWORD now)
{
    HRESULT hr;

    hr = aime_io_read_id_file(
            aime_io_cfg.felica_path,
            aime_io_felica_id,
            sizeof(aime_io_felica_id));

    if (hr != S_OK) {
        return hr;
    }

    aime_io_set_felica_card(
            aime_io_felica_id,
            NULL,
            CARD_OVERLAY_SOURCE_FILE,
            now,
            "felica.txt");
    return S_OK;
}

static HRESULT aime_io_scan_random_felica(DWORD now)
{
    HRESULT hr;

    hr = aime_io_generate_felica(
            aime_io_cfg.felica_path,
            aime_io_felica_id,
            sizeof(aime_io_felica_id));

    if (FAILED(hr)) {
        return hr;
    }

    aime_io_set_felica_card(
            aime_io_felica_id,
            NULL,
            CARD_OVERLAY_SOURCE_GENERATED,
            now,
            "random");
    return S_OK;
}

static size_t aime_io_parse_hex_text(
        const char *text,
        uint8_t *bytes,
        size_t max_bytes)
{
    size_t count;
    int high;
    char ch;

    if (text == NULL || bytes == NULL) {
        return 0;
    }

    count = 0;
    high = -1;

    while ((ch = *text++) != '\0') {
        int value;

        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '-' || ch == ':') {
            continue;
        }

        if (ch >= '0' && ch <= '9') {
            value = ch - '0';
        } else if (ch >= 'a' && ch <= 'f') {
            value = ch - 'a' + 10;
        } else if (ch >= 'A' && ch <= 'F') {
            value = ch - 'A' + 10;
        } else {
            return 0;
        }

        if (high < 0) {
            high = value;
            continue;
        }

        if (count >= max_bytes) {
            return 0;
        }

        bytes[count++] = (uint8_t) ((high << 4) | value);
        high = -1;
    }

    if (high >= 0) {
        return 0;
    }

    return count;
}

static HRESULT aime_io_handle_manual_command(
        LONG command_type,
        const char *text,
        DWORD now)
{
    uint8_t bytes[32];
    size_t nbytes;

    nbytes = aime_io_parse_hex_text(text, bytes, sizeof(bytes));

    if (nbytes == 0) {
        aime_io_card_overlay_publish_message("Manual card input is empty or invalid");
        return E_FAIL;
    }

    switch (command_type) {
    case CARD_OVERLAY_CMD_SCAN_AUTO:
        if (nbytes == sizeof(saved_felica_id) || nbytes == sizeof(saved_felica_id) + sizeof(saved_felica_pmm)) {
            aime_io_set_felica_card(
                    bytes,
                    nbytes > sizeof(saved_felica_id) ? bytes + sizeof(saved_felica_id) : NULL,
                    CARD_OVERLAY_SOURCE_MANUAL,
                    now,
                    "manual");
            return S_OK;
        }

        if (nbytes == sizeof(saved_aime_id)) {
            aime_io_set_aime_card(bytes, CARD_OVERLAY_SOURCE_MANUAL, now, "manual");
            return S_OK;
        }

        if (nbytes == sizeof(saved_mifare_block)) {
            aime_io_set_mifare_card(
                    bytes,
                    sizeof(saved_mifare_block),
                    CARD_OVERLAY_SOURCE_MANUAL,
                    now,
                    "manual");
            return S_OK;
        }

        aime_io_card_overlay_publish_message(
                "Auto detect failed: use 8B/16B FeliCa, 10B Aime, or 32B Mifare");
        return E_FAIL;

    case CARD_OVERLAY_CMD_SCAN_MANUAL_AIME:
        if (nbytes != sizeof(saved_aime_id)) {
            aime_io_card_overlay_publish_message("Aime needs exactly 10 bytes");
            return E_FAIL;
        }

        aime_io_set_aime_card(bytes, CARD_OVERLAY_SOURCE_MANUAL, now, "manual");
        return S_OK;

    case CARD_OVERLAY_CMD_SCAN_MANUAL_FELICA:
        if (nbytes != sizeof(saved_felica_id)
                && nbytes != sizeof(saved_felica_id) + sizeof(saved_felica_pmm)) {
            aime_io_card_overlay_publish_message("FeliCa needs 8 bytes IDm or 16 bytes IDm+PMm");
            return E_FAIL;
        }

        aime_io_set_felica_card(
                bytes,
                nbytes > sizeof(saved_felica_id) ? bytes + sizeof(saved_felica_id) : NULL,
                CARD_OVERLAY_SOURCE_MANUAL,
                now,
                "manual");
        return S_OK;

    case CARD_OVERLAY_CMD_SCAN_MANUAL_MIFARE:
        if (nbytes != sizeof(saved_mifare_block)) {
            aime_io_card_overlay_publish_message("Mifare needs exactly 32 bytes");
            return E_FAIL;
        }

        aime_io_set_mifare_card(
                bytes,
                sizeof(saved_mifare_block),
                CARD_OVERLAY_SOURCE_MANUAL,
                now,
                "manual");
        return S_OK;
    }

    return E_NOTIMPL;
}

static HRESULT aime_io_clear_card_state(DWORD now)
{
    card_present_until = 0;
    card_cooldown_until = now + 2000;
    saved_card_type = -1;
    aime_io_reset_present_flags();
    memset(saved_aime_id, 0, sizeof(saved_aime_id));
    memset(saved_felica_id, 0, sizeof(saved_felica_id));
    memset(saved_felica_pmm, 0, sizeof(saved_felica_pmm));
    memset(saved_mifare_block, 0, sizeof(saved_mifare_block));
    memset(aime_io_aime_id, 0, sizeof(aime_io_aime_id));
    memset(aime_io_felica_id, 0, sizeof(aime_io_felica_id));
    memset(aime_io_felica_pmm, 0, sizeof(aime_io_felica_pmm));
    memset(aime_io_mifare_block, 0, sizeof(aime_io_mifare_block));

    if (FileMapping) {
        FileMapping->cardRead = 0;
        FileMapping->remoteCardRead = 0;
        FileMapping->remoteCardType = 0;
        memset(FileMapping->remoteCardId, 0, sizeof(FileMapping->remoteCardId));
        memset(FileMapping->remoteCardPmm, 0, sizeof(FileMapping->remoteCardPmm));
    }

    aime_io_card_overlay_publish_active(
            CARD_OVERLAY_CARD_NONE,
            CARD_OVERLAY_SOURCE_NONE,
            NULL,
            NULL,
            false,
            0);
    aime_io_card_overlay_publish_message("Card state cleared");

    return S_OK;
}

static void aime_io_handle_overlay_command(DWORD now)
{
    LONG seq;
    LONG command_type;
    HRESULT hr;
    char text[CARD_OVERLAY_TEXT_LEN];

    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    seq = aime_io_card_overlay.shared->command_seq;

    if (seq == aime_io_card_overlay.last_command_seq) {
        return;
    }

    command_type = aime_io_card_overlay.shared->command_type;
    strncpy(text, aime_io_card_overlay.shared->command_text, sizeof(text) - 1);
    text[sizeof(text) - 1] = '\0';

    hr = S_OK;

    switch (command_type) {
    case CARD_OVERLAY_CMD_SCAN_AIME_FILE:
        hr = aime_io_scan_aime_file(now);
        break;

    case CARD_OVERLAY_CMD_SCAN_FELICA_FILE:
        hr = aime_io_scan_felica_file(now);
        break;

    case CARD_OVERLAY_CMD_SCAN_MIFARE_FILE:
        hr = aime_io_scan_mifare_file(now);
        break;

    case CARD_OVERLAY_CMD_SCAN_AUTO:
    case CARD_OVERLAY_CMD_SCAN_MANUAL_AIME:
    case CARD_OVERLAY_CMD_SCAN_MANUAL_FELICA:
    case CARD_OVERLAY_CMD_SCAN_MANUAL_MIFARE:
        hr = aime_io_handle_manual_command(command_type, text, now);
        break;

    case CARD_OVERLAY_CMD_RANDOM_FELICA:
        hr = aime_io_scan_random_felica(now);
        break;

    case CARD_OVERLAY_CMD_CLEAR:
        hr = aime_io_clear_card_state(now);
        break;

    default:
        hr = E_NOTIMPL;
        break;
    }

    aime_io_card_overlay_publish_files();

    if (hr == S_FALSE) {
        aime_io_card_overlay_publish_message("Requested card file is missing");
    } else if (FAILED(hr) && command_type != CARD_OVERLAY_CMD_SCAN_AUTO
            && command_type != CARD_OVERLAY_CMD_SCAN_MANUAL_AIME
            && command_type != CARD_OVERLAY_CMD_SCAN_MANUAL_FELICA
            && command_type != CARD_OVERLAY_CMD_SCAN_MANUAL_MIFARE) {
        aime_io_card_overlay_publish_message("Card command failed");
    }

    aime_io_card_overlay.last_command_seq = seq;
    InterlockedExchange(&aime_io_card_overlay.shared->command_ack, seq);
}

static void aime_io_handle_reader_control_command(DWORD now)
{
    LONG command_id;
    LONG command_value;
    LONG seq;
    HRESULT hr;
    char text[CARD_OVERLAY_TEXT_LEN];
    const char *status;

    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared == NULL) {
        return;
    }

    seq = aime_io_card_overlay.shared->reader_control_command_seq;

    if (seq == aime_io_card_overlay.last_reader_control_command_seq) {
        return;
    }

    command_id = aime_io_card_overlay.shared->reader_control_command_id;
    command_value = aime_io_card_overlay.shared->reader_control_command_value;
    strncpy(
            text,
            aime_io_card_overlay.shared->reader_control_command_text,
            sizeof(text) - 1);
    text[sizeof(text) - 1] = '\0';
    hr = S_OK;
    status = NULL;

    switch (command_id) {
    case 1:
        hr = aime_io_scan_aime_file(now);
        status = "Loaded aime.txt";
        break;

    case 2:
        hr = aime_io_scan_felica_file(now);
        status = "Loaded felica.txt";
        break;

    case 3:
        hr = aime_io_scan_mifare_file(now);
        status = "Loaded mifare.txt";
        break;

    case 4:
        hr = aime_io_scan_random_felica(now);
        status = "Generated random FeliCa";
        break;

    case 6:
        if (command_value != 0) {
            hr = aime_io_nfc_radio_on(0);
        } else {
            hr = aime_io_nfc_radio_off(0);
        }
        break;

    case 7:
        hr = aime_io_handle_manual_command(CARD_OVERLAY_CMD_SCAN_AUTO, text, now);
        status = "Manual auto swipe loaded";
        break;

    case 8:
    default:
        hr = E_NOTIMPL;
        break;
    }

    if (hr == S_FALSE) {
        aime_io_card_overlay_publish_message("Requested card file is missing");
        status = "Requested card file is missing";
    } else if (FAILED(hr)) {
        if (aime_io_card_overlay.shared->message[0] != '\0') {
            status = aime_io_card_overlay.shared->message;
        } else {
            aime_io_card_overlay_publish_message("Reader control failed");
            status = "Reader control failed";
        }
    }

    aime_io_card_overlay_publish_files();
    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls(status);
    aime_io_card_overlay.last_reader_control_command_seq = seq;
    InterlockedExchange(&aime_io_card_overlay.shared->reader_control_command_ack, seq);
}

static void get_real_broadcast_addresses() {
    HMODULE hIphlp = LoadLibraryA("iphlpapi.dll");
    if (!hIphlp) return;

    LPGETADAPTERSADDRESSES pGetAdaptersAddresses = (LPGETADAPTERSADDRESSES)GetProcAddress(hIphlp, "GetAdaptersAddresses");
    if (!pGetAdaptersAddresses) {
        FreeLibrary(hIphlp);
        return;
    }

    ULONG outBufLen = 15000;
    PIP_ADAPTER_ADDRESSES pAddresses = (IP_ADAPTER_ADDRESSES *)malloc(outBufLen);
    if (!pAddresses) {
        FreeLibrary(hIphlp);
        return;
    }

    ULONG dwRetVal = pGetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, pAddresses, &outBufLen);
    if (dwRetVal == ERROR_BUFFER_OVERFLOW) {
        free(pAddresses);
        pAddresses = (IP_ADAPTER_ADDRESSES *)malloc(outBufLen);
        if (!pAddresses) {
            FreeLibrary(hIphlp);
            return;
        }
        dwRetVal = pGetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, pAddresses, &outBufLen);
    }

    if (dwRetVal == NO_ERROR) {
        PIP_ADAPTER_ADDRESSES pCurrAddresses = pAddresses;
        broadcast_addr_count = 0;
        while (pCurrAddresses && broadcast_addr_count < 16) {
            if (pCurrAddresses->OperStatus == IfOperStatusUp && pCurrAddresses->FirstUnicastAddress) {
                PIP_ADAPTER_UNICAST_ADDRESS pUnicast = pCurrAddresses->FirstUnicastAddress;
                if (pUnicast->Address.lpSockaddr->sa_family == AF_INET) {
                    struct sockaddr_in *sa_in = (struct sockaddr_in *)pUnicast->Address.lpSockaddr;
                    uint32_t ip = sa_in->sin_addr.s_addr;
                    uint32_t mask = 0;

                    if (pUnicast->OnLinkPrefixLength > 0) {
                        mask = _byteswap_ulong(0xFFFFFFFF << (32 - pUnicast->OnLinkPrefixLength));
                    } else {
                        mask = 0x00FFFFFF;
                    }

                    broadcast_addrs[broadcast_addr_count++] = ip | (~mask);
                }
            }
            pCurrAddresses = pCurrAddresses->Next;
        }
    }

    free(pAddresses);
    FreeLibrary(hIphlp);
}

static unsigned int __stdcall udp_listener_thread(void *arg) {
    struct sockaddr_in server_addr, client_addr;
    int client_addr_len = sizeof(client_addr);
    char buffer[512];

    udp_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (udp_sock == INVALID_SOCKET) return 0;

    BOOL broadcast = TRUE;
    setsockopt(udp_sock, SOL_SOCKET, SO_BROADCAST, (char *)&broadcast, sizeof(broadcast));

    DWORD timeout = 1000;
    setsockopt(udp_sock, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof(timeout));

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(UDP_PORT);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(udp_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        closesocket(udp_sock);
        return 0;
    }

    udp_thread_active = true;
    while (udp_thread_active) {
        int nread = recvfrom(udp_sock, buffer, sizeof(buffer), 0, (struct sockaddr *)&client_addr, &client_addr_len);
        if (nread > 0) {
            initSharedMemory();
            if (!FileMapping) continue;

            /* Handle both ASCII and binary prefixes for better compatibility:
               'F' or 0x01: FeliCa
               'A' or 0x02: Aime
               'M' or 0x03: Mifare */
            if ((buffer[0] == 'F' || buffer[0] == 0x01) && nread >= 9) {
                // FeliCa: Prefix + 8 bytes IDm [+ 8 bytes PMm]
                FileMapping->remoteCardRead = 1;
                FileMapping->remoteCardType = 1;
                memcpy(FileMapping->remoteCardId, buffer + 1, 8);
                if (nread >= 17) {
                    memcpy(FileMapping->remoteCardPmm, buffer + 9, 8);
                } else {
                    /* Default to generic PMm to avoid crash in Brokenithm/Chusan */
                    uint8_t generic_pmm[8] = {0x00, 0xf1, 0x00, 0x00, 0x00, 0x01, 0x43, 0x00};
                    memcpy(FileMapping->remoteCardPmm, generic_pmm, 8);
                }
            } else if ((buffer[0] == 'A' || buffer[0] == 0x02) && nread >= 11) {
                // Aime: Prefix + 10 bytes Access Code
                FileMapping->remoteCardRead = 1;
                FileMapping->remoteCardType = 0;
                memcpy(FileMapping->remoteCardId, buffer + 1, 10);
            } else if ((buffer[0] == 'M' || buffer[0] == 0x03) && nread >= 11) {
                // Mifare: Prefix + UID
                FileMapping->remoteCardRead = 1;
                FileMapping->remoteCardType = 2;
                memcpy(FileMapping->remoteCardId, buffer + 1, nread > 11 ? 10 : nread - 1);
            }

        }
    }


    closesocket(udp_sock);
    return 0;
}

static void aime_io_config_read(
        struct aime_io_config *cfg,
        const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    GetPrivateProfileStringW(
            L"aime",
            L"aimePath",
            L"DEVICE\\aime.txt",
            cfg->aime_path,
            _countof(cfg->aime_path),
            filename);

     GetPrivateProfileStringW(
            L"aime",
            L"mifarePath",
            L"DEVICE\\mifare.txt",
            cfg->mifare_path,
            _countof(cfg->mifare_path),
            filename);

    GetPrivateProfileStringW(
            L"aime",
            L"felicaPath",
            L"DEVICE\\felica.txt",
            cfg->felica_path,
            _countof(cfg->felica_path),
            filename);

    cfg->felica_gen = GetPrivateProfileIntW(
            L"aime",
            L"felicaGen",
            1,
            filename);

    cfg->aime_gen = GetPrivateProfileIntW(
            L"aime",
            L"aimeGen",
            0,
            filename);

    cfg->led_broadcast = GetPrivateProfileIntW(
            L"aime",
            L"ledBroadcast",
            1,
            filename) != 0;

    cfg->vk_scan = GetPrivateProfileIntW(
            L"aime",
            L"scan",
            VK_RETURN,
            filename);
    cfg->foreground_only = GetPrivateProfileIntW(
            L"io4",
            L"foreground",
            0,
            filename) != 0;
    cfg->foreground_keyboard_only = GetPrivateProfileIntW(
            L"io4",
            L"foregroundKeyboardOnly",
            0,
            filename) != 0;
    GetPrivateProfileStringW(
            L"window",
            L"chusanTitle",
            L"teaGfx DirectX Release",
            cfg->foreground_window_title,
            _countof(cfg->foreground_window_title),
            filename);
}

static bool aime_io_background_keyboard_block_active(void)
{
    if (aime_io_fgdet_enabled) {
        fgdet_poll();
    }

    return aime_io_cfg.foreground_only
            && aime_io_cfg.foreground_keyboard_only
            && !fgdet_in_foreground();
}

static HRESULT aime_io_read_id_file(
        const wchar_t *path,
        uint8_t *bytes,
        size_t nbytes)
{
    HRESULT hr;
    FILE *f;
    size_t i;
    int byte;
    int r;

    f = _wfopen(path, L"r");

    if (f == NULL) {
        return S_FALSE;
    }

    memset(bytes, 0, nbytes);

    for (i = 0 ; i < nbytes ; i++) {
        r = fscanf(f, "%02x ", &byte);

        if (r != 1) {
            hr = E_FAIL;
            dprintf("AimeIO DLL: %S: fscanf[%i] failed: %i\n",
                    path,
                    (int) i,
                    r);

            goto end;
        }

        bytes[i] = byte;
    }

    hr = S_OK;

end:
    if (f != NULL) {
        fclose(f);
    }

    return hr;
}

static HRESULT aime_io_generate_felica(
        const wchar_t *path,
        uint8_t *bytes,
        size_t nbytes)
{
    size_t i;
    FILE *f;

    assert(path != NULL);
    assert(bytes != NULL);
    assert(nbytes > 0);

    srand(time(NULL));

    for (i = 0 ; i < nbytes ; i++) {
        bytes[i] = rand();
    }

    /* FeliCa IDm values should have a 0 in their high nibble. I think. */
    bytes[0] &= 0x0F;

    f = _wfopen(path, L"w");

    if (f == NULL) {
        dprintf("AimeIO DLL: %S: fopen failed: %i\n", path, (int) errno);

        return E_FAIL;
    }

    for (i = 0 ; i < nbytes ; i++) {
        fprintf(f, "%02X", bytes[i]);
    }

    fprintf(f, "\n");
    fclose(f);

    dprintf("AimeIO DLL: Generated random FeliCa ID\n");

    return S_OK;
}

static HRESULT aime_io_generate_aime(
        const wchar_t *path,
        uint8_t *bytes,
        size_t nbytes)
{
    size_t i;
    FILE *f;

    assert(path != NULL);
    assert(bytes != NULL);
    assert(nbytes > 0);

    srand((unsigned int) time(NULL));

    do {
        for (i = 0; i < nbytes; i++) {
            bytes[i] = (uint8_t) ((rand() % 10) << 4 | (rand() % 10));
        }
    } while (bytes[0] >> 4 == 3);

    f = _wfopen(path, L"w");

    if (f == NULL) {
        dprintf("AimeIO DLL: %S: fopen failed: %i\n", path, (int) errno);
        return E_FAIL;
    }

    for (i = 0; i < nbytes; i++) {
        fprintf(f, "%02x", bytes[i]);
    }

    fprintf(f, "\n");
    fclose(f);

    dprintf("AimeIO DLL: Generated random AiMe ID\n");

    return S_OK;
}

HRESULT aime_io_init(void)
{
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);

    aime_io_config_read(&aime_io_cfg, get_config_path());
    aime_io_fgdet_enabled =
            aime_io_cfg.foreground_only
            && aime_io_cfg.foreground_keyboard_only;
    if (aime_io_fgdet_enabled) {
        fgdet_init(aime_io_cfg.foreground_window_title, false);
    }
    aime_io_card_overlay_init();
    if (aime_io_card_overlay.shared != NULL) {
        aime_io_card_overlay.shared->capabilities = CARD_OVERLAY_CAP_COMMANDS;
        aime_io_card_overlay.shared->actions =
                CARD_OVERLAY_ACTION_SCAN_AIME_FILE
                | CARD_OVERLAY_ACTION_SCAN_FELICA_FILE
                | CARD_OVERLAY_ACTION_SCAN_MIFARE_FILE
                | CARD_OVERLAY_ACTION_SCAN_AUTO
                | CARD_OVERLAY_ACTION_RANDOM_FELICA;
    }
    aime_io_card_overlay_publish_files();
    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls("Built-in card actions ready");
    aime_io_card_overlay_publish_active(
            CARD_OVERLAY_CARD_NONE,
            CARD_OVERLAY_SOURCE_NONE,
            NULL,
            NULL,
            false,
            0);
    aime_io_card_overlay_publish_message("Card overlay ready");

    if (aime_io_cfg.led_broadcast) {
        get_real_broadcast_addresses();
    }
    _beginthreadex(NULL, 0, udp_listener_thread, NULL, 0, NULL);

    return S_OK;
}

void aime_io_led_set_color(uint8_t unit_no, uint8_t r, uint8_t g, uint8_t b)
{
    initSharedMemory();
    if (FileMapping) {
        FileMapping->aimeLedRgbData[0] = r;
        FileMapping->aimeLedRgbData[1] = g;
        FileMapping->aimeLedRgbData[2] = b;
    }

    if (aime_io_cfg.led_broadcast && udp_sock != INVALID_SOCKET && broadcast_addr_count > 0) {
        uint8_t packet[5] = {'C', r, g, b, 255}; // 'C' + RGBA
        struct sockaddr_in bcast_in;
        bcast_in.sin_family = AF_INET;
        bcast_in.sin_port = htons(UDP_PORT);

        for (int i = 0; i < broadcast_addr_count; i++) {
            bcast_in.sin_addr.s_addr = broadcast_addrs[i];
            sendto(udp_sock, (char *)packet, sizeof(packet), 0, (struct sockaddr *)&bcast_in, sizeof(bcast_in));
        }
    }
}

void aime_io_vfd_set_text(
        const uint8_t *text,
        size_t text_len,
        const struct aime_io_vfd_state *state)
{
    aime_io_card_overlay_publish_vfd_text(text, text_len, state);
}

void aime_io_vfd_set_state(const struct aime_io_vfd_state *state)
{
    aime_io_card_overlay_publish_vfd_state(state);
}

HRESULT aime_io_nfc_poll(uint8_t unit_no)
{
    bool sense;
    HRESULT hr;
    DWORD now;

    if (unit_no != 0) {
        return S_OK;
    }

    initSharedMemory();

    now = GetTickCount();
    aime_io_card_overlay_publish_files();
    aime_io_handle_overlay_command(now);
    aime_io_handle_reader_control_command(now);

    if (now < card_cooldown_until) {
        if (FileMapping) {
            FileMapping->cardRead = 0;
            FileMapping->remoteCardRead = 0;
        }
        return S_OK;
    }

    if (now < card_present_until) {
        if (saved_card_type == 0) {
            memcpy(aime_io_aime_id, saved_aime_id, 10);
            aime_io_reset_present_flags();
            aime_io_aime_id_present = true;
        } else if (saved_card_type == 1) {
            memcpy(aime_io_felica_id, saved_felica_id, 8);
            aime_io_reset_present_flags();
            aime_io_felica_id_present = true;
            /* Also restore PMm so get_felica_pmm returns S_OK on every poll */
            memcpy(aime_io_felica_pmm, saved_felica_pmm, 8);
            aime_io_felica_pmm_present = true;
        } else if (saved_card_type == 2) {
            memcpy(aime_io_mifare_block, saved_mifare_block, 32);
            aime_io_reset_present_flags();
            aime_io_mifare_block_present = true;
        }
        return S_OK;
    } else if (card_present_until > 0 && now >= card_present_until) {
        card_cooldown_until = now + 2000;
        card_present_until = 0;
        aime_io_reset_present_flags();
        aime_io_card_overlay_init();
        if (aime_io_card_overlay.shared != NULL) {
            aime_io_card_overlay.shared->active_present = false;
            aime_io_card_overlay.shared->active_until = 0;
            InterlockedIncrement(&aime_io_card_overlay.shared->status_seq);
        }
        if (FileMapping) {
            FileMapping->cardRead = 0;
            FileMapping->remoteCardRead = 0;
        }
        return S_OK;
    }

    /* Reset presence flags */
    aime_io_reset_present_flags();

    if (FileMapping) {
        if (FileMapping->remoteCardRead) {
            if (FileMapping->remoteCardType == 0) {
                uint8_t aime_id[10];

                /* Aime: Reverse for legacy Brokenithm compatibility */
                for (int i = 0; i < 10; i++) {
                    aime_id[i] = FileMapping->remoteCardId[9 - i];
                }

                aime_io_set_aime_card(aime_id, CARD_OVERLAY_SOURCE_REMOTE, now, "remote");
            } else if (FileMapping->remoteCardType == 1) {
                /* FeliCa: store bytes as-is; sg-nfc.c byteswaps for wire format */
                aime_io_set_felica_card(
                        FileMapping->remoteCardId,
                        FileMapping->remoteCardPmm,
                        CARD_OVERLAY_SOURCE_REMOTE,
                        now,
                        "remote");
            } else if (FileMapping->remoteCardType == 2) {
                aime_io_set_mifare_card(
                        FileMapping->remoteCardId,
                        10,
                        CARD_OVERLAY_SOURCE_REMOTE,
                        now,
                        "remote");
            }
            FileMapping->remoteCardRead = 0;
            return S_OK;
        }
    }

    /* Don't do anything more if the scan key is not held */
    if (!aime_io_radio_on) {
        return S_OK;
    }

    sense = !aime_io_background_keyboard_block_active()
            && (GetAsyncKeyState(aime_io_cfg.vk_scan) & 0x8000);

    if (!sense && FileMapping && FileMapping->cardRead) {
        sense = true;
    }

    if (!sense) {
        return S_OK;
    }

    aime_io_card_overlay_publish_files();

    /* Try AiMe IC */
    hr = aime_io_read_id_file(
            aime_io_cfg.aime_path,
            aime_io_aime_id,
            sizeof(aime_io_aime_id));

    if (SUCCEEDED(hr) && hr != S_FALSE) {
        aime_io_set_aime_card(aime_io_aime_id, CARD_OVERLAY_SOURCE_FILE, now, "aime.txt");
        return S_OK;
    }

    /* Try Mifare IC */
    hr = aime_io_read_id_file(
            aime_io_cfg.mifare_path,
            aime_io_mifare_block,
            sizeof(aime_io_mifare_block));

    if (SUCCEEDED(hr) && hr != S_FALSE) {
        aime_io_set_mifare_card(
                aime_io_mifare_block,
                sizeof(aime_io_mifare_block),
                CARD_OVERLAY_SOURCE_FILE,
                now,
                "mifare.txt");
        return S_OK;
    }

    /* Try FeliCa IC */
    hr = aime_io_read_id_file(
            aime_io_cfg.felica_path,
            aime_io_felica_id,
            sizeof(aime_io_felica_id));

    if (SUCCEEDED(hr) && hr != S_FALSE) {
        aime_io_set_felica_card(
                aime_io_felica_id,
                NULL,
                CARD_OVERLAY_SOURCE_FILE,
                now,
                "felica.txt");
        return S_OK;
    }

    if (aime_io_cfg.aime_gen) {
        hr = aime_io_generate_aime(
                aime_io_cfg.aime_path,
                aime_io_aime_id,
                sizeof(aime_io_aime_id));

        if (SUCCEEDED(hr) && hr != S_FALSE) {
            aime_io_set_aime_card(
                    aime_io_aime_id,
                    CARD_OVERLAY_SOURCE_GENERATED,
                    now,
                    "aimeGen");
            return S_OK;
        }
    }

    /* Fall back to generated FeliCa only when AiMe auto-generation is unavailable. */
    if (aime_io_cfg.felica_gen) {
        hr = aime_io_scan_random_felica(now);

        if (FAILED(hr)) {
            return hr;
        }

        return S_OK;
    }

    return S_OK;
}

HRESULT aime_io_nfc_get_aime_id(uint8_t unit_no, uint8_t *id, size_t size)
{
    assert(id != NULL);
    assert(size == sizeof(aime_io_aime_id));

    if (unit_no != 0 || !aime_io_aime_id_present) {
        return S_FALSE;
    }

    memcpy(id, aime_io_aime_id, size);

    return S_OK;
}

HRESULT aime_io_nfc_get_mifare_block(uint8_t unit_no, uint8_t *block, size_t size)
{
    assert(block != NULL);
    assert(size == sizeof(aime_io_mifare_block));

    if (unit_no != 0 || !aime_io_mifare_block_present) {
        return S_FALSE;
    }

    memcpy(block, aime_io_mifare_block, size);

    return S_OK;
}

HRESULT aime_io_nfc_get_felica_id(uint8_t unit_no, uint64_t *IDm)
{
    uint64_t val;
    size_t i;

    assert(IDm != NULL);

    if (unit_no != 0 || !aime_io_felica_id_present) {
        return S_FALSE;
    }

    val = 0;

    for (i = 0 ; i < 8 ; i++) {
        val = (val << 8) | aime_io_felica_id[i];
    }

    *IDm = val;

    return S_OK;
}

HRESULT aime_io_nfc_get_felica_pmm(uint8_t unit_no, uint64_t *pmm)
{
    uint64_t val;
    size_t i;

    assert(pmm != NULL);

    if (unit_no != 0 || !aime_io_felica_pmm_present) {
        return S_FALSE;
    }

    val = 0;

    for (i = 0 ; i < 8 ; i++) {
        val = (val << 8) | aime_io_felica_pmm[i];
    }

    *pmm = val;

    return S_OK;
}

HRESULT aime_io_nfc_get_fw_version(
        uint8_t unit_no,
        uint8_t *version,
        size_t version_size)
{
    (void) unit_no;
    (void) version;
    (void) version_size;

    return S_FALSE;
}

HRESULT aime_io_nfc_get_hw_version(
        uint8_t unit_no,
        char *version,
        size_t version_size)
{
    (void) unit_no;
    (void) version;
    (void) version_size;

    return S_FALSE;
}

HRESULT aime_io_nfc_reset(uint8_t unit_no)
{
    if (unit_no != 0) {
        return S_OK;
    }

    aime_io_clear_card_state(GetTickCount());
    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls("Reader state cleared");

    return S_OK;
}

HRESULT aime_io_nfc_radio_on(uint8_t unit_no)
{
    if (unit_no != 0) {
        return S_OK;
    }

    aime_io_radio_on = true;
    aime_io_update_mode = false;
    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls("Reader radio enabled");
    aime_io_card_overlay_publish_message("Reader radio on");

    return S_OK;
}

HRESULT aime_io_nfc_radio_off(uint8_t unit_no)
{
    if (unit_no != 0) {
        return S_OK;
    }

    aime_io_radio_on = false;
    card_present_until = 0;
    aime_io_reset_present_flags();
    aime_io_card_overlay_publish_active(
            CARD_OVERLAY_CARD_NONE,
            CARD_OVERLAY_SOURCE_NONE,
            NULL,
            NULL,
            false,
            0);
    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls("Reader radio disabled");
    aime_io_card_overlay_publish_message("Reader radio off");

    return S_OK;
}

HRESULT aime_io_nfc_to_update_mode(uint8_t unit_no)
{
    if (unit_no != 0) {
        return S_OK;
    }

    aime_io_update_mode = true;
    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls("Reader update mode enabled");
    aime_io_card_overlay_publish_message("Reader update mode");

    return S_OK;
}

HRESULT aime_io_nfc_send_hex_data(
        uint8_t unit_no,
        const uint8_t *payload,
        size_t payload_size,
        uint8_t *status_out)
{
    char hex_text[CARD_OVERLAY_TEXT_LEN];

    if (unit_no != 0) {
        if (status_out != NULL) {
            *status_out = 0;
        }
        return S_OK;
    }

    aime_io_last_hex_status = (payload_size == 0) ? 1 : 0;

    if (status_out != NULL) {
        *status_out = aime_io_last_hex_status;
    }

    aime_io_card_overlay_init();

    if (aime_io_card_overlay.shared != NULL) {
        aime_io_card_overlay_format_hex(
                payload,
                payload_size,
                hex_text,
                sizeof(hex_text));
        strncpy(
                aime_io_card_overlay.shared->aime_last_hex,
                hex_text,
                sizeof(aime_io_card_overlay.shared->aime_last_hex) - 1);
        aime_io_card_overlay.shared->aime_last_hex[
                sizeof(aime_io_card_overlay.shared->aime_last_hex) - 1] = '\0';
    }

    aime_io_card_overlay_publish_reader_state();
    aime_io_card_overlay_publish_reader_controls("Reader hex command sent");
    aime_io_card_overlay_publish_message("Reader hex command");

    return S_OK;
}




uint16_t aime_io_get_api_version(void)
{
    return 0x0111;
}
