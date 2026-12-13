#ifndef VT_THUMB_CACHE_H
#define VT_THUMB_CACHE_H
#include "buf.h"
void vt_thumb_enable(int enabled);
void vt_thumb_clear(void);
int vt_thumb_read(const char *url,buf_t *out);
void vt_thumb_write(const char *url,const buf_t *in);
#endif
