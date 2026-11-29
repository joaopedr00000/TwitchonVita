#ifndef VT_DEVICE_SESSION_H
#define VT_DEVICE_SESSION_H
#include "auth.h"
/* Automatic session: independent AES-256-GCM key in OS-managed safe memory.
 * No key is stored beside the ciphertext or derived from a public ID.
 * Main thread only; never call while a password vault is unlocked. */
int device_session_load(const char *path,auth_t *out);
int device_session_save(const char *path,const auth_t *in);
int device_session_delete(const char *path);
#endif
