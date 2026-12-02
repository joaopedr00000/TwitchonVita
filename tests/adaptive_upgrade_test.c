#include <assert.h>
#include "playback_policy.h"
int main(void){
    m3u8_variant_t a={.height=360,.bandwidth=600000},b={.height=480,.bandwidth=1200000},c={.height=720,.bandwidth=2500000},d={.audio_only=1,.bandwidth=100000};
    m3u8_variant_t *v[]={&a,&b,&c,&d};
    assert(vt_profile_higher(v,4,&a,1700,VT_PROFILE_BALANCED)==-1);
    assert(vt_profile_higher(v,4,&a,1900,VT_PROFILE_BALANCED)==1);
    assert(vt_profile_higher(v,4,&b,4000,VT_PROFILE_ECO)==-1);
    assert(vt_profile_higher(v,4,&b,4000,VT_PROFILE_BALANCED)==2);
    assert(vt_profile_higher(v,4,&d,4000,VT_PROFILE_BALANCED)==-1);
    return 0;
}
