#include <windows.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "chuniio/config.h"
#include "chuniio/leddata.h"
#include "chuniio/ledoutput.h"
#include "chuniio/pipeimpl.h"
#include "chuniio/serialimpl.h"

static struct _chuni_led_data_buf_t led_unescaped_buf[LED_BOARDS_TOTAL];
static struct _chuni_led_data_buf_t led_escaped_buf[LED_BOARDS_TOTAL];

static INIT_ONCE led_output_init_once = INIT_ONCE_STATIC_INIT;
static SRWLOCK led_output_lock = SRWLOCK_INIT;
static struct chuni_io_config *led_config;
static bool any_outputs_enabled;

static BOOL CALLBACK led_output_init_cb(
        PINIT_ONCE init_once,
        PVOID parameter,
        PVOID *context)
{
    int i;
    (void) init_once;
    (void) context;

    led_config = (struct chuni_io_config *) parameter;
    if (led_config == NULL) {
        return FALSE;
    }

    for (i = 0; i < LED_BOARDS_TOTAL; i++) {
        led_unescaped_buf[i].framing = LED_PACKET_FRAMING;
        led_unescaped_buf[i].board = (uint8_t) i;
        led_unescaped_buf[i].data_len = chuni_led_board_data_lens[i];

        led_escaped_buf[i].framing = LED_PACKET_FRAMING;
        led_escaped_buf[i].board = (uint8_t) i;
        led_escaped_buf[i].data_len = chuni_led_board_data_lens[i];
    }

    any_outputs_enabled =
            led_config->cab_led_output_pipe
            || led_config->controller_led_output_pipe
            || led_config->cab_led_output_serial
            || led_config->controller_led_output_serial;

    if (led_config->cab_led_output_pipe || led_config->controller_led_output_pipe) {
        led_pipe_init();
    }

    if (led_config->cab_led_output_serial || led_config->controller_led_output_serial) {
        led_serial_init(led_config->led_serial_port, (DWORD) led_config->led_serial_baud);
    }

    return TRUE;
}

HRESULT led_output_init(struct chuni_io_config *const cfg)
{
    if (cfg == NULL) {
        return E_INVALIDARG;
    }

    if (!InitOnceExecuteOnce(&led_output_init_once, led_output_init_cb, cfg, NULL)) {
        return E_FAIL;
    }

    return S_OK;
}

static struct _chuni_led_data_buf_t *escape_led_data(
        const struct _chuni_led_data_buf_t *unescaped)
{
    struct _chuni_led_data_buf_t *out_struct = &led_escaped_buf[unescaped->board];
    const uint8_t *in_buf = unescaped->data;
    uint8_t *out_buf = out_struct->data;
    uint16_t i = 0;
    uint16_t o = 0;

    while (i < unescaped->data_len && o + 2 <= LED_OUTPUT_DATA_SIZE_MAX) {
        uint8_t b = in_buf[i++];

        if (b == LED_PACKET_FRAMING || b == LED_PACKET_ESCAPE) {
            out_buf[o++] = LED_PACKET_ESCAPE;
            b--;
        }

        out_buf[o++] = b;
    }

    out_struct->data_len = o;
    return out_struct;
}

void led_output_update(uint8_t board, const uint8_t *rgb)
{
    struct _chuni_led_data_buf_t escaped_copy;
    struct _chuni_led_data_buf_t *escaped_data;

    if (board >= LED_BOARDS_TOTAL || rgb == NULL || !any_outputs_enabled || led_config == NULL) {
        return;
    }

    AcquireSRWLockExclusive(&led_output_lock);
    memcpy(led_unescaped_buf[board].data, rgb, chuni_led_board_data_lens[board]);
    led_unescaped_buf[board].data_len = chuni_led_board_data_lens[board];
    escaped_data = escape_led_data(&led_unescaped_buf[board]);
    escaped_copy = *escaped_data;
    ReleaseSRWLockExclusive(&led_output_lock);

    if (board < 2) {
        /* billboard (cab) */
        if (led_config->cab_led_output_pipe) {
            led_pipe_update(&escaped_copy);
        }

        if (led_config->cab_led_output_serial) {
            led_serial_update(&escaped_copy);
        }
    } else {
        /* slider */
        if (led_config->controller_led_output_pipe) {
            led_pipe_update(&escaped_copy);
        }

        if (led_config->controller_led_output_serial) {
            if (led_config->controller_led_output_openithm) {
                led_serial_update_openithm(rgb);
            } else {
                led_serial_update(&escaped_copy);
            }
        }
    }
}
