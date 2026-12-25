/* cc -std=c99 -O2 -Wall -Wextra -Werror -Ifirmware/src tests/lab_test.c firmware/src/lab.c -lm -o lab-test */
#include "lab.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    detector_t d = {0};
    detector_reading_t *r = &d.output;
    *r = (detector_reading_t){.online=true, .quality=90, .calibrated=true, .threshold=38};
    spectrum_t s = {0};
    uint64_t now = UINT32_MAX - 1100ULL;
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        d.slow[i] = 1.f;
        d.fast[i] = 1.02f;
    }
    lab_sample(&s, &d, now);
    assert(s.count == 1 && s.samples[0].value == 0 && s.fingerprint[0] == 100);
    for (unsigned i = 0; i < 12; ++i) d.fast[i] = .98f;
    for (unsigned i = 0; i < 48; ++i) lab_sample(&s, &d, now += 50);
    assert(s.count == MICRO_CAPACITY && s.samples[0].value == -200 && s.samples[s.next].at == now - 1550);
    r->gap_reset = true;
    lab_sample(&s, &d, now);
    assert(!s.count);
    r->gap_reset = false;
    stealth_t game = {0};
    r->quality = 50;
    assert(!stealth_start(&game,r,1,now));
    r->quality = 100;
    assert(stealth_start(&game,r,1,now));
    assert(!stealth_start(&game,r,1,now));
    assert(game.threshold == 50);
    now += 5000;
    for (int i = 0; i <= 400; ++i) stealth_tick(&game,r,now+i*50,true);
    now += 20000;
    assert(!game.active && !strcmp(game.phase,"clear") && game.score == 1000);
    assert(stealth_start(&game,r,3,now));
    assert(game.threshold == 26);
    r->activity = 50;
    r->bands[0]=r->bands[1]=50;
    now += 5000;
    for (int i = 0; i < 12; ++i) stealth_tick(&game,r,now+=50,true);
    assert(game.active); /* two bands alone do not catch the player */
    r->bands[2]=50;
    for (int i = 0; i < 3; ++i) stealth_tick(&game,r,now+=50,true);
    assert(game.active);
    stealth_tick(&game,r,now+=50,true);
    assert(!game.active && !strcmp(game.phase,"detected") && !game.score);
    assert(stealth_start(&game,r,2,now));
    stealth_tick(&game,r,now+=5400,true);
    assert(!strcmp(game.phase,"signal") && !game.active);
    assert(stealth_start(&game,r,2,now));
    r->online=false;
    stealth_tick(&game,r,now+=50,false);
    assert(!strcmp(game.phase,"signal") && !game.active);
    puts("Signal Lab and stealth tests passed");
}
