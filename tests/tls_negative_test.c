#include "tls_trust.h"
#include <stdlib.h>
#include <stdio.h>
static size_t discard(char *p,size_t a,size_t b,void *u){(void)p;(void)u;return a*b;}
int main(int argc,char **argv){
    if(argc!=3)return 2;
    if(curl_global_init(CURL_GLOBAL_ALL)!=CURLE_OK)return 3;
    CURL *c=curl_easy_init();if(!c)return 4;
    if(vt_tls_configure(c)!=CURLE_OK)return 5;
    curl_easy_setopt(c,CURLOPT_URL,argv[1]);curl_easy_setopt(c,CURLOPT_PROXY,"");
    char error[CURL_ERROR_SIZE]={0};
    curl_easy_setopt(c,CURLOPT_ERRORBUFFER,error);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,5L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,discard);
    CURLcode rc=curl_easy_perform(c);curl_easy_cleanup(c);curl_global_cleanup();
    printf("TLS case: curl=%d expected=%s detail=%s\n",rc,argv[2],error);
    return (int)rc==atoi(argv[2])?0:1;
}
