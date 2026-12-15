#pragma once

#include <windows.h>

#include <stddef.h>
#include <stdint.h>

/*
    Get the version of the Aime IO API that this DLL supports. This function
    should return a positive 16-bit integer, where the high byte is the major
    version and the low byte is the minor version (as defined by the Semantic
    Versioning standard).

    The latest API version as of this writing is 0x0111.
 */
uint16_t aime_io_get_api_version(void);

/*
    Initialize Aime IO provider DLL. Only called once, before any other
    functions exported from this DLL are called (except for
    aime_io_get_api_version).

    Minimum API version: 0x0100
 */
HRESULT aime_io_init(void);

/*
    Poll for IC cards in the vicinity.

    - unit_no: Always 0 as of the current API version

    Minimum API version: 0x0100
 */
HRESULT aime_io_nfc_poll(uint8_t unit_no);

/*
    Attempt to read out a classic Aime card ID

    - unit_no: Always 0 as of the current API version
    - luid: Pointer to a ten-byte buffer that will receive the ID
    - luid_size: Size of the buffer at *luid. Always 10.

    Returns:

    - S_OK if a classic Aime is present and was read successfully
    - S_FALSE if no classic Aime card is present (*luid will be ignored)
    - Any HRESULT error if an error occured.

    Minimum API version: 0x0100
*/
HRESULT aime_io_nfc_get_aime_id(
        uint8_t unit_no,
        uint8_t *luid,
        size_t luid_size);

/*
    尝试读取Mifare1型的Aime或Bana卡的块1和块2
    用来解决不能刷Bana卡的问题, 因为块1中包含校验数据

    - unit_no: Always 0 as of the current API version
    - block: 指向将接收块数据的32字节缓冲区的指针
    - block_size: *block 处的缓冲区大小, 总是32

    Returns:

    - S_OK 如果卡片存在并且被成功读取
    - S_FALSE 如果不存在卡片 (*luid 将被忽略)
    - Any HRESULT error if an error occured.

    Minimum API version: 0x0101
*/
HRESULT aime_io_nfc_get_mifare_block(
        uint8_t unit_no,
        uint8_t *block,
        size_t block_size);

/*
    Attempt to read out a FeliCa card ID ("IDm"). The following are examples
    of FeliCa cards:

    - Amuse IC (which includes new-style Aime-branded cards, among others)
    - Smartphones with FeliCa NFC capability (uncommon outside Japan)
    - Various Japanese e-cash cards and train passes

    Parameters:

    - unit_no: Always 0 as of the current API version
    - IDm: Output parameter that will receive the card ID

    Returns:

    - S_OK if a FeliCa device is present and was read successfully
    - S_FALSE if no FeliCa device is present (*IDm will be ignored)
    - Any HRESULT error if an error occured.

    Minimum API version: 0x0100
*/
HRESULT aime_io_nfc_get_felica_id(uint8_t unit_no, uint64_t *IDm);

/*
    Attempt to read out a FeliCa card system parameter ("PMm").

    Parameters:

    - unit_no: Always 0 as of the current API version
    - PMm: Output parameter that will receive the card system parameter

    Returns:

    - S_OK if a FeliCa device is present and was read successfully
    - S_FALSE if no FeliCa device is present (*PMm will be ignored)
    - Any HRESULT error if an error occured.

    Minimum API version: 0x0100
*/
HRESULT aime_io_nfc_get_felica_pmm(uint8_t unit_no, uint64_t *PMm);

/*
    Attempt to retrieve an emulated reader firmware version byte.

    Returns:

    - S_OK if an override is available and *version was written
    - S_FALSE if no override is available and the caller should use defaults
    - Any HRESULT error if an error occured.

    Minimum API version: 0x0111
*/
HRESULT aime_io_nfc_get_fw_version(
        uint8_t unit_no,
        uint8_t *version,
        size_t version_size);

/*
    Attempt to retrieve an emulated reader hardware version string.

    Returns:

    - S_OK if an override is available and *version was written
    - S_FALSE if no override is available and the caller should use defaults
    - Any HRESULT error if an error occured.

    Minimum API version: 0x0111
*/
HRESULT aime_io_nfc_get_hw_version(
        uint8_t unit_no,
        char *version,
        size_t version_size);

/*
    Reset NFC reader state.

    Minimum API version: 0x0100 (Custom extension)
 */
HRESULT aime_io_nfc_reset(uint8_t unit_no);

/*
    Change the color and brightness of the card reader's RGB lighting


    - unit_no: Always 0 as of the current API version
    - r, g, b: Primary color intensity, from 0 to 255 inclusive.

    Minimum API version: 0x0100
*/
void aime_io_led_set_color(uint8_t unit_no, uint8_t r, uint8_t g, uint8_t b);

enum {
    VFD_ENC_GB2312 = 0,
    VFD_ENC_BIG5 = 1,
    VFD_ENC_SHIFT_JIS = 2,
    VFD_ENC_KSC5601 = 3,
    VFD_ENC_MAX = 3,
};

struct aime_io_vfd_state {
    uint8_t encoding;
    uint8_t text_speed;
    uint8_t scroll_enabled;
    uint16_t h_scroll;
    uint16_t cursor_x;
    uint8_t cursor_y;
    uint16_t wnd_x0;
    uint8_t wnd_y0;
    uint16_t wnd_x1;
    uint8_t wnd_y1;
    uint8_t rotate;
    uint8_t brightness;
    uint8_t screen_on;
    uint32_t clear_seq;
};

HRESULT aime_io_nfc_radio_on(uint8_t unit_no);
HRESULT aime_io_nfc_radio_off(uint8_t unit_no);
HRESULT aime_io_nfc_to_update_mode(uint8_t unit_no);
HRESULT aime_io_nfc_send_hex_data(
        uint8_t unit_no,
        const uint8_t *payload,
        size_t payload_size,
        uint8_t *status_out);

void aime_io_vfd_set_text(
        const uint8_t *text,
        size_t text_len,
        const struct aime_io_vfd_state *state);

void aime_io_vfd_set_state(const struct aime_io_vfd_state *state);
