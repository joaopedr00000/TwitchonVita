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
    m.ended=0;m.count=3;m.seg[0].seq=10;m.seg[1].seq=11;m.seg[2].seq=12;assert(vt_ad_restore_tail(&m));m.seg[0].is_ad=1;assert(!vt_ad_restore_tail(&m));m.seg[0].is_ad=0;m.seg[2].seq=14;assert(!vt_ad_restore_tail(&m));
    assert(vt_ad_accept(0,1,1,0,1));assert(!vt_ad_accept(0,0,1,0,1));assert(!vt_ad_accept(0,1,0,0,1));assert(!vt_ad_accept(0,1,1,1,1));assert(vt_ad_accept(1,0,0,0,1));assert(!vt_ad_accept(1,1,0,0,1));assert(!vt_ad_accept(1,0,1,0,1));
    m3u8_variant_t cached[3]={same,low,high};strcpy(cached[0].url,"https://example.test/current");strcpy(cached[1].url,"https://example.test/low");strcpy(cached[2].url,"https://example.test/high");
    assert(vt_ad_pick_cached(cached,3,cached[0].url,1280,720,60)==1);cached[1].url[0]=0;assert(vt_ad_pick_cached(cached,3,cached[0].url,1280,720,60)==-1);
    m.count=3;m.seg[0].is_ad=1;m.seg[1].is_ad=m.seg[2].is_ad=0;assert(vt_ad_clean_start(&m,0)==1);m.seg[2].is_ad=1;assert(vt_ad_clean_start(&m,0)==0);
    puts("PASS cached rendition selection and clean edge start");
}
