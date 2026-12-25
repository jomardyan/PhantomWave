#include "cpu_meter.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    cpu_meter_t m = {0};
    cpu_row_t s[10] = {{10, UINT32_MAX-90000, 0},{11,300,1}};
    for (unsigned i=2;i<10;i++) s[i]=(cpu_row_t){i,100,-1};
    cpu_update(&m, 1000000, s, 10);
    assert(!m.window_ms && m.load[0] == -1 && m.load[1] == -1);
    cpu_update(&m, 1100000, s, 10);
    assert(m.at == 1000000);
    s[0].ticks += 875000;
    s[1].ticks += 750000;
    for (unsigned i=2;i<10;i++) s[i].ticks+=i*5000;
    cpu_update(&m, 2000000, s, 10);
    assert(m.load[0]==125 && m.load[1]==250 && m.window_ms==1000);
    assert(m.ranked==6 && m.top[0].id==9 && m.top[0].permille==45 && m.top[5].id==4);
    s[9].id=77; // Reused task slot must not inherit the previous counter.
    s[9].ticks+=7000;
    s[0].ticks+=1000001;
    s[1].ticks+=2000000;
    cpu_update(&m, 3000000, s, 10);
    assert(m.load[0]==0 && m.load[1]==-1 && !m.ranked);
    cpu_update(&m, 10000000, s, 10);
    assert(!m.window_ms && m.load[0]==-1 && m.load[1]==-1);
    cpu_update(&m, 11000000, NULL, 0);
    assert(m.count==0 && !m.window_ms);
    cpu_update(&m, 12000000, s, CPU_MAX_ROWS+1);
    assert(m.count==0);
    cpu_update(&m, 13000000, s, 1);
    cpu_update(&m, 14000000, s, 1);
    assert(m.load[0]==1000 && m.load[1]==-1);
    puts("CPU meter tests passed");
}
