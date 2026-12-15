#include <windows.h>

#include <hidclass.h>
#include <process.h>
#include <setupapi.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include "board/guid.h"
#include "board/io4.h"
#include "board/sg-cmd.h"
#include "board/sg-frame.h"
#include "board/sg-led-cmd.h"
#include "board/sg-nfc-cmd.h"
#include "board/slider-cmd.h"
#include "aimeio/aimeio.h"
#include "hook/iobuf.h"
#include "chuniio/chuniio.h"
#include "util/dprintf.h"
#include "util/env.h"
#include "util/overlay_controls_ipc.h"
#include "util/touch-observer.h"

#pragma pack(push, 1)

struct io4pt_report_in {
    uint8_t report_id;
    uint16_t adcs[8];
    uint16_t spinners[4];
    uint16_t chutes[2];
    uint16_t buttons[2];
    uint8_t system_status;
    uint8_t usb_status;
    uint8_t unknown[29];
};

#pragma pack(pop)

static_assert(sizeof(struct io4pt_report_in) == 0x40, "IO4 IN report size");

#pragma pack(push, 1)

struct nativept_aime_ipc {
    uint8_t card_type; /* 0=Aime, 1=FeliCa, 2=Mifare, 255=None */
    uint8_t aime_id[10];
    uint8_t felica_id[8];
    uint64_t felica_pmm;
    uint8_t mifare_block[32];
    uint32_t present_until_tick;

    uint8_t opbtn;
    uint8_t beams;
    uint16_t coins;

    uint8_t slider[32];

    uint8_t led_update_counter;
    uint8_t slider_leds[96];
    uint8_t led_board_0[198];
    uint8_t led_board_1[198];

    uint8_t led_r;
    uint8_t led_g;
    uint8_t led_b;

    uint8_t raw_led_r;
    uint8_t raw_led_g;
    uint8_t raw_led_b;
};

#pragma pack(pop)

struct io4pt_overlay_state {
    HANDLE mapping;
    struct overlay_controls_ipc_shared *shared;
    bool initialized;
};

static const char *io4pt_win32_error_hint(DWORD error)
{
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return "not found";

    case ERROR_ACCESS_DENIED:
        return "busy";

    default:
        return "error";
    }
}

static const struct {
    uint16_t p1;
    uint16_t p2;
} io4pt_ir_masks[6] = {
    { 1 << 13, 0 },
    { 0, 1 << 13 },
    { 1 << 12, 0 },
    { 0, 1 << 12 },
    { 1 << 11, 0 },
    { 0, 1 << 11 },
};

#define IO4PT_SLIDER_RETRY_MS 1000
#define IO4PT_SLIDER_NO_DATA_REOPEN_MS 2000
#define IO4PT_SLIDER_INIT_RETRY_MS 750
#define NATIVEPT_AIME_FRAME_TIMEOUT_MS 1000

static CRITICAL_SECTION io4pt_lock;
static bool io4pt_lock_initted;
static CRITICAL_SECTION io4pt_slider_write_lock;
static bool io4pt_slider_write_lock_initted;
static bool io4pt_enabled;
static bool io4pt_connected;
static bool io4pt_valid;
static struct io4pt_report_in io4pt_state;
static HANDLE io4pt_thread;
static struct io4pt_overlay_state io4pt_overlay;
static wchar_t io4pt_slider_port[32];
static bool io4pt_slider_enabled;
static bool io4pt_slider_connected;
static bool io4pt_slider_valid;
static bool io4pt_slider_stop;
static DWORD io4pt_slider_last_open_error;
static HANDLE io4pt_slider_thread;
static HANDLE io4pt_slider_fd = INVALID_HANDLE_VALUE;
static uint8_t io4pt_slider_pressure[32];
static chuni_io_slider_callback_t io4pt_slider_callback;
static CRITICAL_SECTION nativept_aime_lock;
static bool nativept_aime_lock_initted;
static wchar_t nativept_aime_port[32];
static HANDLE nativept_aime_fd = INVALID_HANDLE_VALUE;
static uint8_t nativept_aime_seq;
static uint8_t nativept_aime_card_type = 255;
static bool nativept_aime_id_valid;
static bool nativept_mifare_block_valid;
static uint8_t nativept_aime_id[10];
static uint8_t nativept_felica_id[8];
static uint64_t nativept_felica_pmm;
static uint8_t nativept_mifare_block[32];
static DWORD nativept_aime_present_until;
static HANDLE nativept_aime_mapping;
static struct nativept_aime_ipc *nativept_aime_ipc;

static void io4pt_overlay_publish(void);
static unsigned int __stdcall io4pt_thread_proc(void *ctx);
static bool io4pt_find_device_path(wchar_t *out, size_t out_cch);
static bool io4pt_path_matches(const wchar_t *path);
static unsigned int __stdcall io4pt_slider_thread_proc(void *ctx);
static bool io4pt_slider_make_port_path(
        wchar_t *out,
        size_t out_cch,
        const wchar_t *port);
static bool io4pt_slider_open(HANDLE *out, const wchar_t *port);
static bool io4pt_slider_send_cmd(HANDLE fd, uint8_t cmd);
static bool io4pt_slider_send_leds(HANDLE fd, const uint8_t *rgb);
static void io4pt_slider_read_loop(HANDLE fd);
static bool nativept_aime_open(void);
static void nativept_aime_config_load(void);
static bool nativept_aime_real_enabled(void);
static bool nativept_aime_real_open(void);
static void nativept_aime_real_close(void);
static bool nativept_aime_transact(
        uint8_t cmd,
        const void *payload,
        size_t payload_len,
        uint8_t *res,
        size_t res_len,
        size_t *res_pos);
static bool nativept_aime_transact_addr(
        uint8_t addr,
        uint8_t cmd,
        const void *payload,
        size_t payload_len,
        uint8_t *res,
        size_t res_len,
        size_t *res_pos);
static bool nativept_aime_send_addr(
        uint8_t addr,
        uint8_t cmd,
        const void *payload,
        size_t payload_len);
static bool nativept_aime_read_frame(uint8_t *res, size_t res_len, size_t *res_pos);
static HRESULT nativept_aime_poll_real_locked(void);
static bool nativept_aime_read_mifare_block(
        const uint8_t uid[4],
        uint8_t block_no,
        uint8_t block[16]);
static bool nativept_aime_auth_mifare_block(
        const uint8_t uid[4],
        uint8_t block_no);
static bool nativept_aime_mifare_cmd_ok(
        uint8_t cmd,
        const void *payload,
        size_t payload_len);
static void nativept_aime_publish_slider_leds(const uint8_t *rgb);
static void nativept_aime_publish_led_board(uint8_t nth, const uint8_t *rgb);
static uint64_t nativept_read_be64(const uint8_t *bytes);

uint16_t chuni_io_get_api_version(void)
{
    return 0x0100;
}

HRESULT chuni_io_jvs_init(void)
{
    uintptr_t thread;

    io4pt_enabled = GetPrivateProfileIntW(
            L"nativepassthrough",
            L"enable",
            0,
            get_config_path()) != 0;

    if (!io4pt_lock_initted) {
        InitializeCriticalSection(&io4pt_lock);
        io4pt_lock_initted = true;
    }

    if (!io4pt_slider_write_lock_initted) {
        InitializeCriticalSection(&io4pt_slider_write_lock);
        io4pt_slider_write_lock_initted = true;
    }

    if (!io4pt_enabled) {
        io4pt_overlay_publish();
        return S_OK;
    }

    GetPrivateProfileStringW(
            L"nativepassthrough",
            L"sliderPort",
            L"",
            io4pt_slider_port,
            _countof(io4pt_slider_port),
            get_config_path());
    io4pt_slider_port[_countof(io4pt_slider_port) - 1] = L'\0';

    io4pt_slider_enabled = io4pt_slider_port[0] != L'\0';
    io4pt_overlay_publish();

    thread = _beginthreadex(NULL, 0, io4pt_thread_proc, NULL, 0, NULL);
    if (thread == 0) {
        io4pt_connected = false;
        io4pt_overlay_publish();
        return S_OK;
    }

    io4pt_thread = (HANDLE) thread;
    CloseHandle(io4pt_thread);
    return S_OK;
}

void chuni_io_jvs_poll(uint8_t *opbtn, uint8_t *beams)
{
    struct io4pt_report_in state;

    if (opbtn == NULL || beams == NULL ||
            !io4pt_enabled ||
            !io4pt_lock_initted ||
            !io4pt_connected ||
            !io4pt_valid) {
        return;
    }

    EnterCriticalSection(&io4pt_lock);
    state = io4pt_state;
    LeaveCriticalSection(&io4pt_lock);

    if ((state.buttons[0] & IO4_BUTTON_TEST) != 0) {
        *opbtn |= 0x01;
    }

    if ((state.buttons[0] & IO4_BUTTON_SERVICE) != 0) {
        *opbtn |= 0x02;
    }

    for (size_t i = 0; i < _countof(io4pt_ir_masks); i++) {
        if ((io4pt_ir_masks[i].p1 != 0 &&
                    (state.buttons[0] & io4pt_ir_masks[i].p1) == 0) ||
                (io4pt_ir_masks[i].p2 != 0 &&
                    (state.buttons[1] & io4pt_ir_masks[i].p2) == 0)) {
            *beams |= (uint8_t) (1 << (i ^ 1));
        }
    }
}

void chuni_io_jvs_read_coin_counter(uint16_t *out)
{
    struct io4pt_report_in state;

    if (out == NULL ||
            !io4pt_enabled ||
            !io4pt_lock_initted ||
            !io4pt_connected ||
            !io4pt_valid) {
        return;
    }

    EnterCriticalSection(&io4pt_lock);
    state = io4pt_state;
    LeaveCriticalSection(&io4pt_lock);

    *out = (uint16_t) ((state.chutes[0] << 8) | (state.chutes[0] >> 8));
}

HRESULT chuni_io_slider_init(void)
{
    return S_OK;
}

/* Optional marker for the mux observer, including when this DLL is renamed. */
BOOL chuni_io_touch_observer_native(void)
{
    return TRUE;
}

void chuni_io_slider_start(chuni_io_slider_callback_t callback)
{
    uintptr_t thread;
    HANDLE handle;

    io4pt_slider_callback = callback;

    if (io4pt_enabled && io4pt_slider_enabled) {
        touch_observer_start("native", get_config_path());
        touch_observer_name(0, "nativepassthrough.dll");
    }

    if (!io4pt_enabled || !io4pt_slider_enabled || io4pt_slider_thread != NULL) {
        return;
    }

    io4pt_slider_stop = false;
    thread = _beginthreadex(NULL, 0, io4pt_slider_thread_proc, NULL, 0, NULL);
    if (thread == 0) {
        io4pt_slider_connected = false;
        io4pt_overlay_publish();
        return;
    }

    handle = (HANDLE) thread;
    io4pt_slider_thread = handle;
}

void chuni_io_slider_stop(void)
{
    /*
     * The game may stop/start slider notifications during focus/device changes.
     * Keep the real COM bridge alive so a quick restart does not spawn a second
     * thread that races the first one for the same serial port.
     */
    io4pt_slider_callback = NULL;
    touch_observer_stop();
}

void chuni_io_slider_set_leds(const uint8_t *rgb)
{
    HANDLE fd;

    if (rgb == NULL) {
        return;
    }

    nativept_aime_publish_slider_leds(rgb);

    if (io4pt_enabled && io4pt_slider_enabled && io4pt_lock_initted) {
        EnterCriticalSection(&io4pt_lock);
        fd = io4pt_slider_fd;
        LeaveCriticalSection(&io4pt_lock);

        if (fd != INVALID_HANDLE_VALUE) {
            io4pt_slider_send_leds(fd, rgb);
        }
    }
}

HRESULT chuni_io_led_init(uint8_t nth)
{
    (void) nth;
    return S_OK;
}

void chuni_io_led_set_colors(uint8_t nth, const uint8_t *rgb)
{
    nativept_aime_publish_led_board(nth, rgb);
}

uint16_t aime_io_get_api_version(void)
{
    return 0x0100;
}

HRESULT aime_io_init(void)
{
    nativept_aime_config_load();
    nativept_aime_open();
    return S_OK;
}

HRESULT aime_io_nfc_poll(uint8_t unit_no)
{
    if (unit_no != 0) {
        return S_FALSE;
    }

    nativept_aime_config_load();

    if (nativept_aime_real_enabled()) {
        HRESULT hr;

        EnterCriticalSection(&nativept_aime_lock);
        hr = nativept_aime_poll_real_locked();
        LeaveCriticalSection(&nativept_aime_lock);

        if (FAILED(hr)) {
            return hr;
        }
    }

    return S_OK;
}

HRESULT aime_io_nfc_get_aime_id(
        uint8_t unit_no,
        uint8_t *luid,
        size_t luid_size)
{
    if (unit_no == 0 && luid != NULL && luid_size >= sizeof(nativept_aime_id) &&
            (nativept_aime_card_type == 0 || nativept_aime_id_valid) &&
            GetTickCount() <= nativept_aime_present_until) {
        memcpy(luid, nativept_aime_id, sizeof(nativept_aime_id));
        return S_OK;
    }

    if (unit_no != 0 || luid == NULL || luid_size < sizeof(nativept_aime_ipc->aime_id) ||
            !nativept_aime_open() ||
            nativept_aime_ipc->card_type != 0 ||
            GetTickCount() > nativept_aime_ipc->present_until_tick) {
        return S_FALSE;
    }

    memcpy(luid, nativept_aime_ipc->aime_id, sizeof(nativept_aime_ipc->aime_id));
    return S_OK;
}

HRESULT aime_io_nfc_get_mifare_block(
        uint8_t unit_no,
        uint8_t *block,
        size_t block_size)
{
    if (unit_no == 0 && block != NULL &&
            block_size >= sizeof(nativept_mifare_block) &&
            (nativept_aime_card_type == 2 || nativept_mifare_block_valid) &&
            GetTickCount() <= nativept_aime_present_until) {
        memcpy(block, nativept_mifare_block, sizeof(nativept_mifare_block));
        return S_OK;
    }

    if (unit_no != 0 || block == NULL ||
            block_size < sizeof(nativept_aime_ipc->mifare_block) ||
            !nativept_aime_open() ||
            nativept_aime_ipc->card_type != 2 ||
            GetTickCount() > nativept_aime_ipc->present_until_tick) {
        return S_FALSE;
    }

    memcpy(block, nativept_aime_ipc->mifare_block, sizeof(nativept_aime_ipc->mifare_block));
    return S_OK;
}

HRESULT aime_io_nfc_get_felica_id(uint8_t unit_no, uint64_t *IDm)
{
    uint64_t val;

    if (unit_no == 0 && IDm != NULL &&
            nativept_aime_card_type == 1 &&
            GetTickCount() <= nativept_aime_present_until) {
        *IDm = nativept_read_be64(nativept_felica_id);
        return S_OK;
    }

    if (unit_no != 0 || IDm == NULL ||
            !nativept_aime_open() ||
            nativept_aime_ipc->card_type != 1 ||
            GetTickCount() > nativept_aime_ipc->present_until_tick) {
        return S_FALSE;
    }

    val = 0;
    for (size_t i = 0; i < sizeof(nativept_aime_ipc->felica_id); i++) {
        val = (val << 8) | nativept_aime_ipc->felica_id[i];
    }

    *IDm = val;
    return S_OK;
}

HRESULT aime_io_nfc_get_felica_pmm(uint8_t unit_no, uint64_t *PMm)
{
    if (unit_no == 0 && PMm != NULL &&
            nativept_aime_card_type == 1 &&
            GetTickCount() <= nativept_aime_present_until) {
        *PMm = nativept_felica_pmm;
        return S_OK;
    }

    if (unit_no != 0 || PMm == NULL ||
            !nativept_aime_open() ||
            nativept_aime_ipc->card_type != 1 ||
            GetTickCount() > nativept_aime_ipc->present_until_tick) {
        return S_FALSE;
    }

    *PMm = nativept_aime_ipc->felica_pmm;
    return S_OK;
}

HRESULT aime_io_nfc_reset(uint8_t unit_no)
{
    if (unit_no == 0 && nativept_aime_real_enabled()) {
        EnterCriticalSection(&nativept_aime_lock);
        nativept_aime_transact(SG_NFC_CMD_RESET, NULL, 0, NULL, 0, NULL);
        LeaveCriticalSection(&nativept_aime_lock);
    }

    return S_OK;
}

HRESULT aime_io_nfc_radio_on(uint8_t unit_no)
{
    (void) unit_no;
    return S_OK;
}

HRESULT aime_io_nfc_radio_off(uint8_t unit_no)
{
    (void) unit_no;
    return S_OK;
}

HRESULT aime_io_nfc_to_update_mode(uint8_t unit_no)
{
    (void) unit_no;
    return S_OK;
}

HRESULT aime_io_nfc_send_hex_data(
        uint8_t unit_no,
        const uint8_t *payload,
        size_t payload_size,
        uint8_t *status_out)
{
    (void) unit_no;
    (void) payload;
    (void) payload_size;

    if (status_out != NULL) {
        *status_out = 0;
    }

    return S_FALSE;
}

void aime_io_led_set_color(uint8_t unit_no, uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t rgb[3];

    if (unit_no == 0 && nativept_aime_real_enabled()) {
        rgb[0] = r;
        rgb[1] = g;
        rgb[2] = b;
        EnterCriticalSection(&nativept_aime_lock);
        nativept_aime_send_addr(0x08, SG_RGB_CMD_SET_COLOR, rgb, sizeof(rgb));
        LeaveCriticalSection(&nativept_aime_lock);
    }

    if (unit_no != 0 || !nativept_aime_open()) {
        return;
    }

    nativept_aime_ipc->led_r = r;
    nativept_aime_ipc->led_g = g;
    nativept_aime_ipc->led_b = b;
    nativept_aime_ipc->led_update_counter++;
}

HRESULT aime_io_nfc_get_fw_version(
        uint8_t unit_no,
        uint8_t *version,
        size_t version_size)
{
    uint8_t res[260];
    size_t res_pos;
    struct sg_nfc_res_get_fw_version *fw;
    HRESULT hr;

    if (unit_no != 0 || version == NULL || version_size == 0 ||
            !nativept_aime_real_enabled()) {
        return S_FALSE;
    }

    EnterCriticalSection(&nativept_aime_lock);
    if (!nativept_aime_transact(
            SG_NFC_CMD_GET_FW_VERSION,
            NULL,
            0,
            res,
            sizeof(res),
            &res_pos)) {
        hr = S_FALSE;
    } else if (res_pos < sizeof(*fw)) {
        hr = S_FALSE;
    } else {
        fw = (struct sg_nfc_res_get_fw_version *) res;
        if (fw->res.hdr.cmd == SG_NFC_CMD_GET_FW_VERSION &&
                fw->res.status == 0 &&
                fw->res.payload_len >= 1) {
            version[0] = fw->version[0];
            hr = S_OK;
        } else {
            hr = S_FALSE;
        }
    }
    LeaveCriticalSection(&nativept_aime_lock);

    return hr;
}

HRESULT aime_io_nfc_get_hw_version(
        uint8_t unit_no,
        char *version,
        size_t version_size)
{
    uint8_t res[260];
    size_t res_pos;
    struct sg_nfc_res_get_hw_version *hw;
    HRESULT hr;
    size_t copy_len;

    if (unit_no != 0 || version == NULL || version_size == 0 ||
            !nativept_aime_real_enabled()) {
        return S_FALSE;
    }

    EnterCriticalSection(&nativept_aime_lock);
    if (!nativept_aime_transact(
            SG_NFC_CMD_GET_HW_VERSION,
            NULL,
            0,
            res,
            sizeof(res),
            &res_pos)) {
        hr = S_FALSE;
    } else if (res_pos < sizeof(*hw)) {
        hr = S_FALSE;
    } else {
        hw = (struct sg_nfc_res_get_hw_version *) res;
        if (hw->res.hdr.cmd == SG_NFC_CMD_GET_HW_VERSION &&
                hw->res.status == 0 &&
                hw->res.payload_len >= 1) {
            memset(version, 0, version_size);
            copy_len = hw->res.payload_len;
            if (copy_len > sizeof(hw->version)) {
                copy_len = sizeof(hw->version);
            }
            if (copy_len > version_size) {
                copy_len = version_size;
            }
            memcpy(version, hw->version, copy_len);
            hr = S_OK;
        } else {
            hr = S_FALSE;
        }
    }
    LeaveCriticalSection(&nativept_aime_lock);

    return hr;
}

static bool nativept_aime_open(void)
{
    if (nativept_aime_ipc != NULL) {
        return true;
    }

    if (nativept_aime_mapping == NULL) {
        nativept_aime_mapping = OpenFileMappingA(
                FILE_MAP_ALL_ACCESS,
                FALSE,
                "Local\\ChuniControllerAimeIPC");
    }

    if (nativept_aime_mapping == NULL) {
        return false;
    }

    nativept_aime_ipc = (struct nativept_aime_ipc *) MapViewOfFile(
            nativept_aime_mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*nativept_aime_ipc));

    if (nativept_aime_ipc == NULL) {
        CloseHandle(nativept_aime_mapping);
        nativept_aime_mapping = NULL;
        return false;
    }

    return true;
}

static void nativept_aime_config_load(void)
{
    if (!nativept_aime_lock_initted) {
        InitializeCriticalSection(&nativept_aime_lock);
        nativept_aime_lock_initted = true;
    }

    if (nativept_aime_port[0] != L'\0') {
        return;
    }

    GetPrivateProfileStringW(
            L"nativepassthrough",
            L"aimePort",
            L"",
            nativept_aime_port,
            _countof(nativept_aime_port),
            get_config_path());
    nativept_aime_port[_countof(nativept_aime_port) - 1] = L'\0';
}

static bool nativept_aime_real_enabled(void)
{
    return nativept_aime_port[0] != L'\0';
}

static bool nativept_aime_real_open(void)
{
    wchar_t path[64];
    DCB dcb;
    COMMTIMEOUTS timeouts;

    if (nativept_aime_fd != INVALID_HANDLE_VALUE) {
        return true;
    }

    if (!io4pt_slider_make_port_path(path, _countof(path), nativept_aime_port)) {
        return false;
    }

    nativept_aime_fd = CreateFileW(
            path,
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            0,
            NULL);

    if (nativept_aime_fd == INVALID_HANDLE_VALUE) {
        return false;
    }

    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if (GetCommState(nativept_aime_fd, &dcb)) {
        dcb.BaudRate = CBR_115200;
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        SetCommState(nativept_aime_fd, &dcb);
    }

    memset(&timeouts, 0, sizeof(timeouts));
    timeouts.ReadIntervalTimeout = 1;
    timeouts.ReadTotalTimeoutConstant = 30;
    timeouts.WriteTotalTimeoutConstant = 100;
    SetCommTimeouts(nativept_aime_fd, &timeouts);
    PurgeComm(nativept_aime_fd, PURGE_RXCLEAR | PURGE_TXCLEAR);

    return true;
}

static void nativept_aime_real_close(void)
{
    if (nativept_aime_fd != INVALID_HANDLE_VALUE) {
        CloseHandle(nativept_aime_fd);
        nativept_aime_fd = INVALID_HANDLE_VALUE;
    }
}

static bool nativept_aime_transact(
        uint8_t cmd,
        const void *payload,
        size_t payload_len,
        uint8_t *res,
        size_t res_len,
        size_t *res_pos)
{
    return nativept_aime_transact_addr(
            0x00,
            cmd,
            payload,
            payload_len,
            res,
            res_len,
            res_pos);
}

static bool nativept_aime_transact_addr(
        uint8_t addr,
        uint8_t cmd,
        const void *payload,
        size_t payload_len,
        uint8_t *res,
        size_t res_len,
        size_t *res_pos)
{
    uint8_t req_raw[260];
    uint8_t tx[520];
    struct sg_req_header *req;
    struct iobuf tx_buf;
    DWORD written;
    uint8_t seq_no;
    size_t attempt;

    if (payload_len > sizeof(req_raw) - sizeof(*req)) {
        return false;
    }

    if (!nativept_aime_real_open()) {
        return false;
    }

    memset(req_raw, 0, sizeof(req_raw));
    req = (struct sg_req_header *) req_raw;
    req->hdr.frame_len = (uint8_t) (sizeof(*req) + payload_len);
    req->hdr.addr = addr;
    seq_no = nativept_aime_seq++;
    req->hdr.seq_no = seq_no;
    req->hdr.cmd = cmd;
    req->payload_len = (uint8_t) payload_len;

    if (payload != NULL && payload_len != 0) {
        memcpy(req_raw + sizeof(*req), payload, payload_len);
    }

    tx_buf.bytes = tx;
    tx_buf.nbytes = sizeof(tx);
    tx_buf.pos = 0;

    if (FAILED(sg_frame_encode(&tx_buf, req_raw, req->hdr.frame_len))) {
        return false;
    }

    PurgeComm(nativept_aime_fd, PURGE_RXCLEAR);

    if (!WriteFile(nativept_aime_fd, tx, (DWORD) tx_buf.pos, &written, NULL) ||
            written != tx_buf.pos) {
        nativept_aime_real_close();
        return false;
    }

    if (res == NULL || res_len == 0 || res_pos == NULL) {
        return true;
    }

    for (attempt = 0; attempt < 8; attempt++) {
        struct sg_header *hdr;

        if (!nativept_aime_read_frame(res, res_len, res_pos)) {
            continue;
        }

        if (*res_pos < sizeof(*hdr)) {
            dprintf(
                    "Native Aime: ignoring short response for cmd=%02x seq=%02x len=%u\n",
                    cmd,
                    seq_no,
                    (unsigned int) *res_pos);
            continue;
        }

        hdr = (struct sg_header *) res;
        if (hdr->addr == addr && hdr->seq_no == seq_no && hdr->cmd == cmd) {
            return true;
        }

        dprintf(
                "Native Aime: ignoring stale response want addr=%02x seq=%02x cmd=%02x got addr=%02x seq=%02x cmd=%02x len=%u\n",
                addr,
                seq_no,
                cmd,
                hdr->addr,
                hdr->seq_no,
                hdr->cmd,
                (unsigned int) *res_pos);
    }

    return false;
}

static bool nativept_aime_send_addr(
        uint8_t addr,
        uint8_t cmd,
        const void *payload,
        size_t payload_len)
{
    return nativept_aime_transact_addr(
            addr,
            cmd,
            payload,
            payload_len,
            NULL,
            0,
            NULL);
}

static bool nativept_aime_read_frame(uint8_t *res, size_t res_len, size_t *res_pos)
{
    uint8_t wire[520];
    uint8_t plain[260];
    size_t wire_pos;
    size_t plain_pos;
    DWORD deadline;
    bool escaped;

    if (res == NULL || res_len == 0 || res_pos == NULL) {
        return false;
    }

    wire_pos = 0;
    plain_pos = 0;
    deadline = GetTickCount() + NATIVEPT_AIME_FRAME_TIMEOUT_MS;
    escaped = false;

    while ((LONG) (deadline - GetTickCount()) > 0 && wire_pos < sizeof(wire)) {
        uint8_t byte;
        DWORD nread;

        nread = 0;
        if (!ReadFile(nativept_aime_fd, &byte, 1, &nread, NULL)) {
            nativept_aime_real_close();
            return false;
        }

        if (nread == 0) {
            continue;
        }

        if (wire_pos == 0 && byte != 0xE0) {
            continue;
        }

        wire[wire_pos++] = byte;

        if (wire_pos == 1) {
            continue;
        }

        if (escaped) {
            byte++;
            escaped = false;
        } else if (byte == 0xD0) {
            escaped = true;
            continue;
        } else if (byte == 0xE0) {
            wire[0] = byte;
            wire_pos = 1;
            plain_pos = 0;
            escaped = false;
            continue;
        }

        if (plain_pos >= sizeof(plain)) {
            return false;
        }

        plain[plain_pos++] = byte;

        if (plain_pos >= 1 && plain_pos == (size_t) plain[0] + 1) {
            struct iobuf decoded;

            decoded.bytes = res;
            decoded.nbytes = res_len;
            decoded.pos = 0;

            if (sg_frame_decode(&decoded, wire, wire_pos) == S_OK) {
                *res_pos = decoded.pos;
                return true;
            }

            return false;
        }
    }

    return false;
}

static HRESULT nativept_aime_poll_real_locked(void)
{
    uint8_t res[260];
    size_t res_pos;
    struct sg_res_header *hdr;
    uint8_t *payload;
    uint8_t count;

    nativept_aime_card_type = 255;
    nativept_aime_id_valid = false;
    nativept_mifare_block_valid = false;
    nativept_aime_present_until = 0;

    if (!nativept_aime_transact(SG_NFC_CMD_POLL, NULL, 0, res, sizeof(res), &res_pos)) {
        return S_FALSE;
    }

    if (res_pos < sizeof(*hdr)) {
        dprintf("Native Aime: poll response too short: %u\n", (unsigned int) res_pos);
        return S_FALSE;
    }

    hdr = (struct sg_res_header *) res;
    if (hdr->hdr.cmd != SG_NFC_CMD_POLL) {
        dprintf(
                "Native Aime: bad poll response cmd=%02x status=%02x payload=%u\n",
                hdr->hdr.cmd,
                hdr->status,
                hdr->payload_len);
        return S_FALSE;
    }

    if (hdr->status == 0x02 && hdr->payload_len == 0) {
        return S_OK;
    }

    if (hdr->status != 0) {
        dprintf(
                "Native Aime: bad poll response cmd=%02x status=%02x payload=%u\n",
                hdr->hdr.cmd,
                hdr->status,
                hdr->payload_len);
        return S_FALSE;
    }

    if (hdr->payload_len == 0) {
        return S_OK;
    }

    if (res_pos < sizeof(*hdr) + hdr->payload_len) {
        dprintf(
                "Native Aime: poll payload truncated payload=%u len=%u\n",
                hdr->payload_len,
                (unsigned int) res_pos);
        return S_FALSE;
    }

    count = res[sizeof(*hdr)];
    payload = &res[sizeof(*hdr) + 1];

    if (count == 0 || hdr->payload_len < 3) {
        return S_OK;
    }

    if (payload[0] == 0x20 && payload[1] >= 16 && hdr->payload_len >= 1 + 18) {
        memcpy(nativept_felica_id, &payload[2], sizeof(nativept_felica_id));
        nativept_felica_pmm = nativept_read_be64(&payload[10]);
        nativept_aime_card_type = 1;
        nativept_aime_present_until = GetTickCount() + 1000;
        return S_OK;
    }

    if (payload[0] == 0x10 && payload[1] >= 4 && hdr->payload_len >= 1 + 6) {
        uint8_t block1[16];
        uint8_t block2[16];

        memset(block1, 0, sizeof(block1));
        memset(block2, 0, sizeof(block2));

        if (nativept_aime_auth_mifare_block(&payload[2], 0) &&
                nativept_aime_read_mifare_block(&payload[2], 1, block1) &&
                nativept_aime_read_mifare_block(&payload[2], 2, block2)) {
            memcpy(nativept_mifare_block, block1, sizeof(block1));
            memcpy(nativept_mifare_block + sizeof(block1), block2, sizeof(block2));
            nativept_aime_card_type = 2;
            nativept_mifare_block_valid = true;

            /* Legacy Aime is an optional view over the raw MIFARE blocks. */
            memcpy(nativept_aime_id, block2 + 6, sizeof(nativept_aime_id));
            nativept_aime_id_valid = true;
            nativept_aime_present_until = GetTickCount() + 1000;
        } else {
            dprintf("Native Aime: MIFARE sector 0 read failed\n");
        }
    }

    return S_OK;
}

static bool nativept_aime_read_mifare_block(
        const uint8_t uid[4],
        uint8_t block_no,
        uint8_t block[16])
{
    uint8_t payload[5];
    uint8_t res[260];
    size_t res_pos;
    struct sg_nfc_res_mifare_read_block *read_res;

    memcpy(payload, uid, 4);
    payload[4] = block_no;

    if (!nativept_aime_transact(
            SG_NFC_CMD_MIFARE_READ_BLOCK,
            payload,
            sizeof(payload),
            res,
            sizeof(res),
            &res_pos)) {
        dprintf("Native Aime: MIFARE read block %u transact failed\n", block_no);
        return false;
    }

    if (res_pos < sizeof(*read_res)) {
        dprintf(
                "Native Aime: MIFARE read block %u response too short: %u\n",
                block_no,
                (unsigned int) res_pos);
        return false;
    }

    read_res = (struct sg_nfc_res_mifare_read_block *) res;
    if (read_res->res.hdr.cmd != SG_NFC_CMD_MIFARE_READ_BLOCK ||
            read_res->res.status != 0 ||
            read_res->res.payload_len != sizeof(read_res->block)) {
        dprintf(
                "Native Aime: MIFARE read block %u bad response cmd=%02x status=%02x payload=%u\n",
                block_no,
                read_res->res.hdr.cmd,
                read_res->res.status,
                read_res->res.payload_len);
        return false;
    }

    memcpy(block, read_res->block, sizeof(read_res->block));
    return true;
}

static bool nativept_aime_auth_mifare_block(
        const uint8_t uid[4],
        uint8_t block_no)
{
    static const uint8_t keys[][6] = {
        { 0x57, 0x43, 0x43, 0x46, 0x76, 0x32 }, /* WCCFv2, Key B */
        { 0x60, 0x90, 0xd0, 0x06, 0x32, 0xf5 }, /* Banapass, Key A */
        { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff },
    };
    uint8_t select_payload[4];
    uint8_t auth_payload[5];

    memcpy(select_payload, uid, sizeof(select_payload));
    memcpy(auth_payload, uid, 4);
    auth_payload[4] = block_no;

    if (nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_SET_KEY_B,
                keys[0],
                sizeof(keys[0])) &&
            nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_SELECT_TAG,
                select_payload,
                sizeof(select_payload)) &&
            nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_AUTHENTICATE_B,
                auth_payload,
                sizeof(auth_payload))) {
        return true;
    }

    if (nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_SET_KEY_A,
                keys[1],
                sizeof(keys[1])) &&
            nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_SELECT_TAG,
                select_payload,
                sizeof(select_payload)) &&
            nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_AUTHENTICATE_A,
                auth_payload,
                sizeof(auth_payload))) {
        return true;
    }

    if (nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_SET_KEY_A,
                keys[2],
                sizeof(keys[2])) &&
            nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_SELECT_TAG,
                select_payload,
                sizeof(select_payload)) &&
            nativept_aime_mifare_cmd_ok(
                SG_NFC_CMD_MIFARE_AUTHENTICATE_A,
                auth_payload,
                sizeof(auth_payload))) {
        return true;
    }

    dprintf("Native Aime: MIFARE auth failed for sector block %u\n", block_no);
    return false;
}

static bool nativept_aime_mifare_cmd_ok(
        uint8_t cmd,
        const void *payload,
        size_t payload_len)
{
    uint8_t res[260];
    size_t res_pos;
    struct sg_res_header *hdr;

    if (!nativept_aime_transact(
            cmd,
            payload,
            payload_len,
            res,
            sizeof(res),
            &res_pos)) {
        dprintf("Native Aime: MIFARE cmd %02x transact failed\n", cmd);
        return false;
    }

    if (res_pos < sizeof(*hdr)) {
        dprintf(
                "Native Aime: MIFARE cmd %02x response too short: %u\n",
                cmd,
                (unsigned int) res_pos);
        return false;
    }

    hdr = (struct sg_res_header *) res;

    if (hdr->hdr.cmd != cmd || hdr->status != 0) {
        dprintf(
                "Native Aime: MIFARE cmd %02x bad response cmd=%02x status=%02x\n",
                cmd,
                hdr->hdr.cmd,
                hdr->status);
        return false;
    }

    return true;
}

static void nativept_aime_publish_slider_leds(const uint8_t *rgb)
{
    if (rgb == NULL || !nativept_aime_open()) {
        return;
    }

    memcpy(
            nativept_aime_ipc->slider_leds,
            rgb,
            sizeof(nativept_aime_ipc->slider_leds));
    nativept_aime_ipc->led_update_counter++;
}

static void nativept_aime_publish_led_board(uint8_t nth, const uint8_t *rgb)
{
    uint8_t *dest;

    if (rgb == NULL || nth >= 2 || !nativept_aime_open()) {
        return;
    }

    dest = nth == 0 ?
            nativept_aime_ipc->led_board_0 :
            nativept_aime_ipc->led_board_1;
    memcpy(dest, rgb, sizeof(nativept_aime_ipc->led_board_0));
    nativept_aime_ipc->led_update_counter++;
}

static uint64_t nativept_read_be64(const uint8_t *bytes)
{
    uint64_t val;

    val = 0;
    for (size_t i = 0; i < 8; i++) {
        val = (val << 8) | bytes[i];
    }

    return val;
}

static void io4pt_overlay_get_key_path(wchar_t *path, size_t count)
{
    HMODULE module;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';
    module = NULL;

    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR) io4pt_overlay_get_key_path,
            &module)) {
        return;
    }

    if (GetModuleFileNameW(module, path, (DWORD) count) == 0) {
        path[0] = L'\0';
    }
}

static void io4pt_overlay_init(void)
{
    wchar_t key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (io4pt_overlay.initialized) {
        return;
    }

    memset(&io4pt_overlay, 0, sizeof(io4pt_overlay));
    io4pt_overlay_get_key_path(key_path, _countof(key_path));
    overlay_controls_ipc_format_name_w(mapping_name, sizeof(mapping_name), key_path);

    io4pt_overlay.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*io4pt_overlay.shared),
            mapping_name);

    if (io4pt_overlay.mapping == NULL) {
        io4pt_overlay.initialized = true;
        return;
    }

    error = GetLastError();
    io4pt_overlay.shared = (struct overlay_controls_ipc_shared *) MapViewOfFile(
            io4pt_overlay.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*io4pt_overlay.shared));

    if (io4pt_overlay.shared == NULL) {
        CloseHandle(io4pt_overlay.mapping);
        io4pt_overlay.mapping = NULL;
        io4pt_overlay.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(io4pt_overlay.shared, 0, sizeof(*io4pt_overlay.shared));
    }

    io4pt_overlay.initialized = true;
}

static void io4pt_overlay_publish(void)
{
    char status[OVERLAY_CONTROLS_STATUS_LEN];
    char slider_port[32];
    const char *slider_status;
    const char *controller_status;
    const char *io4_status;

    io4pt_overlay_init();

    if (io4pt_overlay.shared == NULL) {
        return;
    }

    if (io4pt_slider_port[0] != L'\0') {
        WideCharToMultiByte(
                CP_UTF8,
                0,
                io4pt_slider_port,
                -1,
                slider_port,
                sizeof(slider_port),
                NULL,
                NULL);
        slider_port[sizeof(slider_port) - 1] = '\0';
    } else {
        strncpy(slider_port, "-", sizeof(slider_port) - 1);
        slider_port[sizeof(slider_port) - 1] = '\0';
    }

    if (!io4pt_slider_enabled) {
        slider_status = "off ";
    } else if (io4pt_slider_connected && io4pt_slider_valid) {
        slider_status = "active ";
    } else if (io4pt_slider_connected) {
        slider_status = "opened/no data ";
    } else {
        slider_status = "waiting ";
    }

    if (!io4pt_enabled) {
        controller_status = "disabled";
        io4_status = "disabled";
    } else {
        controller_status = (io4pt_connected ||
                (io4pt_slider_connected && io4pt_slider_valid)) ?
                "connected" : "not connected";
        io4_status = io4pt_connected ? "connected" : "not connected";
    }

    _snprintf(
            status,
            sizeof(status),
            "Controller: %s | Real IO4: %s | Touch COM: %s%s",
            controller_status,
            io4_status,
            slider_status,
            io4pt_slider_enabled ? slider_port : "");
    status[sizeof(status) - 1] = '\0';

    io4pt_overlay.shared->api_version = OVERLAY_CONTROLS_API_VERSION;
    io4pt_overlay.shared->item_count = 0;
    strncpy(
            io4pt_overlay.shared->provider,
            "nativepassthrough",
            sizeof(io4pt_overlay.shared->provider) - 1);
    io4pt_overlay.shared->provider[
            sizeof(io4pt_overlay.shared->provider) - 1] = '\0';
    strncpy(
            io4pt_overlay.shared->title,
            "Native Passthrough",
            sizeof(io4pt_overlay.shared->title) - 1);
    io4pt_overlay.shared->title[sizeof(io4pt_overlay.shared->title) - 1] = '\0';
    strncpy(
            io4pt_overlay.shared->status,
            status,
            sizeof(io4pt_overlay.shared->status) - 1);
    io4pt_overlay.shared->status[sizeof(io4pt_overlay.shared->status) - 1] = '\0';

    InterlockedIncrement(&io4pt_overlay.shared->publish_seq);
}

static unsigned int __stdcall io4pt_thread_proc(void *ctx)
{
    (void) ctx;

    while (io4pt_enabled) {
        wchar_t path[MAX_PATH * 4];
        HANDLE fd;

        if (!io4pt_find_device_path(path, _countof(path))) {
            io4pt_connected = false;
            io4pt_overlay_publish();
            Sleep(1000);
            continue;
        }

        fd = CreateFileW(
                path,
                GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                NULL,
                OPEN_EXISTING,
                0,
                NULL);

        if (fd == INVALID_HANDLE_VALUE) {
            io4pt_connected = false;
            io4pt_overlay_publish();
            Sleep(1000);
            continue;
        }

        dprintf("Real IO4 passthrough: opened %S\n", path);
        io4pt_connected = true;
        io4pt_overlay_publish();

        while (io4pt_enabled) {
            struct io4pt_report_in report;
            DWORD nread;

            memset(&report, 0, sizeof(report));
            nread = 0;

            if (!ReadFile(fd, &report, sizeof(report), &nread, NULL)) {
                dprintf(
                        "Real IO4 passthrough: read failed: %lu\n",
                        GetLastError());
                break;
            }

            if (nread < sizeof(report) || report.report_id != 0x01) {
                continue;
            }

            EnterCriticalSection(&io4pt_lock);
            io4pt_state = report;
            io4pt_valid = true;
            LeaveCriticalSection(&io4pt_lock);
        }

        CloseHandle(fd);
        io4pt_connected = false;
        io4pt_overlay_publish();
        Sleep(1000);
    }

    return 0;
}

static unsigned int __stdcall io4pt_slider_thread_proc(void *ctx)
{
    (void) ctx;

    while (io4pt_enabled && io4pt_slider_enabled && !io4pt_slider_stop) {
        HANDLE fd;

        if (!io4pt_slider_open(&fd, io4pt_slider_port)) {
            EnterCriticalSection(&io4pt_lock);
            io4pt_slider_connected = false;
            io4pt_slider_valid = false;
            memset(io4pt_slider_pressure, 0, sizeof(io4pt_slider_pressure));
            LeaveCriticalSection(&io4pt_lock);
            touch_observer_report(0, NULL, 0, TOUCH_OBSERVER_NATIVE_SOURCE);
            io4pt_overlay_publish();
            Sleep(IO4PT_SLIDER_RETRY_MS);
            continue;
        }

        EnterCriticalSection(&io4pt_lock);
        io4pt_slider_connected = true;
        io4pt_slider_valid = false;
        memset(io4pt_slider_pressure, 0, sizeof(io4pt_slider_pressure));
        io4pt_slider_fd = fd;
        LeaveCriticalSection(&io4pt_lock);
        touch_observer_report(0, NULL, 0,
                TOUCH_OBSERVER_CONNECTED | TOUCH_OBSERVER_NATIVE_SOURCE);
        io4pt_overlay_publish();
        io4pt_slider_send_cmd(fd, SLIDER_CMD_RESET);
        Sleep(20);
        io4pt_slider_send_cmd(fd, SLIDER_CMD_GET_BOARD_INFO);
        Sleep(20);
        io4pt_slider_send_cmd(fd, SLIDER_CMD_AUTO_SCAN_START);
        io4pt_slider_read_loop(fd);
        EnterCriticalSection(&io4pt_lock);
        io4pt_slider_fd = INVALID_HANDLE_VALUE;
        io4pt_slider_valid = false;
        memset(io4pt_slider_pressure, 0, sizeof(io4pt_slider_pressure));
        LeaveCriticalSection(&io4pt_lock);
        CloseHandle(fd);

        EnterCriticalSection(&io4pt_lock);
        io4pt_slider_connected = false;
        LeaveCriticalSection(&io4pt_lock);
        touch_observer_report(0, NULL, 0, TOUCH_OBSERVER_NATIVE_SOURCE);
        io4pt_overlay_publish();
        Sleep(IO4PT_SLIDER_RETRY_MS);
    }

    io4pt_slider_thread = NULL;
    return 0;
}

static bool io4pt_slider_make_port_path(
        wchar_t *out,
        size_t out_cch,
        const wchar_t *port)
{
    if (out == NULL || out_cch == 0 || port == NULL || port[0] == L'\0') {
        return false;
    }

    if (wcsncmp(port, L"\\\\.\\", 4) == 0 ||
            wcsncmp(port, L"\\\\?\\", 4) == 0) {
        wcsncpy(out, port, out_cch - 1);
        out[out_cch - 1] = L'\0';
    } else {
        _snwprintf(out, out_cch, L"\\\\.\\%s", port);
        out[out_cch - 1] = L'\0';
    }

    return true;
}

static bool io4pt_slider_open(HANDLE *out, const wchar_t *port)
{
    wchar_t path[64];
    HANDLE fd;
    DCB dcb;
    COMMTIMEOUTS timeouts;

    if (out == NULL || !io4pt_slider_make_port_path(path, _countof(path), port)) {
        return false;
    }

    fd = CreateFileW(
            path,
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            0,
            NULL);

    if (fd == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();

        if (error != io4pt_slider_last_open_error) {
            dprintf(
                    "Real touch passthrough: open %S failed: %lu (%s)\n",
                    path,
                    error,
                    io4pt_win32_error_hint(error));
            io4pt_slider_last_open_error = error;
        }

        return false;
    }

    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if (GetCommState(fd, &dcb)) {
        dcb.BaudRate = CBR_115200;
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        SetCommState(fd, &dcb);
    }

    memset(&timeouts, 0, sizeof(timeouts));
    timeouts.ReadIntervalTimeout = 1;
    timeouts.ReadTotalTimeoutConstant = 20;
    timeouts.WriteTotalTimeoutConstant = 100;
    SetCommTimeouts(fd, &timeouts);
    PurgeComm(fd, PURGE_RXCLEAR | PURGE_TXCLEAR);

    dprintf("Real touch passthrough: opened %S\n", path);
    io4pt_slider_last_open_error = 0;
    *out = fd;
    return true;
}

static bool io4pt_slider_send_cmd(HANDLE fd, uint8_t cmd)
{
    struct slider_hdr req;
    uint8_t bytes[32];
    struct iobuf iobuf;
    DWORD written;

    req.sync = SLIDER_FRAME_SYNC;
    req.cmd = cmd;
    req.nbytes = 0;
    iobuf.bytes = bytes;
    iobuf.nbytes = sizeof(bytes);
    iobuf.pos = 0;

    if (FAILED(slider_frame_encode(&iobuf, &req, sizeof(req)))) {
        return false;
    }

    EnterCriticalSection(&io4pt_slider_write_lock);
    bool ok = WriteFile(fd, bytes, (DWORD) iobuf.pos, &written, NULL) &&
            written == iobuf.pos;
    LeaveCriticalSection(&io4pt_slider_write_lock);

    return ok;
}

static bool io4pt_slider_send_leds(HANDLE fd, const uint8_t *rgb)
{
    struct slider_req_set_led req;
    uint8_t bytes[160];
    struct iobuf iobuf;
    DWORD written;

    if (fd == INVALID_HANDLE_VALUE || rgb == NULL) {
        return false;
    }

    memset(&req, 0, sizeof(req));
    req.hdr.sync = SLIDER_FRAME_SYNC;
    req.hdr.cmd = SLIDER_CMD_SET_LED;
    req.hdr.nbytes = sizeof(req.payload);
    req.payload.unk = 0x28;
    memcpy(req.payload.rgb, rgb, sizeof(req.payload.rgb));

    iobuf.bytes = bytes;
    iobuf.nbytes = sizeof(bytes);
    iobuf.pos = 0;

    if (FAILED(slider_frame_encode(&iobuf, &req, sizeof(req)))) {
        return false;
    }

    EnterCriticalSection(&io4pt_slider_write_lock);
    bool ok = WriteFile(fd, bytes, (DWORD) iobuf.pos, &written, NULL) &&
            written == iobuf.pos;
    LeaveCriticalSection(&io4pt_slider_write_lock);

    return ok;
}

static void io4pt_slider_read_loop(HANDLE fd)
{
    uint8_t rx_bytes[520];
    uint8_t frame_bytes[260];
    struct iobuf rx;
    struct iobuf frame;
    union slider_req_any *pkt;
    DWORD last_emit;
    DWORD last_rx;
    DWORD next_init_retry;

    rx.bytes = rx_bytes;
    rx.nbytes = sizeof(rx_bytes);
    rx.pos = 0;
    frame.bytes = frame_bytes;
    frame.nbytes = sizeof(frame_bytes);
    frame.pos = 0;
    pkt = (union slider_req_any *) frame_bytes;
    last_emit = GetTickCount();
    last_rx = last_emit;
    next_init_retry = last_emit + IO4PT_SLIDER_INIT_RETRY_MS;

    while (io4pt_enabled && io4pt_slider_enabled && !io4pt_slider_stop) {
        DWORD nread;
        DWORD now;

        if (rx.pos >= rx.nbytes) {
            rx.pos = 0;
        }

        nread = 0;
        if (!ReadFile(fd, &rx.bytes[rx.pos], (DWORD) (rx.nbytes - rx.pos), &nread, NULL)) {
            dprintf("Real touch passthrough: read failed: %lu\n", GetLastError());
            break;
        }

        if (nread == 0) {
            now = GetTickCount();

            if (io4pt_slider_valid && io4pt_slider_callback != NULL &&
                    now - last_emit >= 16) {
                uint8_t pressure[32];

                EnterCriticalSection(&io4pt_lock);
                memcpy(pressure, io4pt_slider_pressure, sizeof(pressure));
                LeaveCriticalSection(&io4pt_lock);
                io4pt_slider_callback(pressure);
                last_emit = now;
            }

            if (now - last_rx >= IO4PT_SLIDER_NO_DATA_REOPEN_MS) {
                dprintf("Real touch passthrough: no data, reopening\n");
                break;
            }

            if (io4pt_slider_valid) {
                Sleep(1);
                continue;
            }

            if (now - next_init_retry < 0x80000000) {
                io4pt_slider_send_cmd(fd, SLIDER_CMD_RESET);
                Sleep(20);
                io4pt_slider_send_cmd(fd, SLIDER_CMD_GET_BOARD_INFO);
                Sleep(20);
                io4pt_slider_send_cmd(fd, SLIDER_CMD_AUTO_SCAN_START);
                next_init_retry = now + IO4PT_SLIDER_INIT_RETRY_MS;
            }

            Sleep(5);
            continue;
        }

        last_rx = GetTickCount();
        rx.pos += nread;

        for (;;) {
            HRESULT hr;

            frame.pos = 0;
            hr = slider_frame_decode(&frame, &rx);
            if (hr == S_FALSE) {
                break;
            }

            if (FAILED(hr)) {
                break;
            }

            if (pkt->hdr.cmd != SLIDER_CMD_AUTO_SCAN ||
                    pkt->hdr.nbytes !=
                            sizeof(((struct slider_resp_auto_scan *) pkt)->pressure)) {
                continue;
            }

            uint8_t pressure[32];
            bool was_valid;

            EnterCriticalSection(&io4pt_lock);
            was_valid = io4pt_slider_valid;
            memcpy(
                    io4pt_slider_pressure,
                    ((struct slider_resp_auto_scan *) pkt)->pressure,
                    sizeof(io4pt_slider_pressure));
            memcpy(pressure, io4pt_slider_pressure, sizeof(pressure));
            io4pt_slider_valid = true;
            LeaveCriticalSection(&io4pt_lock);
            /* Only a decoded 32-cell AUTO_SCAN packet refreshes hardware time.
               The existing 16ms cached callback repeats intentionally do not. */
            touch_observer_report(0, pressure, GetTickCount64(),
                    TOUCH_OBSERVER_CONNECTED | TOUCH_OBSERVER_VALID |
                    TOUCH_OBSERVER_HARDWARE_TIME | TOUCH_OBSERVER_NATIVE_SOURCE);
            if (io4pt_slider_callback != NULL) {
                io4pt_slider_callback(pressure);
            }
            if (!was_valid) {
                io4pt_overlay_publish();
            }
            last_emit = GetTickCount();
        }

        if (io4pt_slider_valid &&
                io4pt_slider_callback != NULL &&
                GetTickCount() - last_emit >= 16) {
            uint8_t pressure[32];

            EnterCriticalSection(&io4pt_lock);
            memcpy(pressure, io4pt_slider_pressure, sizeof(pressure));
            LeaveCriticalSection(&io4pt_lock);
            io4pt_slider_callback(pressure);
            last_emit = GetTickCount();
        }
    }
}

static bool io4pt_find_device_path(wchar_t *out, size_t out_cch)
{
    HDEVINFO devs;
    SP_DEVICE_INTERFACE_DATA iface;
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;
    DWORD index;
    DWORD required;
    bool found;

    if (out == NULL || out_cch == 0) {
        return false;
    }

    out[0] = L'\0';
    found = false;
    detail = NULL;
    devs = SetupDiGetClassDevsW(
            &hid_guid,
            NULL,
            NULL,
            DIGCF_DEVICEINTERFACE | DIGCF_PRESENT);

    if (devs == INVALID_HANDLE_VALUE) {
        return false;
    }

    for (index = 0; !found; index++) {
        memset(&iface, 0, sizeof(iface));
        iface.cbSize = sizeof(iface);

        if (!SetupDiEnumDeviceInterfaces(devs, NULL, &hid_guid, index, &iface)) {
            break;
        }

        required = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &iface, NULL, 0, &required, NULL);
        if (required == 0) {
            continue;
        }

        detail = malloc(required);
        if (detail == NULL) {
            break;
        }

        memset(detail, 0, required);
        detail->cbSize = sizeof(*detail);

        if (SetupDiGetDeviceInterfaceDetailW(
                    devs,
                    &iface,
                    detail,
                    required,
                    NULL,
                    NULL) &&
                io4pt_path_matches(detail->DevicePath)) {
            wcsncpy(out, detail->DevicePath, out_cch - 1);
            out[out_cch - 1] = L'\0';
            found = true;
        }

        free(detail);
        detail = NULL;
    }

    SetupDiDestroyDeviceInfoList(devs);
    return found;
}

static bool io4pt_path_matches(const wchar_t *path)
{
    const wchar_t needle[] = L"vid_0ca3";
    const wchar_t phantom[] = L"$io4\\vid_0ca3";

    if (path == NULL || path[0] == L'\0') {
        return false;
    }

    if (wcsncmp(path, phantom, wcslen(phantom)) == 0) {
        return false;
    }

    for (size_t i = 0; path[i] != L'\0'; i++) {
        size_t j;

        for (j = 0; needle[j] != L'\0'; j++) {
            if (path[i + j] == L'\0' ||
                    towlower(path[i + j]) != needle[j]) {
                break;
            }
        }

        if (needle[j] == L'\0') {
            return true;
        }
    }

    return false;
}
