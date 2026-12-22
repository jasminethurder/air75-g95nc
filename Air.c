// Pair-private IPv4 broadcasts on the local network. No keyboard events, identifiers
// or key contents are transmitted. The old PC verifies a fresh challenge before DDC.
#include "Air.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
static uint8_t pairKey[32];
static bool paired;
int air_pair(const unsigned char *key,int size) {
    if(!key || size!=32) return 0;
    memcpy(pairKey,key,32); paired=true; return 1;
}
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
typedef SOCKET Net;
#define BAD INVALID_SOCKET
#define close_net closesocket
typedef int AddrSize;
static uint64_t millis(void){ return GetTickCount64(); }
static bool random16(uint8_t *b) {return !BCryptGenRandom(NULL,b,16,BCRYPT_USE_SYSTEM_PREFERRED_RNG);}
static bool mac32(const uint8_t *data,int len,uint8_t *tag){
    BCRYPT_ALG_HANDLE alg=NULL; BCRYPT_HASH_HANDLE hash=NULL;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,BCRYPT_ALG_HANDLE_HMAC_FLAG)) return false;
    bool ok=!BCryptCreateHash(alg,&hash,NULL,0,(PUCHAR)pairKey,32,0) &&
        !BCryptHashData(hash,(PUCHAR)data,(ULONG)len,0) && !BCryptFinishHash(hash,tag,32,0);
    if(hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg,0);
    return ok;
}
#else
#include <CommonCrypto/CommonHMAC.h>
#include <unistd.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <net/if.h>
#include <ifaddrs.h>
#include <sys/socket.h>
#include <time.h>
typedef int Net;
#define BAD (-1)
#define close_net close
typedef socklen_t AddrSize;
static uint64_t millis(void){ return clock_gettime_nsec_np(CLOCK_MONOTONIC)/1000000; }
static bool random16(uint8_t *b){ arc4random_buf(b,16);return true; }
static bool mac32(const uint8_t *data,int len,uint8_t *tag){
    CCHmac(kCCHmacAlgSHA256,pairKey,sizeof(pairKey),data,(size_t)len,tag);
    return true;
}
#endif

#ifndef AIR_PORT
#define AIR_PORT 49357
#endif
enum { PORT=AIR_PORT, ANNOUNCE=1, ASK=2, CONFIRM=3, RECEIPT=4, WINDOW=15000 };
typedef struct {
    uint8_t magic[4],kind,pc,session[16],nonce[16],tag[32];
} Packet;
_Static_assert(sizeof(Packet)==70,"Wire size");
typedef struct {
    int local,stable;
    bool ready,offered,localTried;
    uint64_t joined,detached,lastSend,peerSeen;
    Packet claim,challenge;
    uint32_t peer;
    uint8_t accepted[16];
    bool confirmed;
} State;
static State state;
static Net fd=BAD;
static uint64_t retryAfter;
static bool seal(Packet *p) {
    memcpy(p->magic,"G9A1",4);
    return mac32((const uint8_t*)p,38,p->tag);
}
static bool valid(const Packet *p) {
    if(memcmp(p->magic,"G9A1",4) || p->pc<1 || p->pc>3 ||
       p->kind<ANNOUNCE || p->kind>RECEIPT) return false;
    uint8_t tag[32]; unsigned mismatch=0;
    if(!mac32((const uint8_t*)p,38,tag)) return false;
    for(int i=0;i<32;i++) mismatch|=tag[i]^p->tag[i];
    return mismatch==0;
}
static bool within(uint64_t now,uint64_t then) {
    return then && now>=then && now-then<=WINDOW;
}
// OS notifications are debounced by the platform before the sample arrives.
// An initial snapshot or failed query must never initiate a switch.
static void observe(State *s,int keyboard,uint64_t now) {
    if(keyboard<0 || (s->ready && s->stable==keyboard))return;
    int old=s->stable;
    s->stable=keyboard;
    if(!s->ready){s->ready=true;return;}
    s->offered=false;s->confirmed=false;s->joined=0;s->detached=0;
    s->peer=0; s->localTried=false;
    if(!keyboard && old>0) s->detached=now;
    if(keyboard && !old && s->local) {
        s->claim=(Packet){.kind=ANNOUNCE,.pc=(uint8_t)s->local};
        s->joined=now;s->lastSend=0;
        s->offered=random16(s->claim.session) && seal(&s->claim);
    }
}
static Net open_net(void) {
    Net sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(sock==BAD) return BAD;
    int yes=1,ttl=1;
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;addr.sin_port=htons(PORT);addr.sin_addr.s_addr=htonl(INADDR_ANY);
#ifdef _WIN32
    u_long mode=1;
    bool ready=!ioctlsocket(sock,FIONBIO,&mode);
#else
    bool ready=fcntl(sock,F_SETFL,O_NONBLOCK)==0;
#endif
    if(ready && !setsockopt(sock,SOL_SOCKET,SO_BROADCAST,(const char*)&yes,sizeof yes)
       && !setsockopt(sock,IPPROTO_IP,IP_TTL,(const char*)&ttl,sizeof ttl)
       && !bind(sock,(struct sockaddr*)&addr,sizeof addr)) return sock;
    close_net(sock);return BAD;
}
static void deliver(Net sock,const Packet *p,uint32_t host) {
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;addr.sin_port=htons(PORT);addr.sin_addr.s_addr=host;
    sendto(sock,(const char*)p,sizeof(*p),0,(struct sockaddr*)&addr,sizeof addr);
}
static void broadcast(Net sock,const Packet *p){
#ifdef _WIN32
    deliver(sock,p,INADDR_BROADCAST);
#else
    struct ifaddrs *all=NULL;
    if(getifaddrs(&all))return;
    for(struct ifaddrs *i=all;i;i=i->ifa_next) {
        if(!i->ifa_broadaddr || i->ifa_broadaddr->sa_family!=AF_INET ||
           !(i->ifa_flags&IFF_UP) || !(i->ifa_flags&IFF_BROADCAST) ||
           (i->ifa_flags&(IFF_LOOPBACK|IFF_POINTOPOINT))) continue;
        uint32_t dest=((struct sockaddr_in*)i->ifa_broadaddr)->sin_addr.s_addr;
        if(dest) deliver(sock,p,dest);
    }
    freeifaddrs(all);
#endif
}
// A new authenticated attachment is stronger evidence than a delayed BLE
// disconnect. The source also checks the monitor is showing its own port.
static int handle_packet(State *s,const Packet *p,uint32_t host,uint64_t now,Packet *reply) {
    *reply=(Packet){0};
    if(!s->ready || !s->local || !valid(p))return 0;
    if(p->pc==s->local) {
        if(!s->stable || !s->offered || !within(now,s->joined) ||
           memcmp(s->claim.session,p->session,16))return 0;
        if(p->kind==ASK) {
            *reply=*p;reply->kind=CONFIRM;
            if(!seal(reply)) reply->kind=0;
            else s->peerSeen=now;
        } else if(p->kind==RECEIPT) {
            s->confirmed=true;s->peerSeen=now;
        }
        return 0;
    }
    if(!s->stable && !within(now,s->detached))return 0;
    if(!memcmp(s->accepted,p->session,16))return 0;
    if(p->kind==ANNOUNCE) {
        if(!s->peer || s->peer!=host || memcmp(s->challenge.session,p->session,16)) {
            s->peer=0;
            s->challenge=*p;s->challenge.kind=ASK;
            if(!random16(s->challenge.nonce) || !seal(&s->challenge))return 0;
            s->peer=host;
        }
        *reply=s->challenge;
    } else if(p->kind==CONFIRM && s->peer && host==s->peer && s->challenge.pc==p->pc &&
               !memcmp(s->challenge.session,p->session,16) && !memcmp(s->challenge.nonce,p->nonce,16)) {
        memcpy(s->accepted,p->session,16);
        s->peerSeen=now;s->offered=false;s->localTried=true;s->peer=0;
        *reply=*p;reply->kind=RECEIPT;
        if(!seal(reply))reply->kind=0;
        return p->pc;
    }
    return 0;
}
void air_reset(void) {
    if(fd!=BAD) close_net(fd);
    fd=BAD;retryAfter=0;state=(State){0};
}
intptr_t air_socket(void) {return (intptr_t)fd;}
intptr_t air_detach(void) {Net saved=fd;fd=BAD;return (intptr_t)saved;}
static int lastKeyboard=-1;
static int backoff(uint64_t age) {return age<500 ? 120 : age<1900 ? 360 : 1100;}
int air_delay(void) {
    uint64_t now=millis();
    if(!paired)return 30000;
    if(state.offered && within(now,state.joined)) {
        if(!state.localTried && now-state.joined>=500)return 1;
        if(fd!=BAD && !state.confirmed && now-state.joined<5500) {
            int ms=backoff(now-state.joined)-(int)(now-state.lastSend);
            if(!state.localTried && ms>500-(int)(now-state.joined))ms=500-(int)(now-state.joined);
            return ms<1?1:ms;
        }
        if(!state.localTried)return 500-(int)(now-state.joined);
    }
    if(fd==BAD)return 5000;
    if(within(now,state.peerSeen))return 1+WINDOW-(int)(now-state.peerSeen);
    return 30000;
}
AirResult air_poll(int local,int sample){
    if(sample!=-2)lastKeyboard=sample;
    int keyboard=lastKeyboard;
    if(!paired)return (AirResult){keyboard,-1,local,0};
    uint64_t now=millis();
    if(local>=1 && local<=3)state.local=local;
    else if(!state.local && keyboard>=1 && keyboard<=3)state.local=keyboard;
    if(sample!=-2) {
        observe(&state,keyboard,now);
    }
    if(fd==BAD && now>=retryAfter){fd=open_net();retryAfter=now+5000;}
    int target=0;
    if(fd!=BAD){
        if(state.offered && !state.confirmed && now-state.joined<5500 &&
           (!state.lastSend || now-state.lastSend>=(uint64_t)backoff(now-state.joined))) {
            broadcast(fd,&state.claim);state.lastSend=now;
        }
        for(int i=0;i<16;i++){
            uint8_t bytes[sizeof(Packet)+1];
            struct sockaddr_in from={0};AddrSize n=sizeof from;
            int len=(int)recvfrom(fd,(char*)bytes,sizeof bytes,0,(struct sockaddr*)&from,&n);
            if(len<0) break;
            if(len!=(int)sizeof(Packet) || from.sin_port!=htons(PORT))continue;
            Packet p,reply;
            memcpy(&p,bytes,sizeof p);
            int t=handle_packet(&state,&p,from.sin_addr.s_addr,now,&reply);
            if(reply.kind)deliver(fd,&reply,from.sin_addr.s_addr);
            if(t)target=t;
        }
    }
    // A few monitors allow DDC through an inactive link. Try that route too
    // if the display still reports another input after the handoff.
    if(!target && state.stable && within(now,state.joined)
       && !state.localTried && now-state.joined>=500) {
        state.localTried=true; target=state.local;
    }
    return (AirResult){keyboard,fd==BAD?0:(within(now,state.peerSeen)?2:1),state.local,target};
}
