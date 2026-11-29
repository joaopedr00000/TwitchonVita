#include "log.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    const char *a="/tmp/vt-log-test.txt",*b="/tmp/vt-log-prev.txt",*e="/tmp/vt-log-export.txt";
    remove(a);remove(b);remove(e);log_open(a,b);assert(log_is_open());log_set_diagnostic(1);
    LOGW("startup: TwitchonVita 1.34-security-tls-diag03");
    LOGI("OAuth secret=%s","test-secret-that-must-never-be-written");
    LOGI("numeric event=%d",12345);
    LOGW("native HTTPS: stage=%d rc=%08X ssl=%08X detail=%08X",6,0x80431001u,0x1234u,0x5678u);
    LOGW("IRC TLS stage=%d curl=%d ssl=%d verify=%ld openssl=%08lX",3,27,0,0L,0x14000001UL);
    log_set_private(1);LOGE("private event=%d",99887);log_set_private(0);
    assert(log_export(e)==0);FILE *f=fopen(e,"r");assert(f);char out[1024];size_t n=fread(out,1,sizeof(out)-1,f);out[n]=0;fclose(f);
    assert(!strstr(out,"test-secret-that-must-never-be-written"));
    assert(strstr(out,"startup: TwitchonVita 1.34-security-tls-diag03"));
    assert(!strstr(out,"99887"));assert(strstr(out,"12345"));
    assert(strstr(out,"stage=6 rc=80431001 ssl=00001234 detail=00005678"));
    assert(strstr(out,"stage=3 curl=27 ssl=0 verify=0 openssl=14000001"));
    assert(log_clear()==0);assert(log_tail(out,sizeof(out))==0&&!out[0]);log_close();assert(!log_is_open());
    remove(a);remove(b);remove(e);return 0;
}
