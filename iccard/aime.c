#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "iccard/aime.h"
#include "iccard/mifare.h"

#include "util/dprintf.h"

#define AC_STATE_SIZE 22
#define AC_TAG1 21
#define AC_TAG2 22

// Maybe SEGA's self-invented transformation algo for AiMe serial validation
static void aimecrypto_state_init(int8_t *state, const int8_t *key);
static uint32_t aimecrypto_state_value(const int8_t *state);
static void aimecrypto_state_next(int8_t *state);
static void aimecrypto_xform(const int8_t *key, const int8_t *in_buf, int8_t *out_buf);

// The state is a deterministic pseudorandom sequence generator, implemented
// by manipulating permutations of sequence of 1 thru 22
// The algo is pretty wild, but works. Not gonna try to understand it...
static void aimecrypto_state_init(int8_t *state, const int8_t *key) {
    int i;
    int8_t c;
    int8_t temp[AC_STATE_SIZE];

    for (i = 0; i < AC_STATE_SIZE; i++) {
        state[i] = i+1;
    }

    for (i = 0; key[i] >= 0; i++){
        aimecrypto_state_next(state);
        c = key[i] + 1;
        memmove(temp, state+c, AC_STATE_SIZE-c-1);
        memmove(temp+AC_STATE_SIZE-c-1, state, c);
        memmove(state, temp, AC_STATE_SIZE-1);
    }
}


static uint32_t aimecrypto_state_value(const int8_t *state) {
    int8_t v = state[0];
    if (v > AC_TAG1) {
        v = AC_TAG1;
    }
    return state[v];
}

static void aimecrypto_state_next(int8_t *state) {
    int a, b, i, v;
    int8_t temp[AC_STATE_SIZE];

    for (i = 0; state[i] != AC_TAG1 && i < AC_STATE_SIZE-1; i++);
    if (i == AC_STATE_SIZE-1) {
        for (; i > 1; i--) {
            state[i] = state[i-1];
        }
        state[1] = AC_TAG1;
    } else {
        state[i] = state[i+1];
        state[i+1] = AC_TAG1;
    }

    for (i = 0; state[i] != AC_TAG2 && i < AC_STATE_SIZE-1; i++);
    if (i == AC_STATE_SIZE-1) {
        for(; i > 2; i--) {
            state[i] = state[i-1];
        }
        state[2] = AC_TAG2;
    } else {
        state[i] = state[i+1];
        state[i+1] = AC_TAG2;
        if (i == AC_STATE_SIZE-2) {
            for (; i > 0; i--) {
                state[i+1] = state[i];
            }
            state[1] = AC_TAG2;
        } else {
            state[i+1] = state[i+2];
            state[i+2] = AC_TAG2;
        }
    }

    v = 0;
    for(i = 0; i < AC_STATE_SIZE; i++) {
        if (state[i] >= AC_TAG1) {
            v = (v << 8) | i;
        }
    }
    a = v >> 8;
    b = v & 0xff;

    if (AC_STATE_SIZE-b-1 > 0) {
        memmove(temp, state+b+1, AC_STATE_SIZE-b-1);
    }
    temp[AC_STATE_SIZE-b-1] = state[a];
    if (b-a-1 > 0) {
        memmove(temp+AC_STATE_SIZE-b, state+a+1, b-a-1);
    }
    temp[AC_STATE_SIZE-a-1] = state[b];
    if(a > 0) {
        memmove(temp+AC_STATE_SIZE-a, state, a);
    }
    memmove(state, temp, AC_STATE_SIZE);

    v = state[AC_STATE_SIZE-1];
    if (v > AC_TAG1) {
        v = AC_TAG1;
    }
    memmove(temp, state+v, AC_STATE_SIZE-v-1);
    memmove(temp+AC_STATE_SIZE-v-1, state, v);
    memmove(state, temp, AC_STATE_SIZE-1);

    if (aimecrypto_state_value(state) >= AC_TAG1) {
        aimecrypto_state_next(state);
    }
}

static void aimecrypto_xform(const int8_t *key, const int8_t *in_buf, int8_t *out_buf) {
    int8_t state[AC_STATE_SIZE];
    int i, v;

    aimecrypto_state_init(state, key);
    for (i = 0; in_buf[i] >= 0; i++) {
        aimecrypto_state_next(state);
        v = aimecrypto_state_value(state);
        out_buf[i] = (in_buf[i] - v + 30) % 10;
    }
    out_buf[i] = -1;
}

HRESULT aime_card_populate(
        struct mifare *mifare,
        const uint8_t *luid,
        size_t nbytes)
{
    uint8_t b;
    int i;

    assert(mifare != NULL);
    assert(luid != NULL);

    memset(mifare, 0, sizeof(*mifare));

    if (nbytes != 10) {
        dprintf("AiMe IC: LUID must be 10 bytes\n");

        return E_INVALIDARG;
    }

    for (i = 0 ; i < 10 ; i++) {
        b = luid[i];

        if ((b & 0xF0) > 0x90 || (b & 0x0F) > 0x09) {
            dprintf("AiMe IC: LUID must be binary-coded decimal\n");
            return E_INVALIDARG;
        }

        mifare->sectors[0].blocks[2].bytes[6 + i] = b;
    }

    if (memcmp(luid, "\x01\x03", 2) == 0) {
        // Sega AiMe
        // Warning: not all LUIDs under this prefix are valid. The algo will
        // only produce valid data if the access code is from an actual card
        // Made-up access codes may still be rejected by the reader
        int8_t aime_acc[20];
        int8_t aimecrypto_key[8], aimecrypto_ctext[9], aimecrypto_ptext[9];
        int aime_serial;

        // Aime algorithm operates by digits, not bytes, so unpack first...
        for (i = 0; i < 10; i++) {
            aime_acc[i*2+0] = luid[i] >> 4;
            aime_acc[i*2+1] = luid[i] & 0xf;
        }
        memcpy(aimecrypto_key, aime_acc+13, 7);
        aimecrypto_key[7] = -1;
        memcpy(aimecrypto_ctext, aime_acc+5, 8);
        aimecrypto_ctext[8] = -1;

        aimecrypto_xform(aimecrypto_key, aimecrypto_ctext, aimecrypto_ptext);

        aime_serial = 0;
        for (i = 0; i < 8; i++) {
            aime_serial = aime_serial * 10 + aimecrypto_ptext[i];
        }
        mifare->sectors[0].blocks[1].bytes[12] = (aime_serial >> 24) & 0xff;
        mifare->sectors[0].blocks[1].bytes[13] = (aime_serial >> 16) & 0xff;
        mifare->sectors[0].blocks[1].bytes[14] = (aime_serial >> 8)  & 0xff;
        mifare->sectors[0].blocks[1].bytes[15] = (aime_serial >> 0)  & 0xff;
    } else {
        // Other prefixes may have different validation rules, or no validation
        // at all. E.g., banapass has very different block format
        dprintf("AiMe IC: WARNING: Card type not yet implemented!\n");
    }

    return S_OK;
}
