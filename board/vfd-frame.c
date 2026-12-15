#include <windows.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "board/vfd-frame.h"

static HRESULT vfd_frame_encode_byte(struct iobuf *dest, uint8_t byte);

bool vfd_frame_sync(struct const_iobuf *src)
{
    return src->bytes[src->pos] == VFD_SYNC_BYTE
        || src->bytes[src->pos] == VFD_SYNC_BYTE2;
}

HRESULT vfd_frame_encode(struct iobuf *dest, const void *ptr, size_t nbytes)
{
    const uint8_t *src;
    size_t i;
    HRESULT hr;

    assert(dest != NULL);
    assert(ptr != NULL);

    src = ptr;
    hr = S_OK;

    if (dest->pos >= dest->nbytes) {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    for (i = 1; i < nbytes; i++) {
        hr = vfd_frame_encode_byte(dest, src[i]);

        if (FAILED(hr)) {
            return hr;
        }
    }

    return hr;
}

static HRESULT vfd_frame_encode_byte(struct iobuf *dest, uint8_t byte)
{
    if (dest->pos + 1 > dest->nbytes) {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    dest->bytes[dest->pos++] = byte;

    return S_OK;
}
