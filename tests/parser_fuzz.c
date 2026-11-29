#include "json.h"
#include "m3u8.h"
#include "ts_demux.h"
#include "mp4_demux.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static int sink(void *p,int stream,const uint8_t *data,int size,int64_t pts,int64_t dts){(void)p;(void)stream;(void)data;(void)size;(void)pts;(void)dts;return 0;}
int LLVMFuzzerTestOneInput(const uint8_t *data,size_t size){
    if(size>65536)return 0;
    char *s=malloc(size+1);if(!s)return 0;memcpy(s,data,size);s[size]=0;
    json_t *j=json_parse(s);json_free(j);
    static m3u8_media_t media;static m3u8_variant_t variants[M3U8_MAX_VARIANTS];
    m3u8_parse_master(s,variants,M3U8_MAX_VARIANTS);
    m3u8_parse_media(s,"https://usher.ttvnw.net/live/test.m3u8",&media);
    m3u8_parse_vod(s,"https://usher.ttvnw.net/vod/test.m3u8",&media,0,0);
    free(s);
    ts_demux_t ts;ts_demux_init(&ts,sink,NULL);
    ts_demux_feed(&ts,data,size);ts_demux_flush(&ts);ts_demux_free(&ts);
    mp4_demux_t mp;mp4_demux_init(&mp,sink,NULL);
    if(mp4_demux_set_init(&mp,data,size)==0)mp4_demux_feed(&mp,data,size);
    mp4_demux_free(&mp);
    mp4_demux_init(&mp,sink,NULL);mp4_demux_file(&mp,data,size);mp4_demux_free(&mp);
    int w,h;float fps;mp4_clip_info(data,size,&w,&h,&fps);
    return 0;
}
