#ifndef VT_IRC_TLS_H
#define VT_IRC_TLS_H
#include <curl/curl.h>
#include <openssl/ssl.h>
/* A raw CONNECT_ONLY socket carrying OpenSSL TLS records, not plaintext IRC.
 * The socket and BIO are owned by this object until close. */
typedef struct {
    CURL *tcp;
    int native_fd;
    int native_open;
    SSL_CTX *ctx;
    SSL *ssl;
    BIO_METHOD *method;
} vt_irc_tls_t;
CURLcode vt_irc_tls_open(vt_irc_tls_t *t,const char *host,unsigned port,
                         volatile int *stop,void (*delay_ms)(unsigned));
CURLcode vt_irc_tls_send(vt_irc_tls_t *t,const void *data,size_t len,size_t *sent);
CURLcode vt_irc_tls_recv(vt_irc_tls_t *t,void *data,size_t len,size_t *received);
void vt_irc_tls_close(vt_irc_tls_t *t);
#endif
