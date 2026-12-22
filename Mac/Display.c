#include "Display.h"
#include <IOKit/IOKitLib.h>
#include <string.h>
#include <unistd.h>

static bool valid_edid(const uint8_t *e) {
    const uint8_t head[] = {0,255,255,255,255,255,255,0};
    uint8_t sum=0;
    for(int i=0;i<128;i++) sum+=e[i];
    return !sum && !memcmp(e,head,8);
}
static int identify(const uint8_t *e) {
    if(!valid_edid(e)) return 0;
    uint16_t vendor = e[8]*256+e[9], model=e[10]+e[11]*256;
    if(g95nc(vendor,model)) return 1;
    if(vendor==0x4c2d && (model==0x73d3 || model==0x741e ||
        model==0x747a || model==0x747d)) return SPLIT_MODE;
    return 0;
}
static uint8_t checksum(const uint8_t *p, size_t n, uint8_t seed) {
    while(n--) seed^=*p++;
    return seed;
}
static int parse_input(const uint8_t *r) {
    if(r[0]!=0x6e || r[1]!=0x88 || r[2]!=2 || r[3]!=0 || r[4]!=0x60 ||
        checksum(r,11,0x50)) return NO_REPLY;
    return (r[8]<<8) | r[9];
}
static size_t packet_for(int pc, uint8_t *p) {
    if(pc==0) {
        memcpy(p, (uint8_t[]){0x51,0x82,1,0x60},4);
        p[4]=checksum(p,4,0x6e);
        return 5;
    }
    int code=source_for(pc);
    if(code<0) return 0;
    memcpy(p,(uint8_t[]){0x51,0x84,3,0x60,0,(uint8_t)code},6);
    p[6]=checksum(p,6,0x6e);
    return 7;
}

#if defined(__arm64__)
// IOAVService is a private IOKit interface on Apple silicon.
extern CFTypeRef IOAVServiceCreateWithService(CFAllocatorRef,io_service_t) __attribute__((weak_import));
extern IOReturn IOAVServiceReadI2C(CFTypeRef,uint32_t,uint32_t,void*,uint32_t) __attribute__((weak_import));
extern IOReturn IOAVServiceWriteI2C(CFTypeRef,uint32_t,uint32_t,void*,uint32_t) __attribute__((weak_import));
typedef CFTypeRef Link;
static void release_link(Link s) { CFRelease(s); }
static bool read_edid(Link s,uint8_t *e) {
    return IOAVServiceReadI2C(s,0x50,0,e,128)==kIOReturnSuccess && valid_edid(e);
}
static bool exchange(Link s,uint8_t *p,size_t n,uint8_t *response,bool fast) {
    if(IOAVServiceWriteI2C(s,0x37,p[0],p+1,(uint32_t)n-1)) return false;
    if(!response) return true;
    usleep(fast?45000:90000);
    return !IOAVServiceReadI2C(s,0x37,0,response,11);
}
static Link open_link(io_service_t obj) {
    CFTypeRef loc=IORegistryEntryCreateCFProperty(obj,CFSTR("Location"),NULL,0);
    if(!loc) return NULL;
    bool external=CFEqual(loc,CFSTR("External"));
    CFRelease(loc);
    if(!external || !IOAVServiceCreateWithService || !IOAVServiceReadI2C ||
        !IOAVServiceWriteI2C) return NULL;
    return IOAVServiceCreateWithService(NULL,obj);
}
#define SERVICE_CLASS "DCPAVServiceProxy"
#else
#include <IOKit/i2c/IOI2CInterface.h>
typedef IOI2CConnectRef Link;
static void release_link(Link s) { IOI2CInterfaceClose(s,0); }
static bool transaction(Link s, uint8_t address, uint8_t *p, size_t n,
                        uint8_t *reply, size_t count) {
    IOI2CRequest req={0};
    req.sendAddress=address;
    req.sendTransactionType=kIOI2CSimpleTransactionType;
    req.sendBuffer=(vm_address_t)p;
    req.sendBytes=(uint32_t)n;
    if(reply) {
        req.replyAddress=address|1;
        req.replyTransactionType=kIOI2CSimpleTransactionType;
        req.minReplyDelay=address==0x6e ? 90000000 : 0;
        req.replyBuffer=(vm_address_t)reply;
        req.replyBytes=(uint32_t)count;
    }
    return !IOI2CSendRequest(s,0,&req) && !req.result && req.replyBytes==count;
}
static bool read_edid(Link s,uint8_t *e) {
    uint8_t zero=0;
    return transaction(s,0xa0,&zero,1,e,128) && valid_edid(e);
}
static bool exchange(Link s,uint8_t *p,size_t n,uint8_t *response,bool fast) {
    (void)fast;
    return transaction(s,0x6e,p,n,response,response?11:0);
}
static Link open_link(io_service_t obj) {
    Link s=NULL;
    return IOI2CInterfaceOpen(obj,0,&s) ? NULL : s;
}
#define SERVICE_CLASS kIOI2CInterfaceClassName
#endif

static int find_link(Link *result) {
    io_iterator_t it=0;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching(SERVICE_CLASS),&it))
        return NO_DISPLAY;
    int status=NO_DISPLAY;
    io_object_t obj=0;
    while((obj=IOIteratorNext(it))) {
        Link s=open_link(obj);
        IOObjectRelease(obj);
        if(!s) continue;
        uint8_t edid[128]={0};
        if(!read_edid(s,edid)) { usleep(60000); read_edid(s,edid); }
        int id=identify(edid);
        if(id==1) {
            if(*result) {
                release_link(s); release_link(*result); *result=NULL;
                status=AMBIGUOUS; break;
            }
            *result=s; status=0;
        } else {
            if(id==SPLIT_MODE && !*result) status=SPLIT_MODE;
            release_link(s);
        }
    }
    IOObjectRelease(it);
    return status;
}
static int get_input(Link s) {
    uint8_t p[7], response[11];
    size_t n=packet_for(0,p);
    for(int i=0;i<3;i++) {
        if(i)usleep(90000);
        memset(response,0,sizeof response);
        if(exchange(s,p,n,response,i==0) && parse_input(response)>=0)
            return parse_input(response);
    }
    return NO_REPLY;
}
static int send_input(Link s,int pc) {
    uint8_t p[7];
    size_t n=packet_for(pc,p);
    return n && exchange(s,p,n,NULL,false) ? SENT : WRITE_FAILED;
}
// A specific user command already names the destination. Retain the EDID and
// ambiguity checks while avoiding a blocking GetVCP transaction on this path.
int g95_direct(int pc) {
    if(pc<1 || pc>3)return INVALID_PC;
    Link s=NULL;
    int status=find_link(&s);
    if(status)return status;
    int result=send_input(s,pc);
    release_link(s);
    return result;
}
static int run_source(int pc,int local) {
    if(pc<0 || pc>3) return INVALID_PC;
    Link s=NULL;
    int status=find_link(&s);
    if(status) return status;
    int current=get_input(s);
    if(local>0 && local!=pc && pc_for(current)!=local) {
        release_link(s);
        return current;
    }
    if(pc!=0 && pc_for(current)!=pc) {
        usleep(10000);
        current=send_input(s,pc);
    }
    release_link(s);
    return current;
}

// The two Macs use HDMI 2 and DP respectively. Read the physical link ID
// without sending a source-select request.
int g95_local(void) {
    Link s=NULL; uint8_t edid[128]={0};
    if(find_link(&s)) return 0;
    int pc=0;
    if(read_edid(s,edid) && identify(edid)==1)
        pc=(edid[10]+256*edid[11]==0x7476) ? 2 : 1;
    release_link(s);
    return pc;
}

int g95_action(int pc){return run_source(pc,0);}
int g95_follow(int pc,int local){
    if(local<1 || local>3 || pc<1 || pc>3) return INVALID_PC;
    return run_source(pc,local);
}
