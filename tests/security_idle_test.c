#include "security_idle.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const uint64_t start=12345678;
    const int minutes[]={1,5,10,30};
    for(unsigned i=0;i<sizeof(minutes)/sizeof(minutes[0]);i++){
        uint64_t limit=(uint64_t)minutes[i]*UINT64_C(60000000);
        assert(!security_idle_expired(start+limit-1,start,minutes[i]));
        assert(security_idle_expired(start+limit,start,minutes[i]));
        assert(security_idle_expired(start+limit+1,start,minutes[i]));
        assert(!security_idle_expired(start-1,start,minutes[i]));
        assert(!security_idle_expired(start+limit,start+limit,minutes[i]));
    }
    assert(!security_idle_expired(UINT64_MAX,0,0));
    assert(!security_idle_expired(UINT64_MAX,0,-1));
    assert(!security_idle_expired(UINT64_MAX,0,2));
    puts("PASS idle lock timeout and player-return activity policy");
    return 0;
}
