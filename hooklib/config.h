#pragma once

#include <stddef.h>

#include "hooklib/custom_serial_hook.h"
#include "hooklib/dvd.h"
#include "hooklib/touch.h"

void serial_config_load(struct serial_config *cfg, const wchar_t *filename);
void dvd_config_load(struct dvd_config *cfg, const wchar_t *filename);
void touch_config_load(struct touch_config *cfg, const wchar_t *filename);
