#include "thumb_cache.h"
#include <assert.h>
#include <string.h>
int main(void){const char *u="https://static-cdn.jtvnw.net/test.jpg";buf_t in={0},out={0};vt_thumb_clear();vt_thumb_enable(1);assert(!vt_thumb_read(u,&out));assert(!buf_append(&in,"12345678",8));vt_thumb_write(u,&in);assert(vt_thumb_read(u,&out)&&out.size==8&&!memcmp(out.data,in.data,8));vt_thumb_enable(0);assert(!vt_thumb_read(u,&out));vt_thumb_enable(1);assert(!vt_thumb_read("https://static-cdn.jtvnw.net/test.jpg?token=abc",&out));vt_thumb_clear();assert(!vt_thumb_read(u,&out));buf_free(&in);buf_free(&out);}
