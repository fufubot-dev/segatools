#pragma once
#include <windows.h>

volatile void *ipc_open_mapping(DWORD size, const char *name);
void ipc_close_mapping(volatile void *mapped);
