/*
 * Pipe implementation for chuniio (\\.\pipe\chuni_led)
 * Credits: somewhatlurker, skogaby
 */

#pragma once

#include <windows.h>

#include "chuniio/leddata.h"

HRESULT led_pipe_init(void);
void led_pipe_update(const struct _chuni_led_data_buf_t *data);
