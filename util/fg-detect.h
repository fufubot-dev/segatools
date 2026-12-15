#pragma once

#include <stdbool.h>

void fgdet_init(const wchar_t *wnd_title, bool wnd_partial_match);
bool fgdet_in_foreground(void);
void fgdet_poll(void);
