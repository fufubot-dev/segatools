#include <windows.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "chuniio/leddata.h"
#include "chuniio/serialimpl.h"
#include "util/dprintf.h"

static HANDLE serial_port = INVALID_HANDLE_VALUE;
static SRWLOCK serial_write_lock = SRWLOCK_INIT;

HRESULT led_serial_init(const wchar_t *led_com, DWORD baud)
{
    BOOL status;
    DCB dcb_serial_params;
    COMMTIMEOUTS timeouts;

    if (led_com == NULL || led_com[0] == L'\0') {
        return E_INVALIDARG;
    }

    serial_port = CreateFileW(
            led_com,
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            0,
            NULL);

    if (serial_port == INVALID_HANDLE_VALUE) {
        dprintf("Chunithm Serial LEDs: Failed to open COM port (Attempted on %S)\n", led_com);
        return E_FAIL;
    }

    dprintf("Chunithm Serial LEDs: COM port opened (%S)\n", led_com);

    memset(&dcb_serial_params, 0, sizeof(dcb_serial_params));
    dcb_serial_params.DCBlength = sizeof(dcb_serial_params);
    status = GetCommState(serial_port, &dcb_serial_params);
    if (!status) {
        CloseHandle(serial_port);
        serial_port = INVALID_HANDLE_VALUE;
        return E_FAIL;
    }

    dcb_serial_params.BaudRate = baud;
    dcb_serial_params.ByteSize = 8;
    dcb_serial_params.StopBits = ONESTOPBIT;
    dcb_serial_params.Parity = NOPARITY;
    SetCommState(serial_port, &dcb_serial_params);

    memset(&timeouts, 0, sizeof(timeouts));
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutConstant = 50;
    timeouts.ReadTotalTimeoutMultiplier = 10;
    timeouts.WriteTotalTimeoutConstant = 50;
    timeouts.WriteTotalTimeoutMultiplier = 10;
    SetCommTimeouts(serial_port, &timeouts);

    return S_OK;
}

void led_serial_update(const struct _chuni_led_data_buf_t *data)
{
    DWORD bytes_written = 0;

    if (data == NULL || data->board >= LED_BOARDS_TOTAL || serial_port == INVALID_HANDLE_VALUE) {
        return;
    }

    AcquireSRWLockExclusive(&serial_write_lock);
    if (serial_port != INVALID_HANDLE_VALUE) {
        WriteFile(
                serial_port,
                data,
                (DWORD) (LED_OUTPUT_HEADER_SIZE + data->data_len),
                &bytes_written,
                NULL);
    }
    ReleaseSRWLockExclusive(&serial_write_lock);
}

void led_serial_update_openithm(const uint8_t *rgb)
{
    uint8_t led_buffer[100];
    DWORD bytes_written = 0;

    if (rgb == NULL || serial_port == INVALID_HANDLE_VALUE) {
        return;
    }

    led_buffer[0] = 0xAA;
    led_buffer[1] = 0xAA;
    /* Slider LED buffer is 31 LEDs * 3 bytes = 93 bytes; zero remaining 3 bytes. */
    memcpy(led_buffer + 2, rgb, 93);
    led_buffer[95] = 0;
    led_buffer[96] = 0;
    led_buffer[97] = 0;
    led_buffer[98] = 0xDD;
    led_buffer[99] = 0xDD;

    AcquireSRWLockExclusive(&serial_write_lock);
    if (serial_port != INVALID_HANDLE_VALUE) {
        WriteFile(
                serial_port,
                led_buffer,
                sizeof(led_buffer),
                &bytes_written,
                NULL);
    }
    ReleaseSRWLockExclusive(&serial_write_lock);
}
