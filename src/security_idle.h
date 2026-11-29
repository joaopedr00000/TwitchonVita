#ifndef VT_SECURITY_IDLE_H
#define VT_SECURITY_IDLE_H
#include <stdint.h>
/* Only the configured timeout values are valid. Regressed clocks never
 * accidentally wrap into an enormous idle duration. */
static inline int security_idle_expired(uint64_t now,uint64_t last,int minutes){
    if(minutes!=1&&minutes!=5&&minutes!=10&&minutes!=30)return 0;
    return now>=last&&now-last>=(uint64_t)minutes*UINT64_C(60000000);
}
#endif
