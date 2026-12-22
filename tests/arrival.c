// No external network activity. Block open_net and use simulated keyboard events.
#define AIR_PORT 49360
#include "../Air.c"
#include <assert.h>
#include <stdio.h>
int main(void){
    unsigned char key[32]={4};
    assert(air_pair(key,32));
    for(int pc=1;pc<=3;pc++){
        air_reset();retryAfter=UINT64_MAX;
        assert(air_poll(pc,pc).target==0);
        assert(air_poll(pc,0).target==0);
        assert(air_poll(pc,-1).target==0);
        assert(air_poll(pc,pc).target==pc);
        assert(air_poll(pc,pc).target==0);
        assert(air_poll(pc,-2).target==0);
        assert(air_delay()>=1000);
    }
    puts("Immediate local handoff for all three PCs, no startup write or duplicate");
}
