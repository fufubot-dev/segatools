#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "chusanhook/led15093.h"
#include "chusanhook/led15093-struct.h"
#include "chusanhook/led15093-cmd.h"
#include "chusanhook/led15093-frame.h"
#include "chusanhook/chuni-dll.h"
#include "hook/iohook.h"
#include "hooklib/uart.h"
#include "util/cab_led_ipc.h"
#include "util/dprintf.h"
#include "util/dump.h"

static HRESULT led15093_handle_irp(struct irp *irp);
static HRESULT led15093_handle_irp_locked(struct led15093 *led, struct uart *uart, struct irp *irp);

static void led15093_init(struct led15093 *led, uint8_t nth);
static HRESULT led15093_dispatch(void *ctx, const void *v_req, void *v_res);
static void led15093_transact(struct led15093 *led, struct iobuf *res_frame, const void *req_bytes, size_t req_nbytes);

static HRESULT led15093_cmd_get_board_info(const struct led15093 *led, const struct led15093_req_header *req, struct led15093_res_get_board_info *res);
static HRESULT led15093_cmd_get_protocol_version(const struct led15093 *led, const struct led15093_req_header *req, struct led15093_res_get_protocol_version *res);
static HRESULT led15093_cmd_get_firm_sum(const struct led15093 *led, const struct led15093_req_header *req, struct led15093_res_get_firm_sum *res);
static HRESULT led15093_cmd_set_timeout(const struct led15093 *led, const struct led15093_req_set_timeout *req, struct led15093_res_set_timeout *res);
static HRESULT led15093_cmd_get_board_status(const struct led15093 *led, const struct led15093_req_get_board_status *req, struct led15093_res_get_board_status *res);
static HRESULT led15093_cmd_set_disable_response(const struct led15093 *led, const struct led15093_req_set_disable_response *req, struct led15093_res_set_disable_response *res);
static HRESULT led15093_cmd_set_led_direct(const struct led15093 *led, const struct led15093_req_set_led_direct *req, struct led15093_res_header *res);
static HRESULT led15093_cmd_reset(const struct led15093 *led, const struct led15093_req_reset *req, struct led15093_res_header *res);

static CRITICAL_SECTION led15093_lock1;
static CRITICAL_SECTION led15093_lock2;

static struct uart led15093_uart1;
static uint8_t led15093_written_bytes1[520];
static uint8_t led15093_readable_bytes1[520];

static struct uart led15093_uart2;
static uint8_t led15093_written_bytes2[520];
static uint8_t led15093_readable_bytes2[520];

static struct led15093 led1;
static struct led15093 led2;
static uint8_t led15093_latest_colors[2][198];
static HANDLE led15093_ipc_mapping;
static struct cab_led_ipc_shared *led15093_ipc_shared;

static void led15093_ipc_init(void);
static void led15093_ipc_publish(void);

static const uint8_t led15093_board_info[] = {
    0x31, 0x35, 0x30, 0x39, 0x33, 0x2D, 0x30, 0x36, // boardNo: 15093-06
    0x0A,
    0x36, 0x37, 0x31, 0x30, 0x20, // customChipNo: 6710A
    0xFF,
    0x90 // firmRevision: 0x90
};

static const uint8_t led15093_firm_sum[] = {
    0xAD, 0xF7 // sum
};

static const uint8_t led15093_protocol_ver[] = {
    0x01, 0x00, 0x00 // appliMode major minor
};

HRESULT led15093_hook_init(const struct led_config *cfg)
{
    led15093_ipc_init();

    if(chuni_dll.led_init == NULL || chuni_dll.led_set_colors == NULL)
        return S_FALSE;
    if (!cfg->enable)
        return S_FALSE;

    led15093_init(&led1, 0x00);
    led15093_init(&led2, 0x01);
    memset(led15093_latest_colors, 0, sizeof(led15093_latest_colors));

    InitializeCriticalSection(&led15093_lock1);
    InitializeCriticalSection(&led15093_lock2);

    uart_init(&led15093_uart1, cfg->com0);
    led15093_uart1.written.bytes = led15093_written_bytes1;
    led15093_uart1.written.nbytes = sizeof(led15093_written_bytes1);
    led15093_uart1.readable.bytes = led15093_readable_bytes1;
    led15093_uart1.readable.nbytes = sizeof(led15093_readable_bytes1);

    uart_init(&led15093_uart2, cfg->com1);
    led15093_uart2.written.bytes = led15093_written_bytes2;
    led15093_uart2.written.nbytes = sizeof(led15093_written_bytes2);
    led15093_uart2.readable.bytes = led15093_readable_bytes2;
    led15093_uart2.readable.nbytes = sizeof(led15093_readable_bytes2);

    return iohook_push_handler(led15093_handle_irp);
}

void led15093_get_latest_colors(uint8_t nth, uint8_t *rgb, size_t nbytes)
{
    if (rgb == NULL || nbytes == 0) {
        return;
    }

    memset(rgb, 0, nbytes);

    if (nth >= 2) {
        return;
    }

    if (nbytes > sizeof(led15093_latest_colors[nth])) {
        nbytes = sizeof(led15093_latest_colors[nth]);
    }

    memcpy(rgb, led15093_latest_colors[nth], nbytes);
}

static void led15093_ipc_get_key_path(char *path, size_t count)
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

static void led15093_ipc_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (led15093_ipc_shared != NULL || led15093_ipc_mapping != NULL) {
        return;
    }

    led15093_ipc_get_key_path(key_path, sizeof(key_path));
    cab_led_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    led15093_ipc_mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*led15093_ipc_shared),
            mapping_name);

    if (led15093_ipc_mapping == NULL) {
        return;
    }

    error = GetLastError();
    led15093_ipc_shared = (struct cab_led_ipc_shared *) MapViewOfFile(
            led15093_ipc_mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*led15093_ipc_shared));

    if (led15093_ipc_shared == NULL) {
        CloseHandle(led15093_ipc_mapping);
        led15093_ipc_mapping = NULL;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(led15093_ipc_shared, 0, sizeof(*led15093_ipc_shared));
    }

    led15093_ipc_shared->api_version = CAB_LED_IPC_API_VERSION;
    led15093_ipc_publish();
}

static void led15093_ipc_publish(void)
{
    led15093_ipc_init();

    if (led15093_ipc_shared == NULL) {
        return;
    }

    memcpy(led15093_ipc_shared->left, led15093_latest_colors[0], sizeof(led15093_ipc_shared->left));
    memcpy(led15093_ipc_shared->right, led15093_latest_colors[1], sizeof(led15093_ipc_shared->right));
    InterlockedIncrement(&led15093_ipc_shared->status_seq);
}

static HRESULT led15093_handle_irp(struct irp *irp)
{
    HRESULT hr;

    assert(irp != NULL);

    if (uart_match_irp(&led15093_uart1, irp))
    {
        EnterCriticalSection(&led15093_lock1);
        hr = led15093_handle_irp_locked(&led1, &led15093_uart1, irp);
        LeaveCriticalSection(&led15093_lock1);
        return hr;
    }

    if (uart_match_irp(&led15093_uart2, irp))
    {
        EnterCriticalSection(&led15093_lock2);
        hr = led15093_handle_irp_locked(&led2, &led15093_uart2, irp);
        LeaveCriticalSection(&led15093_lock2);
        return hr;
    }

    return iohook_invoke_next(irp);
}

static HRESULT led15093_handle_irp_locked(struct led15093 *led, struct uart *uart, struct irp *irp)
{
    HRESULT hr;

#if 0
    if (irp->op == IRP_OP_WRITE)
    {
        dprintf("LED15093 WRITE:\n");
        dump_const_iobuf(&irp->write);
    }
#endif

#if 0
    if (irp->op == IRP_OP_READ && uart->readable.pos > 0)
    {
        dprintf("LED15093 READ:\n");
        dump_iobuf(&(uart->readable));
    }
#endif

    if (irp->op == IRP_OP_OPEN)
    {
        dprintf("LED15093: Starting backend\n");
        hr = chuni_dll.led_init(led->nth);

        if (FAILED(hr))
        {
            dprintf("LED15093: Backend error: %x\n", (int)hr);
            return hr;
        }
    }

    hr = uart_handle_irp(uart, irp);

    if (FAILED(hr) || irp->op != IRP_OP_WRITE)
    {
        return hr;
    }

    led15093_transact(
        led,
        &uart->readable,
        uart->written.bytes,
        uart->written.pos);

    uart->written.pos = 0;

    return hr;
}

/* === 调试 === */

#ifdef NDEBUG
#define led15093_dprintfv(led, fmt, ap)
#define led15093_dprintf(led, fmt, ...)
#else
static void led15093_dprintfv(
    const struct led15093 *led,
    const char *fmt,
    va_list ap)
{
    char body[256];
    char line[320];

    vsnprintf(body, sizeof(body), fmt, ap);
    snprintf(line, sizeof(line), "RGB LED15093 %02x: %s", led->nth, body);
    dprintf("%s", line);
}

static void led15093_dprintf(
    const struct led15093 *led,
    const char *fmt,
    ...)
{
    va_list ap;

    va_start(ap, fmt);
    led15093_dprintfv(led, fmt, ap);
    va_end(ap);
}
#endif

/* ==== 下面抄的sg-led ==== */

static void led15093_init(
    struct led15093 *led,
    uint8_t nth)
{
    assert(led != NULL);
    led->nth = nth;
}

static void led15093_transact(
    struct led15093 *led,
    struct iobuf *res_frame,
    const void *req_bytes,
    size_t req_nbytes)
{
    assert(led != NULL);
    assert(res_frame != NULL);
    assert(req_bytes != NULL);

    led15093_req_transact(res_frame, req_bytes, req_nbytes, led15093_dispatch, led);
}

static HRESULT led15093_dispatch(
    void *ctx,
    const void *v_req,
    void *v_res)
{
    const struct led15093 *led;
    const union led15093_req_any *req;
    union led15093_res_any *res;

    led = ctx;
    req = v_req;
    res = v_res;

    switch (req->simple.cmd)
    {
    case RGB15093_CMD_RESET:
        return led15093_cmd_reset(led, &req->reset, &res->simple);
    case RGB15093_CMD_SET_TIMEOUT:
        return led15093_cmd_set_timeout(led, &req->set_timeout, &res->set_timeout);
    case RGB15093_CMD_SET_DISABLE_RESPONSE:
        return led15093_cmd_set_disable_response(led, &req->set_disable_response, &res->set_disable_response);
    case RGB15093_CMD_SET_LED_DIRECT:
        return led15093_cmd_set_led_direct(led, &req->set_led_direct, &res->simple);
    case RGB15093_CMD_GET_BOARD_INFO:
        return led15093_cmd_get_board_info(led, &req->simple, &res->get_board_info);
    case RGB15093_CMD_GET_BOARD_STATUS:
        return led15093_cmd_get_board_status(led, &req->get_board_status, &res->get_board_status);
    case RGB15093_CMD_GET_FIRM_SUM:
        return led15093_cmd_get_firm_sum(led, &req->simple, &res->get_firm_sum);
    case RGB15093_CMD_GET_PROTOCOL_VERSION:
        return led15093_cmd_get_protocol_version(led, &req->simple, &res->get_protocol_version);
    default:
        led15093_dprintf(led, "Unimpl command %02x\n", req->simple.cmd);
        return E_NOTIMPL;
    }
    return E_NOTIMPL;
}

/* === 命令处理 === */

static HRESULT led15093_cmd_get_board_info(
    const struct led15093 *led,
    const struct led15093_req_header *req,
    struct led15093_res_get_board_info *res)
{
    led15093_dprintf(led, "Get board info\n");

    led15093_res_init(&res->res, req, sizeof(res->payload) + sizeof(res->res.hdr));
    memcpy(res->payload, led15093_board_info, sizeof(led15093_board_info));
    return S_OK;
}

static HRESULT led15093_cmd_get_protocol_version(
    const struct led15093 *led,
    const struct led15093_req_header *req,
    struct led15093_res_get_protocol_version *res)
{
    led15093_dprintf(led, "Get protocol version\n");

    led15093_res_init(&res->res, req, 3 + sizeof(res->res.hdr));
    res->appli_mode = led15093_firm_sum[0];
    res->major = led15093_protocol_ver[1];
    res->minor = led15093_protocol_ver[2];
    return S_OK;
}

static HRESULT led15093_cmd_get_firm_sum(
    const struct led15093 *led,
    const struct led15093_req_header *req,
    struct led15093_res_get_firm_sum *res)
{
    led15093_dprintf(led, "Get firm sum\n");

    led15093_res_init(&res->res, req, 2 + sizeof(res->res.hdr));
    res->sum_upper = led15093_firm_sum[0];
    res->sum_lower = led15093_firm_sum[1];
    return S_OK;
}

static HRESULT led15093_cmd_set_timeout(
    const struct led15093 *led,
    const struct led15093_req_set_timeout *req,
    struct led15093_res_set_timeout *res)
{
    led15093_dprintf(led, "Set timeout\n");

    led15093_res_init(&res->res, &req->req, 2 + sizeof(res->res.hdr));
    res->timeout_upper = 0;
    res->timeout_lower = 0;
    return S_OK;
}

static HRESULT led15093_cmd_get_board_status(
    const struct led15093 *led,
    const struct led15093_req_get_board_status *req,
    struct led15093_res_get_board_status *res)
{
    led15093_dprintf(led, "Get board status\n");

    led15093_res_init(&res->res, &req->req, 4 + sizeof(res->res.hdr));
    res->ack_board_flag = 0;
    res->ack_uart_flag = 0;
    res->ack_cmd_flag = 0;
    res->dipsw = 0;
    return S_OK;
}

static HRESULT led15093_cmd_set_disable_response(
    const struct led15093 *led,
    const struct led15093_req_set_disable_response *req,
    struct led15093_res_set_disable_response *res)
{
    led15093_dprintf(led, "Set disable response\n");

    led15093_res_init(&res->res, &req->req, 1 + sizeof(res->res.hdr));
    res->enable = 0;
    return S_OK;
}

static HRESULT led15093_cmd_set_led_direct(
    const struct led15093 *led,
    const struct led15093_req_set_led_direct *req,
    struct led15093_res_header *res)
{
    assert(chuni_dll.led_set_colors != NULL);

    // led15093_dprintf(led, "Set led direct\n");
    if (led->nth < 2) {
        memcpy(led15093_latest_colors[led->nth], req->led_colors, sizeof(req->led_colors));
        led15093_ipc_publish();
    }
    chuni_dll.led_set_colors(led->nth, req->led_colors);

    led15093_res_init(res, &req->req, sizeof(res->hdr));
    return S_OK;
}

static HRESULT led15093_cmd_reset(
    const struct led15093 *led,
    const struct led15093_req_reset *req,
    struct led15093_res_header *res)
{
    led15093_dprintf(led, "Reset\n");

    led15093_res_init(res, &req->req, sizeof(res->hdr));
    return S_OK;
}
