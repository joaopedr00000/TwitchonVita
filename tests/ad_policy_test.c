#include "ad_policy.h"
#include <assert.h>
#include <stdio.h>
static m3u8_media_t m;
int main(void){
    m3u8_variant_t same={.width=1280,.height=720,.fps=60}, low={.width=640,.height=360,.fps=30},high={.width=1920,.height=1080,.fps=60},audio={.audio_only=1};
    assert(vt_ad_rank(&same,1280,720,60)>vt_ad_rank(&low,1280,720,60));
    assert(vt_ad_rank(&low,1280,720,60)>0);
    assert(vt_ad_rank(&high,1280,720,60)<0&&vt_ad_rank(&audio,1280,720,60)<0);
    assert(vt_ad_probe_due(0,0,0));assert(!vt_ad_probe_due(1,1,2));assert(!vt_ad_probe_due(3,100,0));
    m.count=1;assert(!vt_ad_clean_tail(&m));m.count=2;assert(vt_ad_clean_tail(&m));m.seg[0].is_ad=1;assert(!vt_ad_clean_tail(&m));m.seg[0].is_ad=0;m.ended=1;assert(!vt_ad_clean_tail(&m));
    puts("PASS ad fallback bounds, rendition rank, cooldown and clean live tail");
}
