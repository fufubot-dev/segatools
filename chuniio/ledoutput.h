/*
 * LED output functions (ported from tendokyu/dniel97 segatools)
 * Credits: somewhatlurker, skogaby
 */

#pragma once

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>

#include "chuniio/config.h"

HRESULT led_output_init(struct chuni_io_config *const cfg);
void led_output_update(uint8_t board, const uint8_t *rgb);
