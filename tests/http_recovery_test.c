#include "http_recovery.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(vt_http_recovery_allowed(-CURLE_OUT_OF_MEMORY,0,0));
    assert(vt_http_recovery_allowed(-CURLE_SSL_CACERT_BADFILE,0,0));
    assert(vt_http_recovery_allowed(-CURLE_SSL_CONNECT_ERROR,0,0));
    assert(!vt_http_recovery_allowed(-CURLE_OUT_OF_MEMORY,200,0));
    assert(!vt_http_recovery_allowed(-CURLE_OUT_OF_MEMORY,0,1));
    assert(!vt_http_recovery_allowed(-CURLE_PEER_FAILED_VERIFICATION,0,0));
    assert(!vt_http_recovery_allowed(-CURLE_WRITE_ERROR,0,0));
    assert(!vt_http_recovery_allowed(0,0,0));
    puts("PASS verified read recovery for curl 27/77 without retrying responses or cancellation");
    return 0;
}
