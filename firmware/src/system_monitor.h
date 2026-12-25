#pragma once
#include <stddef.h>
#include <stdint.h>

// Uses static scratch space on the serialized HTTP server task.
size_t system_monitor_json(char *buf, size_t capacity, uint32_t session);
