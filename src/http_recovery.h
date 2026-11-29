#ifndef VT_HTTP_RECOVERY_H
#define VT_HTTP_RECOVERY_H
#include <curl/curl.h>
/* Read-only callers only. Do not retry after a response, cancellation,
 * or a rejected peer certificate. The alternate transport verifies TLS. */
static inline int vt_http_recovery_allowed(int rc,long status,int cancelled){
    return !status&&!cancelled&&
        (rc==-CURLE_OUT_OF_MEMORY||rc==-CURLE_SSL_CACERT_BADFILE||
         rc==-CURLE_SSL_CONNECT_ERROR||rc==-CURLE_NOT_BUILT_IN||
         rc==-CURLE_UNKNOWN_OPTION);
}
#endif
