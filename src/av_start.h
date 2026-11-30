#ifndef VT_AV_START_H
#define VT_AV_START_H
/* Recorded playback presents the oldest decoded picture first, without
 * requiring an audio clock. Audio may not output a grain before this picture
 * has been submitted to the display. Subsequent frames use the audio clock.
 * Live playback retains its existing low-latency behavior. */
static inline int vt_av_wait_audio(int recorded,int first_picture,int paused){
    return paused||(recorded&&!first_picture);
}
static inline int vt_av_first_picture(int recorded,int shown,int paused){
    return recorded&&!shown&&!paused;
}
static inline int vt_av_drop_due(int recorded,int shown){
    return !recorded||shown;
}
#endif
