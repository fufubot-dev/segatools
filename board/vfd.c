/* This is some sort of LCD display found on various cabinets. It is driven
   directly by amdaemon, and it has something to do with displaying the status
   of electronic payments.

   Part number in schematics is "VFD GP1232A02A FUTABA".
*/

#include <windows.h>

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "board/aime-dll.h"
#include "board/vfd.h"
#include "board/vfd-cmd.h"

#include "hook/iohook.h"

#include "hooklib/uart.h"

#include "util/dprintf.h"
#include "util/dump.h"
#include "util/env.h"

#define VFD_BRIGHTNESS_MAX 4

static HRESULT vfd_handle_irp(struct irp *irp);
static HRESULT vfd_handle_get_version(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_reset(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_clear_screen(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_brightness(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_screen_on(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_h_scroll(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_draw_image(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_cursor(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_encoding(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_text_wnd(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_set_text_speed(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_write_text(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_enable_scroll(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_disable_scroll(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_rotate(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_create_char(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static HRESULT vfd_handle_create_char2(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart);
static void vfd_publish_state(void);
static const char *vfd_get_encoding_name(int encoding);
static void vfd_print_text(const char *str, int len);
static void vfd_read_text_until_sync(struct const_iobuf *reader);

static struct uart vfd_uart;
static uint8_t vfd_written[4096];
static uint8_t vfd_readable[4096];
static uint8_t vfd_enable;
static uint8_t vfd_redirect;
static char com_name[16];
static HANDLE com_device;
static bool utf_enabled;
static struct aime_io_vfd_state vfd_state;

HRESULT vfd_hook_init(unsigned int port_no)
{
    const wchar_t *config_path;

    config_path = get_config_path();
    vfd_enable = GetPrivateProfileIntW(L"vfd", L"enable", 2, config_path);
    vfd_redirect = GetPrivateProfileIntW(L"vfd", L"redirect", 0, config_path);
    utf_enabled = GetPrivateProfileIntW(L"vfd", L"utfConversion", 0, config_path);

    if (!vfd_enable) {
        return S_FALSE;
    }

    if (vfd_enable == 2) {
        snprintf(com_name, sizeof(com_name), "\\\\.\\COM%u", port_no);
        com_device = CreateFileA(
                com_name,
                GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                0,
                NULL);

        if (com_device != INVALID_HANDLE_VALUE) {
            CloseHandle(com_device);

            if (!vfd_redirect) {
                return S_FALSE;
            }
        }
    }

    memset(&vfd_state, 0, sizeof(vfd_state));
    vfd_state.encoding = VFD_ENC_SHIFT_JIS;
    vfd_publish_state();

    uart_init(&vfd_uart, port_no);
    vfd_uart.written.bytes = vfd_written;
    vfd_uart.written.nbytes = sizeof(vfd_written);
    vfd_uart.readable.bytes = vfd_readable;
    vfd_uart.readable.nbytes = sizeof(vfd_readable);

    com_device = INVALID_HANDLE_VALUE;

    if (vfd_redirect) {
        dprintf("VFD: redirect enable, target COM%d.\n", vfd_redirect);
        snprintf(com_name, sizeof(com_name), "\\\\.\\COM%d", vfd_redirect);
        com_device = CreateFileA(
                com_name,
                GENERIC_READ | GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                0,
                NULL);

        if (com_device != INVALID_HANDLE_VALUE) {
            DCB dcb;

            dprintf("VFD: CreateFile OK.\n");
            memset(&dcb, 0, sizeof(dcb));
            dcb.DCBlength = sizeof(dcb);
            GetCommState(com_device, &dcb);
            dcb.BaudRate = 115200;
            dcb.ByteSize = 8;
            dcb.StopBits = ONESTOPBIT;
            dcb.Parity = NOPARITY;
            SetCommState(com_device, &dcb);
            EscapeCommFunction(com_device, SETDTR);
            EscapeCommFunction(com_device, SETRTS);
        } else {
            dprintf("VFD: CreateFile error.\n");
        }
    }

    dprintf("VFD: hook enabled.\n");
    return iohook_push_handler(vfd_handle_irp);
}

static void vfd_publish_state(void)
{
    if (aime_dll.vfd_set_state != NULL) {
        aime_dll.vfd_set_state(&vfd_state);
    }
}

static const char *vfd_get_encoding_name(int encoding)
{
    switch (encoding) {
    case VFD_ENC_GB2312:
        return "gb2312";
    case VFD_ENC_BIG5:
        return "big5";
    case VFD_ENC_SHIFT_JIS:
        return "shift-jis";
    case VFD_ENC_KSC5601:
        return "ks_c_5601-1987";
    default:
        return "unknown";
    }
}

static void vfd_print_text(const char *str, int len)
{
    int codepage;
    wchar_t encoded[1024];

    if (utf_enabled) {
        memset(encoded, 0, sizeof(encoded));
        codepage = 0;

        if (vfd_state.encoding == VFD_ENC_GB2312) {
            codepage = 936;
        } else if (vfd_state.encoding == VFD_ENC_BIG5) {
            codepage = 950;
        } else if (vfd_state.encoding == VFD_ENC_SHIFT_JIS) {
            codepage = 932;
        } else if (vfd_state.encoding == VFD_ENC_KSC5601) {
            codepage = 949;
        }

        if (codepage != 0
                && MultiByteToWideChar(codepage, MB_USEGLYPHCHARS, str, len, encoded, _countof(encoded))) {
            dprintf("VFD: Text: %ls\n", encoded);
        } else {
            dprintf("VFD: Text conversion failed: %ld\n", GetLastError());
        }
    } else {
        dprintf("VFD: Text: %.*s\n", len, str);
    }

    if (aime_dll.vfd_set_text != NULL) {
        aime_dll.vfd_set_text((const uint8_t *) str, (size_t) len, &vfd_state);
    }
}

static void vfd_read_text_until_sync(struct const_iobuf *reader)
{
    int len;
    char *str;

    if (reader->pos >= reader->nbytes) {
        return;
    }

    len = 0;

    while (reader->pos + len < reader->nbytes
            && reader->bytes[reader->pos + len] != VFD_SYNC_BYTE
            && reader->bytes[reader->pos + len] != VFD_SYNC_BYTE2) {
        len++;
    }

    if (len <= 0) {
        return;
    }

    str = malloc((size_t) len + 1);

    if (str == NULL) {
        return;
    }

    memset(str, 0, (size_t) len + 1);
    iobuf_read(reader, str, len);
    str[len] = '\0';
    vfd_print_text(str, len);
    free(str);
}

static HRESULT vfd_handle_irp(struct irp *irp)
{
    HRESULT hr;
    struct const_iobuf reader;
    struct iobuf *writer;

    assert(irp != NULL);

    if (!uart_match_irp(&vfd_uart, irp)) {
        return iohook_invoke_next(irp);
    }

    hr = uart_handle_irp(&vfd_uart, irp);

    if (FAILED(hr) || irp->op != IRP_OP_WRITE) {
        return hr;
    }

    if (vfd_redirect && com_device != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(com_device, vfd_uart.written.bytes, (DWORD) vfd_uart.written.pos, &written, NULL);
    }

    iobuf_flip(&reader, &vfd_uart.written);
    writer = &vfd_uart.readable;

    while (reader.pos < reader.nbytes) {
        if (vfd_frame_sync(&reader)) {
            uint8_t cmd;

            reader.pos++;
            iobuf_read_8(&reader, &cmd);

            if (cmd == VFD_CMD_GET_VERSION) {
                hr = vfd_handle_get_version(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_RESET) {
                hr = vfd_handle_reset(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_CLEAR_SCREEN) {
                hr = vfd_handle_clear_screen(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_BRIGHTNESS) {
                hr = vfd_handle_set_brightness(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_SCREEN_ON) {
                hr = vfd_handle_set_screen_on(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_H_SCROLL) {
                hr = vfd_handle_set_h_scroll(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_DRAW_IMAGE) {
                hr = vfd_handle_draw_image(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_CURSOR) {
                hr = vfd_handle_set_cursor(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_ENCODING) {
                hr = vfd_handle_set_encoding(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_TEXT_WND) {
                hr = vfd_handle_set_text_wnd(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_SET_TEXT_SPEED) {
                hr = vfd_handle_set_text_speed(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_WRITE_STATIC) {
                dprintf("VFD: Write Static Text\n");
                vfd_read_text_until_sync(&reader);
                hr = S_FALSE;
            } else if (cmd == VFD_CMD_WRITE_TEXT) {
                hr = vfd_handle_write_text(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_ENABLE_SCROLL) {
                hr = vfd_handle_enable_scroll(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_DISABLE_SCROLL) {
                hr = vfd_handle_disable_scroll(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_ROTATE) {
                hr = vfd_handle_rotate(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_CREATE_CHAR) {
                hr = vfd_handle_create_char(&reader, writer, &vfd_uart);
            } else if (cmd == VFD_CMD_CREATE_CHAR2) {
                hr = vfd_handle_create_char2(&reader, writer, &vfd_uart);
            } else {
                dprintf("VFD: Unknown command 0x%x\n", cmd);
                dump_const_iobuf(&reader);
                hr = S_FALSE;
            }
        } else {
            vfd_read_text_until_sync(&reader);
            hr = S_FALSE;
        }

        if (FAILED(hr)) {
            return hr;
        }
    }

    vfd_uart.written.pos = 0;

    return S_OK;
}

static HRESULT vfd_handle_get_version(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    struct vfd_resp_board_info resp;
    uint8_t subcmd;

    (void) uart;

    if (reader->pos < reader->nbytes
            && reader->bytes[reader->pos] != VFD_SYNC_BYTE
            && reader->bytes[reader->pos] != VFD_SYNC_BYTE2) {
        iobuf_read_8(reader, &subcmd);
        dprintf("VFD: Get Version (0x%02x)\n", subcmd);
    } else {
        dprintf("VFD: Get Version\n");
    }

    memset(&resp, 0, sizeof(resp));
    resp.unk1 = 2;
    strcpy(resp.version, "01.20");
    resp.unk2 = 1;

    return vfd_frame_encode(writer, &resp, sizeof(resp));
}

static HRESULT vfd_handle_reset(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    (void) reader;
    (void) writer;
    (void) uart;

    dprintf("VFD: Reset\n");
    memset(&vfd_state, 0, sizeof(vfd_state));
    vfd_state.encoding = VFD_ENC_SHIFT_JIS;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_clear_screen(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    (void) writer;
    (void) uart;

    if (reader->pos + 1 <= reader->nbytes) {
        uint8_t next;
        bool next_is_sync;
        bool end_or_sync;
        uint8_t follow;
        uint8_t brightness;

        next = reader->bytes[reader->pos];
        next_is_sync = next == VFD_SYNC_BYTE || next == VFD_SYNC_BYTE2;

        if (!next_is_sync && next <= VFD_BRIGHTNESS_MAX) {
            end_or_sync = reader->pos + 1 >= reader->nbytes;

            if (!end_or_sync) {
                follow = reader->bytes[reader->pos + 1];
                end_or_sync = follow == VFD_SYNC_BYTE || follow == VFD_SYNC_BYTE2;
            }

            if (end_or_sync) {
                iobuf_read_8(reader, &brightness);
                dprintf("VFD: Brightness (compat), %d\n", brightness);
                vfd_state.brightness = brightness;
                vfd_publish_state();
                return S_FALSE;
            }
        }
    }

    dprintf("VFD: Clear Screen\n");
    vfd_state.clear_seq++;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_set_brightness(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t brightness;

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &brightness);

    if (brightness > VFD_BRIGHTNESS_MAX) {
        dprintf("VFD: Brightness, invalid argument\n");
        return E_FAIL;
    }

    dprintf("VFD: Brightness, %d\n", brightness);
    vfd_state.brightness = brightness;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_set_screen_on(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t value;

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &value);

    if (value > 1) {
        dprintf("VFD: Screen Power, invalid argument\n");
        return E_FAIL;
    }

    dprintf("VFD: Screen Power, %d\n", value);
    vfd_state.screen_on = value;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_set_h_scroll(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint16_t x;

    (void) writer;
    (void) uart;

    iobuf_read_be16(reader, &x);
    dprintf("VFD: Horizontal Scroll, X=%d\n", x);
    vfd_state.h_scroll = x;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_draw_image(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint16_t x0;
    uint16_t w;
    uint16_t h_lines;
    uint16_t h_pixels;
    uint8_t y0;
    uint8_t y1;
    size_t payload;
    size_t remaining;

    (void) writer;
    (void) uart;

    iobuf_read_be16(reader, &x0);
    iobuf_read_8(reader, &y0);
    iobuf_read_be16(reader, &w);
    iobuf_read_8(reader, &y1);

    if (y1 >= y0) {
        h_lines = (uint16_t) (y1 - y0 + 1);
    } else {
        h_lines = 0;
    }

    h_pixels = (uint16_t) (h_lines * 8);
    dprintf("VFD: Draw image, %dx%d @%d,%d\n", w, h_pixels, x0, y0);

    payload = (size_t) w * (size_t) h_pixels;
    remaining = reader->nbytes - reader->pos;

    if (payload > remaining) {
        payload = remaining;
    }

    reader->pos += payload;
    return S_FALSE;
}

static HRESULT vfd_handle_set_cursor(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint16_t x;
    uint8_t y;

    (void) writer;
    (void) uart;

    iobuf_read_be16(reader, &x);
    iobuf_read_8(reader, &y);
    dprintf("VFD: Set Cursor, x=%d,y=%d\n", x, y);
    vfd_state.cursor_x = x;
    vfd_state.cursor_y = y;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_set_encoding(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t encoding;

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &encoding);
    dprintf("VFD: Set Encoding, %d (%s)\n", encoding, vfd_get_encoding_name(encoding));

    if (encoding > VFD_ENC_MAX) {
        dprintf("Invalid encoding specified\n");
        return E_FAIL;
    }

    vfd_state.encoding = encoding;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_set_text_wnd(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint16_t x0;
    uint16_t w;
    uint16_t x1;
    uint8_t y0;
    uint8_t h;
    uint8_t y1;

    (void) writer;
    (void) uart;

    iobuf_read_be16(reader, &x0);
    iobuf_read_8(reader, &y0);
    iobuf_read_be16(reader, &w);
    iobuf_read_8(reader, &h);

    x1 = (uint16_t) (x0 + w);
    y1 = (uint8_t) (y0 + h);

    dprintf("VFD: Set Text Window, x=%d,y=%d,w=%d,h=%d\n", x0, y0, w, h);
    vfd_state.wnd_x0 = x0;
    vfd_state.wnd_y0 = y0;
    vfd_state.wnd_x1 = x1;
    vfd_state.wnd_y1 = y1;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_set_text_speed(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t speed;

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &speed);
    dprintf("VFD: Set Text Speed, %d\n", speed);
    vfd_state.text_speed = speed;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_write_text(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t len;
    char *str;

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &len);
    str = malloc((size_t) len + 1);

    if (str == NULL) {
        return E_OUTOFMEMORY;
    }

    iobuf_read(reader, str, len);
    str[len] = '\0';
    vfd_print_text(str, len);
    free(str);
    return S_FALSE;
}

static HRESULT vfd_handle_enable_scroll(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    (void) reader;
    (void) writer;
    (void) uart;

    dprintf("VFD: Enable Scrolling\n");
    vfd_state.scroll_enabled = 1;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_disable_scroll(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    (void) reader;
    (void) writer;
    (void) uart;

    dprintf("VFD: Disable Scrolling\n");
    vfd_state.scroll_enabled = 0;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_rotate(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t rotate;

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &rotate);
    dprintf("VFD: Rotate, %d\n", rotate);
    vfd_state.rotate = rotate;
    vfd_publish_state();
    return S_FALSE;
}

static HRESULT vfd_handle_create_char(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t type;
    char buf[32];

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &type);
    iobuf_read(reader, buf, sizeof(buf));
    dprintf("VFD: Create character, %d\n", type);
    return S_FALSE;
}

static HRESULT vfd_handle_create_char2(
        struct const_iobuf *reader,
        struct iobuf *writer,
        struct uart *uart)
{
    uint8_t type1;
    uint8_t type2;
    char buf[16];

    (void) writer;
    (void) uart;

    iobuf_read_8(reader, &type1);
    iobuf_read_8(reader, &type2);
    iobuf_read(reader, buf, sizeof(buf));
    dprintf("VFD: Create character, %d, %d\n", type1, type2);
    return S_FALSE;
}
