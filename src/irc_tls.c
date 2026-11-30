#include "irc_tls.h"
#include "tls_trust.h"
#include <openssl/err.h>
#include <openssl/x509v3.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#ifdef __vita__
#include <psp2/net/net.h>
#include "log.h"
#endif

static int bio_create(BIO *b){BIO_set_init(b,1);BIO_set_data(b,NULL);return 1;}
static int bio_destroy(BIO *b){if(b){BIO_set_data(b,NULL);BIO_set_init(b,0);}return 1;}
#ifdef __vita__
static int net_pending(int rc){
    unsigned code=(unsigned)rc;
    return code==(unsigned)SCE_NET_ERROR_EAGAIN||code==(unsigned)SCE_NET_ERROR_EINPROGRESS||
           code==(unsigned)SCE_NET_ERROR_EALREADY||code==(unsigned)SCE_NET_ERROR_EINTR;
}
static CURLcode native_connect(vt_irc_tls_t *t,const char *host,unsigned port,volatile int *stop){
    SceNetSockaddrIn addr;memset(&addr,0,sizeof(addr));
    addr.sin_len=sizeof(addr);addr.sin_family=SCE_NET_AF_INET;addr.sin_port=sceNetHtons((unsigned short)port);
    int resolver=sceNetResolverCreate("vt-irc-dns",NULL,0);
    if(resolver<0){LOGW("IRC native DNS create rc=%08X",(unsigned)resolver);return CURLE_COULDNT_RESOLVE_HOST;}
    int rc=sceNetResolverStartNtoa(resolver,host,&addr.sin_addr,3000000,1,0);
    sceNetResolverDestroy(resolver);
    if(rc<0){LOGW("IRC native DNS rc=%08X",(unsigned)rc);return CURLE_COULDNT_RESOLVE_HOST;}
    if(stop&&*stop)return CURLE_ABORTED_BY_CALLBACK;
    int fd=sceNetSocket("vt-irc",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,0);
    if(fd<0){LOGW("IRC native socket rc=%08X",(unsigned)fd);return CURLE_COULDNT_CONNECT;}
    t->native_fd=fd;t->native_open=1;
    int one=1;
    rc=sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&one,sizeof(one));
    if(rc<0)return CURLE_COULDNT_CONNECT;
    rc=sceNetConnect(fd,(SceNetSockaddr*)&addr,sizeof(addr));
    if(rc==0)return CURLE_OK;
    if(!net_pending(rc)){LOGW("IRC native connect rc=%08X",(unsigned)rc);return CURLE_COULDNT_CONNECT;}
    int ep=sceNetEpollCreate("vt-irc-epoll",0);
    if(ep<0)return CURLE_COULDNT_CONNECT;
    SceNetEpollEvent event;memset(&event,0,sizeof(event));event.events=SCE_NET_EPOLLOUT|SCE_NET_EPOLLERR|SCE_NET_EPOLLHUP;
    CURLcode result=CURLE_COULDNT_CONNECT;
    if(sceNetEpollControl(ep,SCE_NET_EPOLL_CTL_ADD,fd,&event)>=0){
        result=CURLE_OPERATION_TIMEDOUT;
        for(int i=0;i<100;i++){
            if(stop&&*stop){result=CURLE_ABORTED_BY_CALLBACK;break;}
            int n=sceNetEpollWait(ep,&event,1,100000);
            if(n<0){result=CURLE_COULDNT_CONNECT;break;}
            if(n>0){
                int error=0;unsigned len=sizeof(error);
                rc=sceNetGetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_ERROR,&error,&len);
                if(rc==0&&!error&&(event.events&SCE_NET_EPOLLOUT)&&!(event.events&(SCE_NET_EPOLLERR|SCE_NET_EPOLLHUP)))result=CURLE_OK;
                else {LOGW("IRC native connect completion rc=%08X so=%08X",(unsigned)rc,(unsigned)error);result=CURLE_COULDNT_CONNECT;}
                break;
            }
        }
    }
    sceNetEpollDestroy(ep);return result;
}
#endif
static int bio_read(BIO *b,char *buf,int size){
    BIO_clear_retry_flags(b);
    vt_irc_tls_t *t=BIO_get_data(b);size_t n=0;
    if(!t||!buf||size<=0)return 0;
#ifdef __vita__
    if(t->native_open){
        int rc=sceNetRecv(t->native_fd,buf,(unsigned)size,0);
        if(net_pending(rc)){BIO_set_retry_read(b);return -1;}
        return rc>=0?rc:-1;
    }
#endif
    if(!t->tcp)return -1;
    CURLcode rc=curl_easy_recv(t->tcp,buf,(size_t)size,&n);
    if(rc==CURLE_AGAIN){BIO_set_retry_read(b);return -1;}
    return rc==CURLE_OK?(int)n:-1;
}
static int bio_write(BIO *b,const char *buf,int size){
    BIO_clear_retry_flags(b);
    vt_irc_tls_t *t=BIO_get_data(b);size_t n=0;
    if(!t||!buf||size<=0)return 0;
#ifdef __vita__
    if(t->native_open){
        int rc=sceNetSend(t->native_fd,buf,(unsigned)size,0);
        if(net_pending(rc)||rc==0){BIO_set_retry_write(b);return -1;}
        return rc>0?rc:-1;
    }
#endif
    if(!t->tcp)return -1;
    CURLcode rc=curl_easy_send(t->tcp,buf,(size_t)size,&n);
    if(rc==CURLE_AGAIN||(rc==CURLE_OK&&!n)){BIO_set_retry_write(b);return -1;}
    return rc==CURLE_OK?(int)n:-1;
}
static long bio_ctrl(BIO *b,int cmd,long num,void *ptr){
    (void)b;(void)num;(void)ptr;
    return cmd==BIO_CTRL_FLUSH?1:0;
}
#ifndef __vita__
static int cancelled(void *p,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d){
    (void)a;(void)b;(void)c;(void)d;
    return p&&*(volatile int*)p;
}
#endif
void vt_irc_tls_close(vt_irc_tls_t *t){
    if(!t)return;
    SSL_free(t->ssl);
    SSL_CTX_free(t->ctx);
    BIO_meth_free(t->method);
    if(t->tcp)curl_easy_cleanup(t->tcp);
#ifdef __vita__
    if(t->native_open)sceNetSocketClose(t->native_fd);
#endif
    memset(t,0,sizeof(*t));
}
CURLcode vt_irc_tls_open(vt_irc_tls_t *t,const char *host,unsigned port,
                         volatile int *stop,void (*delay_ms)(unsigned)){
    if(!t||!host||!delay_ms||!port||port>65535||!host[0]||strlen(host)>253||
       strspn(host,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")!=strlen(host))
        return CURLE_BAD_FUNCTION_ARGUMENT;
    memset(t,0,sizeof(*t));
    CURLcode rc=CURLE_SSL_CONNECT_ERROR;
    int stage=1,ssl_error=0;
    long verify=0;
    if(vt_tls_seed()<0)goto fail;
    stage=2;
#ifdef __vita__
    rc=native_connect(t,host,port,stop);
    if(rc!=CURLE_OK)goto fail;
#else
    char url[300];int written=snprintf(url,sizeof(url),"http://%s:%u/",host,port);
    if(written<0||written>=(int)sizeof(url))return CURLE_BAD_FUNCTION_ARGUMENT;
    t->tcp=curl_easy_init();if(!t->tcp)return CURLE_OUT_OF_MEMORY;
    /* HTTP URL selects raw TCP in CONNECT_ONLY mode. No HTTP request, IRC
       command or credential is ever written before TLS verification. */
#define SET(k,v) do{rc=curl_easy_setopt(t->tcp,k,v);if(rc!=CURLE_OK)goto fail;}while(0)
    SET(CURLOPT_URL,url);SET(CURLOPT_CONNECT_ONLY,1L);
    SET(CURLOPT_PROXY,"");SET(CURLOPT_FOLLOWLOCATION,0L);
    SET(CURLOPT_CONNECTTIMEOUT,10L);SET(CURLOPT_TIMEOUT,12L);
    SET(CURLOPT_NOSIGNAL,1L);SET(CURLOPT_XFERINFOFUNCTION,cancelled);
    SET(CURLOPT_XFERINFODATA,(void*)stop);SET(CURLOPT_NOPROGRESS,0L);
#undef SET
    rc=curl_easy_perform(t->tcp);if(rc!=CURLE_OK)goto fail;
#endif
    stage=3;rc=CURLE_SSL_CONNECT_ERROR;
    ERR_clear_error();
    t->ctx=SSL_CTX_new(TLS_client_method());if(!t->ctx){rc=CURLE_OUT_OF_MEMORY;goto fail;}
    if(SSL_CTX_set_min_proto_version(t->ctx,TLS1_2_VERSION)!=1)goto fail;
    SSL_CTX_set_verify(t->ctx,SSL_VERIFY_PEER,NULL);
    stage=4;rc=vt_tls_install_ca(t->ctx);if(rc!=CURLE_OK)goto fail;
    rc=CURLE_SSL_CONNECT_ERROR;
    stage=5;t->ssl=SSL_new(t->ctx);if(!t->ssl){rc=CURLE_OUT_OF_MEMORY;goto fail;}
    X509_VERIFY_PARAM_set_hostflags(SSL_get0_param(t->ssl),X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
    if(SSL_set1_host(t->ssl,host)!=1||SSL_set_tlsext_host_name(t->ssl,host)!=1)goto fail;
    SSL_set_mode(t->ssl,SSL_MODE_ENABLE_PARTIAL_WRITE|SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
    stage=6;t->method=BIO_meth_new(BIO_TYPE_SOURCE_SINK|BIO_get_new_index(),"curl TCP");
    if(!t->method||!BIO_meth_set_create(t->method,bio_create)||!BIO_meth_set_destroy(t->method,bio_destroy)||
       !BIO_meth_set_read(t->method,bio_read)||!BIO_meth_set_write(t->method,bio_write)||
       !BIO_meth_set_ctrl(t->method,bio_ctrl))goto fail;
    BIO *bio=BIO_new(t->method);if(!bio)goto fail;
    BIO_set_data(bio,t);SSL_set_bio(t->ssl,bio,bio);
    SSL_set_connect_state(t->ssl);
    stage=7;
    for(unsigned i=0;i<1200;i++){
        if(stop&&*stop){rc=CURLE_ABORTED_BY_CALLBACK;goto fail;}
        ERR_clear_error();
        int n=SSL_do_handshake(t->ssl);
        if(n==1){
            if(SSL_get_verify_result(t->ssl)!=X509_V_OK){rc=CURLE_PEER_FAILED_VERIFICATION;goto fail;}
            return CURLE_OK;
        }
        int error=SSL_get_error(t->ssl,n);
        ssl_error=error;verify=SSL_get_verify_result(t->ssl);
        if(SSL_get_verify_result(t->ssl)!=X509_V_OK){rc=CURLE_PEER_FAILED_VERIFICATION;goto fail;}
        if(error!=SSL_ERROR_WANT_READ&&error!=SSL_ERROR_WANT_WRITE)goto fail;
        delay_ms(10);
    }
    rc=CURLE_OPERATION_TIMEDOUT;
fail:
#ifdef __vita__
    if(rc!=CURLE_ABORTED_BY_CALLBACK)LOGW("IRC TLS stage=%d curl=%d ssl=%d verify=%ld openssl=%08lX",stage,(int)rc,ssl_error,verify,ERR_peek_last_error());
#else
    (void)stage;(void)ssl_error;(void)verify;
#endif
    ERR_clear_error();vt_irc_tls_close(t);return rc;
}
static CURLcode tls_result(vt_irc_tls_t *t,int n,size_t *count,int writing){
    *count=0;
    if(n>0){*count=(size_t)n;return CURLE_OK;}
    int e=SSL_get_error(t->ssl,n);
    if(e==SSL_ERROR_WANT_READ||e==SSL_ERROR_WANT_WRITE)return CURLE_AGAIN;
    if(!writing&&e==SSL_ERROR_ZERO_RETURN)return CURLE_OK;
    return writing?CURLE_SEND_ERROR:CURLE_RECV_ERROR;
}
CURLcode vt_irc_tls_send(vt_irc_tls_t *t,const void *data,size_t len,size_t *sent){
    if(!t||!t->ssl||!data||!sent||!len)return CURLE_BAD_FUNCTION_ARGUMENT;
    ERR_clear_error();int n=SSL_write(t->ssl,data,len>INT_MAX?INT_MAX:(int)len);
    return tls_result(t,n,sent,1);
}
CURLcode vt_irc_tls_recv(vt_irc_tls_t *t,void *data,size_t len,size_t *received){
    if(!t||!t->ssl||!data||!received||!len)return CURLE_BAD_FUNCTION_ARGUMENT;
    ERR_clear_error();int n=SSL_read(t->ssl,data,len>INT_MAX?INT_MAX:(int)len);
    return tls_result(t,n,received,0);
}
