#include <assert.h>
#include <stdio.h>
#include "../resident/session.h"
#include "../resident/handoff.h"

int main(void)
{
    Title a = {0x000400000f930000ULL,1}, b = {0x000400000fb1a000ULL,1};
    Session s = {0};
    assert(selectTitle(&s,(Title){0}) == NO_ACTION);
    assert(selectTitle(&s,a) == START_TITLE);
    s.paused = a;
    assert(selectTitle(&s,a) == RESUME_TITLE);
    assert(selectTitle(&s,b) == CONFIRM_SWITCH);
    assert(selectTitle(&s,a) == NO_ACTION && sameTitle(s.next,b));
    assert(decide(&s,false,a) == NO_ACTION && sameTitle(s.paused,a) && !s.next.id);
    assert(decide(&s,true,a) == NO_ACTION);
    assert(selectTitle(&s,b) == CONFIRM_SWITCH);
    assert(decide(&s,true,b) == NO_ACTION);
    assert(selectTitle(&s,b) == CONFIRM_SWITCH);
    assert(decide(&s,true,(Title){0}) == NO_ACTION);
    assert(selectTitle(&s,b) == CONFIRM_SWITCH);
    assert(decide(&s,true,a) == CLOSE_TITLE && sameTitle(s.next,b));
    assert(decide(&s,true,a) == NO_ACTION);
    assert(selectTitle(&s,(Title){a.id,2}) == CONFIRM_SWITCH);
    HomeDisplay d = {.masked=true};
    assert(!readyToReveal(&d,false,false));
    d.submitted=true;
    assert(!readyToReveal(&d,true,false));
    assert(!readyToReveal(&d,false,true));
    assert(readyToReveal(&d,false,false));
    d.waits=0;
    for (int i=0;i<3;i++) assert(!readyToReveal(&d,true,true));
    assert(readyToReveal(&d,true,true));
    d=(HomeDisplay){.holding=true};
    assert(!readyToReveal(&d,false,false));
    d.submitted=true;
    for (unsigned i=0;i<10;i++) {
        assert(!readyToReveal(&d,false,true));
        assert(!readyToReveal(&d,true,false));
    }
    assert(readyToReveal(&d,false,false));
    for (unsigned state=0;state<256;state++) {
        assert(staleClose(state,true,true,true)==(state==2 || state==3));
        assert(!staleClose(state,false,true,true));
        assert(!staleClose(state,true,false,true));
        assert(!staleClose(state,true,true,false));
    }
    puts("Resident selection, confirmation, display and exit checks passed");
}
