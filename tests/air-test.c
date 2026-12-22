#include "../Air.c"
#include <assert.h>
#include <stdio.h>
int air_keyboard(void){return 0;}
static void steady(State *s,int k,uint64_t t) {
    observe(s,k,t);
    observe(s,k,t+400);
}
int main(void){
    unsigned char key[32]={1};assert(air_pair(key,32));
    for(int src=1;src<=3;src++)for(int dst=1;dst<=3;dst++){
        if(src==dst)continue;
        State old={.local=src},next={.local=dst},other={.local=6-src-dst};
        steady(&old,src,100);steady(&next,0,100);steady(&other,0,100);
        assert(!old.offered && !next.detached && !old.joined);
        observe(&old,-1,600);steady(&old,src,1000);assert(!old.detached && !old.joined);
        steady(&next,dst,2000);assert(next.offered);
        Packet a,b,c;
        assert(!handle_packet(&old,&next.claim,11,2500,&a) && a.kind==ASK);
        State slow=old;
        assert(!handle_packet(&next,&a,12,2501,&b) && b.kind==CONFIRM);
        assert(handle_packet(&slow,&b,11,2502,&c)==dst && c.kind==RECEIPT);
        assert(!handle_packet(&slow,&b,11,2503,&c));
        assert(!handle_packet(&slow,&next.claim,11,2504,&a) && !a.kind);
        assert(!handle_packet(&other,&next.claim,11,2500,&a) && !a.kind);
        steady(&old,0,3000); assert(old.detached);
        Packet bad=next.claim;bad.tag[0]^=1;
        assert(!handle_packet(&old,&bad,11,3800,&a) && !a.kind);
        assert(!handle_packet(&old,&next.claim,11,3900,&a) && a.kind==ASK);
        assert(!handle_packet(&next,&a,12,4400,&b) && b.kind==CONFIRM);
        assert(!handle_packet(&old,&b,99,4500,&c));
        assert(!handle_packet(&old,&b,11,30000,&c));
        assert(handle_packet(&old,&b,11,5000,&c)==dst);
        assert(!handle_packet(&old,&b,11,5100,&c));
        steady(&next,0,6000);assert(!handle_packet(&next,&a,12,7000,&c) && !c.kind);
        printf("PC %d -> PC %d OK\n",src,dst);
    }
}
