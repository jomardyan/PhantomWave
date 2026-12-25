#pragma once

#include <stdint.h>
#include <stdbool.h>

// One second between dashboard reads. Share a result across simultaneous clients.
#define CPU_REFRESH_US 750000u
#define CPU_MAX_GAP_US 6000000u
#define CPU_MAX_ROWS 40
#define CPU_MAX_CORES 2
#define CPU_TOP 6

typedef struct {
    uint32_t id, ticks;
    int8_t idle_core; // -1 for an ordinary task
} cpu_row_t;

typedef struct {
    uint32_t id;
    uint16_t permille;
} cpu_rank_t;

typedef struct {
    uint64_t at;
    unsigned count, ranked, window_ms;
    cpu_row_t previous[CPU_MAX_ROWS];
    int load[CPU_MAX_CORES]; // busy time in thousandths, -1 if unavailable
    cpu_rank_t top[CPU_TOP];
} cpu_meter_t;

void cpu_update(cpu_meter_t *m, uint64_t now_us, const cpu_row_t *rows, unsigned count);
