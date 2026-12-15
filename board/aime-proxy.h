#pragma once

#include <windows.h>
#include "board/aime-dll.h"

HRESULT aime_proxy_init(const struct aime_dll_config *cfg, HINSTANCE self);
