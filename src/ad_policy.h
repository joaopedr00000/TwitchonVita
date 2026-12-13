#ifndef VT_AD_POLICY_H
#define VT_AD_POLICY_H
#include "m3u8.h"
#define VT_AD_MAX_PROBES 3
#define VT_AD_PROBE_INTERVAL_US 12000000ULL
#define VT_AD_RESTORE_INTERVAL_US 15000000ULL
#define VT_AD_MAX_SWITCHES 3
static inline int vt_ad_probe_due(int attempts,unsigned long long now,unsigned long long next){
    return attempts<VT_AD_MAX_PROBES&&now>=next;
}
/* Prefer exact dimensions and rate; lower H.264 video is allowed, never audio-only
 * or an upshift beyond the original decoder configuration. */
static inline long vt_ad_rank(const m3u8_variant_t *v,int w,int h,float fps){
    if(!v||v->audio_only||v->width<=0||v->height<=0||v->width>w||v->height>h||
       v->width>1920||v->height>1080||v->fps<0||v->fps>60.5f||(fps>0&&v->fps>fps+1.0f))return -1;
    long exact=(v->width==w&&v->height==h&&v->fps>0&&fps>0&&v->fps>=fps-1.0f)?10000000L:0;
    return exact+(long)v->height*1000L+(long)v->fps;
}
static inline int vt_ad_clean_tail(const m3u8_media_t *m){
    return m&&!m->ended&&m->count>=2&&m->count<=M3U8_MAX_SEGMENTS&&
       !m->seg[m->count-1].is_ad&&!m->seg[m->count-2].is_ad;
}
static inline int vt_ad_restore_tail(const m3u8_media_t *m){
    return vt_ad_clean_tail(m)&&m->count>=3&&!m->seg[m->count-3].is_ad&&
       m->seg[m->count-3].seq+1==m->seg[m->count-2].seq&&m->seg[m->count-2].seq+1==m->seg[m->count-1].seq;
}
/* A clean original edge always wins over a completed ad-search result. */
static inline int vt_ad_accept(int restore,int edge_ad,int in_ad,int cancelled,int found){
    return !cancelled&&found&&(restore?(!edge_ad&&!in_ad):(edge_ad&&in_ad));
}
#endif
