#include "cpu_meter.h"
#include <string.h>

static void insert(cpu_meter_t *m, uint32_t id, unsigned share)
{
    if (!share) return;
    unsigned pos = 0;
    while (pos < m->ranked && m->top[pos].permille >= share) pos++;
    if (pos == CPU_TOP) return;
    if (m->ranked < CPU_TOP) m->ranked++;
    for (unsigned j = m->ranked - 1; j > pos; --j) m->top[j] = m->top[j - 1];
    m->top[pos] = (cpu_rank_t){id, share};
}

void cpu_update(cpu_meter_t *m, uint64_t now_us, const cpu_row_t *rows, unsigned count)
{
    uint64_t elapsed = now_us - m->at;
    if (m->at && elapsed < CPU_REFRESH_US) return;
    m->window_ms = m->ranked = 0;
    for (unsigned i = 0; i < CPU_MAX_CORES; ++i) m->load[i] = -1;
    if (!rows || count > CPU_MAX_ROWS) count = 0;
    if (count && m->count && elapsed >= CPU_REFRESH_US && elapsed <= CPU_MAX_GAP_US) {
        m->window_ms = (unsigned)((elapsed + 500) / 1000);
        for (unsigned i = 0; i < count; ++i) {
            const cpu_row_t *r = &rows[i];
            for (unsigned j = 0; j < m->count; ++j) {
                const cpu_row_t *p = &m->previous[j];
                if (r->id != p->id || r->idle_core != p->idle_core) continue;
                // Low 32 bits of the IDF microsecond counter wrap safely over
                // this short window, including on builds with 64-bit stats.
                uint32_t delta = r->ticks - p->ticks;
                if (delta > elapsed + 20000) break;
                unsigned share = (unsigned)(((uint64_t)delta * 1000 + elapsed / 2) / elapsed);
                if (share > 1000) share = 1000;
                if (r->idle_core < 0) insert(m, r->id, share);
                else if (r->idle_core < CPU_MAX_CORES) m->load[r->idle_core] = 1000 - share;
                break;
            }
        }
    }
    if (count) memcpy(m->previous, rows, count * sizeof(*rows));
    m->count = count;
    m->at = now_us;
}
