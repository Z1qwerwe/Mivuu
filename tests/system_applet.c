#include "../resident/system_applet.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(SYSTEM_APPLET_ARGS == 768);
    const uint32_t transient[] = {0xC8A0CFF0u, 0xE0A0CC08u, 0xC8A0CC02u};
    for (unsigned i=0; i<3; ++i) {
        for (unsigned retry=0; retry<SYSTEM_RETRIES; ++retry)
            assert(retrySystemApplet(transient[i],retry));
        assert(!retrySystemApplet(transient[i],SYSTEM_RETRIES));
    }
    assert(!retrySystemApplet(0,0) && !retrySystemApplet(0xffffffffu,0));

    AppletWait wait={0};
    // An applet may stay foreground indefinitely, even if a query fails.
    for (int i=0; i<10000; ++i)
        assert(!systemAppletReturned(&wait,false,i%2,i%3));
    for (int i=0; i<3; ++i) assert(!systemAppletReturned(&wait,true,false,false));
    assert(!systemAppletReturned(&wait,false,true,false));
    for (int i=0; i<3; ++i) assert(!systemAppletReturned(&wait,true,false,false));
    assert(systemAppletReturned(&wait,true,false,false));
    wait=(AppletWait){0};
    for (int i=0; i<40; ++i) assert(!systemAppletReturned(&wait,true,true,true));
    for (int i=0; i<23; ++i) assert(!systemAppletReturned(&wait,true,true,false));
    assert(systemAppletReturned(&wait,true,true,false));
    wait=(AppletWait){0};
    for (int i=0; i<23; ++i) assert(!systemAppletReturned(&wait,true,false,true));
    assert(systemAppletReturned(&wait,true,false,true));
    puts("Applet retry bounds, active foreground and missed wake recovery passed");
}
