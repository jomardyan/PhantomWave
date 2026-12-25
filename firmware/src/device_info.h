#pragma once

#include <stddef.h>

// Call serially from the HTTP server task. Writes a NUL-terminated list of
// JSON fields without braces or trailing comma. Returns length excluding NUL,
// or -1 on failure. The first call initializes the board metadata cache.
int device_info_json(char *buf, size_t capacity);
