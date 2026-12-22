// Test on a separate loopback port. No monitor traffic.
#define AIR_PORT 49359
#include "../Air.c"
#include <assert.h>
#include <stdio.h>
#include <arpa/inet.h>
int air_keyboard(void){return 0;}
static Net endpoint(const char *ip) {
    Net sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    struct sockaddr_in a={0}; a.sin_family=AF_INET;
    a.sin_addr.s_addr=inet_addr(ip); a.sin_port=htons(PORT);
    assert(!bind(sock,(void*)&a,sizeof a));
    struct timeval tv={1,0};setsockopt(sock,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    return sock;
}
static int exchange_packet(Net fd,State *s,Packet *reply,uint64_t t) {
    Packet p={0};struct sockaddr_in from={0};socklen_t n=sizeof from;
    assert(recvfrom(fd,&p,sizeof p,0,(void*)&from,&n)==sizeof p);
    assert(from.sin_port==htons(PORT));
    int target=handle_packet(s,&p,from.sin_addr.s_addr,t,reply);
    if(reply->kind) deliver(fd,reply,from.sin_addr.s_addr);
    return target;
}
int main(){
    unsigned char key[32]={1};assert(air_pair(key,32));
    State a={.local=1},b={.local=3}; Packet r;
    // Alternate host roles on the same loopback socket, preserving the wire port.
    Net old=endpoint("127.0.0.1"),next=old;
    observe(&a,1,100);observe(&a,1,510);
    observe(&b,0,100);observe(&b,0,510);
    // The source OS still reports the keyboard present (delayed BLE disconnect).
    observe(&b,3,1100);observe(&b,3,1510);
    uint64_t start=clock_gettime_nsec_np(CLOCK_MONOTONIC);
    deliver(next,&b.claim,inet_addr("127.0.0.1"));
    assert(!exchange_packet(old,&a,&r,2000) && r.kind==ASK);
    assert(!exchange_packet(next,&b,&r,2500) && r.kind==CONFIRM);
    assert(exchange_packet(old,&a,&r,3000)==3 && r.kind==RECEIPT);
    assert(!exchange_packet(next,&b,&r,3500) && b.confirmed);
    printf("Loopback handshake + receipt: %.3f ms (no BLE or monitor)\n",(clock_gettime_nsec_np(CLOCK_MONOTONIC)-start)/1e6);
    close_net(old);
}
