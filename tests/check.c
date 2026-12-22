#include "../Mac/Display.c"
#include <stdio.h>
#include <assert.h>
int main(int argc,char **argv) {
    (void)argv;
    assert(g95_switch(-1)==INVALID_PC && g95_switch(0)==INVALID_PC && g95_switch(4)==INVALID_PC);
    // A pending switch makes a status read return before it touches the link.
    g95_hurry(); assert(get_input((Link)0)==NO_REPLY);
    assert(g95_switch(0)==INVALID_PC && !atomic_load(&urgent));
    assert(g95nc(0x4c2d,0x73d0) && g95nc(0x4c2d,0x7476));
    assert(!g95nc(0x4c2d,0x73d3) && !g95nc(0xabcd,0x73d0));
    assert(pc_for(1)==3 && pc_for(0x11)==0 && pc_for(-1)==0);
    uint8_t buf[7]={0}, expected[]={0,0x12,0x0f,0x32};
    assert(!packet_for(4,buf));
    assert(packet_for(0,buf)==5 && !memcmp(buf,(uint8_t[]){0x51,0x82,1,0x60,0xdc},5));
    for(int pc=1;pc<=3;pc++) {
        assert(packet_for(pc,buf)==7 && buf[0]==0x51 && buf[1]==0x84 && buf[2]==3 &&
          buf[3]==0x60 && buf[4]==0 && buf[5]==expected[pc] && !checksum(buf,7,0x6e));
        assert(pc_for(buf[5])==pc);
    }
    uint8_t r[]={0x6e,0x88,2,0,0x60,0,0,0x32,0,0x12,0xf4};
    assert(parse_input(r)==0x12);
    for(int i=0;i<11;i++){ r[i]^=1; assert(parse_input(r)==NO_REPLY); r[i]^=1; }
    puts("Offline packet and identity checks passed");
    if(argc>1) {
        int code=g95_read();
        printf("G95NC read-only: 0x%02x, PC %d\n",code,pc_for(code));
        return code<0;
    }
}
