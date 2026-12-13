#ifndef VT_INLINEKBD_H
#define VT_INLINEKBD_H
#include <stdbool.h>
#include <stddef.h>
bool inlinekbd_open(const char *initial,int limit);
bool inlinekbd_active(void);
bool inlinekbd_system_modal(void);
void inlinekbd_request_finish(int commit);
int inlinekbd_pump(void);
void inlinekbd_draw(const char *title);
void inlinekbd_present(void);
const char *inlinekbd_text(void);
int inlinekbd_copy(char *out,size_t cap);
void inlinekbd_wipe(void);
#endif
