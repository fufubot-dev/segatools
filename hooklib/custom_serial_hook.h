#pragma once

#include <windows.h>
#include <stdbool.h>

struct serial_config {
    bool enable;
    // Specify one or more passthrough port numbers. Split by space.
    char passthrough[255];
};

// Save the opening handles that won't be hooked.
extern HANDLE passthrough_handles[1024];
extern int passthrough_handles_size;

void custom_serial_hook_init(const struct serial_config *cfg);
void custom_serial_track_handle_a(const char *filename, HANDLE fd);
void custom_serial_track_handle_w(const wchar_t *filename, HANDLE fd);
void custom_serial_untrack_handle(HANDLE fd);