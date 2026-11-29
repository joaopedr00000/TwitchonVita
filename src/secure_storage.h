#ifndef VT_SECURE_STORAGE_H
#define VT_SECURE_STORAGE_H
#include "auth.h"
#include <stddef.h>
/* Main-thread-owned vault key. Never write the passphrase or key to disk. */
int secure_storage_unlock(const char *path,const char *password,int create);
int secure_storage_load(const char *path,auth_t *out);
int secure_storage_save(const char *path,const auth_t *in);
void secure_storage_lock(void);
void secure_storage_wipe(void *p,size_t n);
int secure_storage_ready(void);
#endif
