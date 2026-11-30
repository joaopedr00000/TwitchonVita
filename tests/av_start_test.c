#include "av_start.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    for(int recorded=0;recorded<=1;recorded++){
        assert(vt_av_wait_audio(recorded,0,0)==recorded);
        assert(!vt_av_wait_audio(recorded,1,0));
        assert(vt_av_wait_audio(recorded,1,1));
        assert(vt_av_first_picture(recorded,0,0)==recorded);
        assert(!vt_av_first_picture(recorded,1,0));
        assert(!vt_av_first_picture(recorded,0,1));
        assert(vt_av_drop_due(recorded,0)==!recorded);
        assert(vt_av_drop_due(recorded,1));
    }
    puts("PASS recorded startup/seek gate, first-frame preservation, pause and live policy");
}
