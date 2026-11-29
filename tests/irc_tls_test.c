#define _POSIX_C_SOURCE 200809L
#include "irc_tls.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static void delay(unsigned ms){
    struct timespec t={(time_t)(ms/1000),(long)(ms%1000)*1000000L};nanosleep(&t,NULL);
}
int main(int argc,char **argv){
    if(argc!=3)return 2;
    if(curl_global_init(CURL_GLOBAL_ALL)!=CURLE_OK)return 3;
    vt_irc_tls_t t={0};volatile int stop=0;
    CURLcode rc=vt_irc_tls_open(&t,"localhost",(unsigned)atoi(argv[1]),&stop,delay);
    int expected=atoi(argv[2]),ok=(int)rc==expected;
    if(!rc&&expected==0){
        const char request[]="GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
        size_t off=0;char response[2048]={0};size_t used=0;
        for(int i=0;i<500&&off<sizeof(request)-1;i++){
            size_t n=0;rc=vt_irc_tls_send(&t,request+off,sizeof(request)-1-off,&n);
            if(rc==CURLE_AGAIN){delay(10);continue;}
            if(rc!=CURLE_OK)break;
            off+=n;
        }
        for(int i=0;i<500&&used<sizeof(response)-1;i++){
            size_t n=0;rc=vt_irc_tls_recv(&t,response+used,sizeof(response)-1-used,&n);
            if(rc==CURLE_AGAIN){delay(10);continue;}
            if(rc!=CURLE_OK||!n)break;
            used+=n;response[used]=0;
            if(strstr(response,"\r\n\r\nOK"))break;
        }
        ok=off==sizeof(request)-1&&strstr(response,"200 OK")&&strstr(response,"\r\n\r\nOK");
    }
    printf("Direct TLS expected=%d final=%d result=%s\n",expected,(int)rc,ok?"PASS":"FAIL");
    vt_irc_tls_close(&t);curl_global_cleanup();return ok?0:1;
}
