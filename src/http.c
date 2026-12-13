#include "http.h"
#include "log.h"
#include "tls_trust.h"
#include "net_policy.h"
#include "http_recovery.h"
#include <openssl/crypto.h>

#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <psp2/net/http.h>
#include <psp2/libssl.h>
#include <psp2/sysmodule.h>
#include "twitch.h"
#include <psp2/kernel/processmgr.h>

static int tls_state;
static int native_preferred;
int http_tls_state(void){return __atomic_load_n(&tls_state,__ATOMIC_RELAXED);}
int http_global_init(void)
{
    if(vt_tls_seed()<0)LOGW("TLS initial RNG unavailable; retry on connection");
    CURLcode rc=curl_global_init(CURL_GLOBAL_ALL);
    if(rc!=CURLE_OK)LOGE("curl global init code=%d",(int)rc);
    return rc == CURLE_OK ? 0 : -1;
}

static void native_shutdown(void);
void http_global_term(void)
{
    native_shutdown();
    curl_global_cleanup();
}

static size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    buf_t *b = userdata;
    if(nmemb && size>SIZE_MAX/nmemb)return 0;
    size_t n = size * nmemb;
    if(b->size>16u*1024u*1024u || n>16u*1024u*1024u-b->size)return 0;
    if (buf_append(b, ptr, n) < 0)
        return 0;
    return n;
}

static int progress_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                       curl_off_t ultotal, curl_off_t ulnow)
{
    volatile int *abort_flag = clientp;
    (void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
    return (abort_flag && *abort_flag) ? 1 : 0;
}

CURL *http_new(void)
{
    CURL *c = curl_easy_init();
    if (!c)
        return NULL;
    curl_easy_setopt(c, CURLOPT_USERAGENT, VT_USER_AGENT);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(c, CURLOPT_MAXCONNECTS, 3L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 16L * 1024L);
    /* Fail closed: never disable peer/host verification. */
#define SECOPT(k,v) do { if(curl_easy_setopt(c,k,v)!=CURLE_OK) goto fail; } while(0)
    SECOPT(CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTPS);
    SECOPT(CURLOPT_REDIR_PROTOCOLS,(long)CURLPROTO_HTTPS);
    SECOPT(CURLOPT_SSL_VERIFYPEER,1L);
    SECOPT(CURLOPT_SSL_VERIFYHOST,2L);
    SECOPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    SECOPT(CURLOPT_MAXREDIRS,4L);
    SECOPT(CURLOPT_UNRESTRICTED_AUTH,0L);
    SECOPT(CURLOPT_AUTOREFERER,0L);
    SECOPT(CURLOPT_PROXY,"");
    CURLcode trust=vt_tls_configure(c);
    if(trust!=CURLE_OK){LOGW("HTTPS: TLS configuration failed curl=%d",(int)trust);goto fail;}
#undef SECOPT
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress_cb);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    return c;
fail:
    curl_easy_cleanup(c);
    return NULL;
}

void http_free(CURL *c)
{
    if (c)
        curl_easy_cleanup(c);
}

int http_request(CURL *c, const char *url, const char *post_body,
                 struct curl_slist *headers, buf_t *out, long *status,
                 volatile int *abort_flag)
{
    buf_reset(out);
    if (out->data)
        out->data[0] = 0;
    *status = 0;

    if(!c||!net_policy_allows(url))return -CURLE_BAD_FUNCTION_ARGUMENT;
    int api=!strncmp(url,"https://api.twitch.tv/helix/",sizeof("https://api.twitch.tv/helix/")-1)
           ||!strcmp(url,"https://gql.twitch.tv/gql");
    if((headers||post_body)&&!api)return -CURLE_BAD_FUNCTION_ARGUMENT;
    int may_redirect=!headers&&!post_body&&!strchr(url,'?');
    CURLcode res=CURLE_OK;
    unsigned long long t0=sceKernelGetProcessTimeWide();
#define REQUEST_OPT(k,v) do{res=curl_easy_setopt(c,k,v);if(res!=CURLE_OK)goto finish;}while(0)
    char error[CURL_ERROR_SIZE]={0};
    REQUEST_OPT(CURLOPT_ERRORBUFFER,error);
    REQUEST_OPT(CURLOPT_FOLLOWLOCATION,0L);
    REQUEST_OPT(CURLOPT_URL,url);
    REQUEST_OPT(CURLOPT_WRITEDATA,out);
    REQUEST_OPT(CURLOPT_XFERINFODATA,(void*)abort_flag);
    REQUEST_OPT(CURLOPT_HTTPHEADER,headers);
    if(post_body){
        REQUEST_OPT(CURLOPT_POST,1L);
        REQUEST_OPT(CURLOPT_POSTFIELDS,post_body);
        REQUEST_OPT(CURLOPT_POSTFIELDSIZE,(long)strlen(post_body));
    }else{REQUEST_OPT(CURLOPT_HTTPGET,1L);}
    for(unsigned hop=0;;hop++){
        if(vt_tls_seed()<0){res=CURLE_SSL_CONNECT_ERROR;break;}
        res=curl_easy_perform(c);
        curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,status);
        if(res!=CURLE_OK||!may_redirect||(*status!=301&&*status!=302&&*status!=303&&*status!=307&&*status!=308))break;
        char *next=NULL;
        if(hop>=4){res=CURLE_TOO_MANY_REDIRECTS;break;}
        if(curl_easy_getinfo(c,CURLINFO_REDIRECT_URL,&next)!=CURLE_OK||!net_policy_allows(next)){
            res=CURLE_BAD_FUNCTION_ARGUMENT;break;
        }
        may_redirect=!strchr(next,'?');
        REQUEST_OPT(CURLOPT_URL,next);
        buf_reset(out);if(out->data)out->data[0]=0;*status=0;
    }
finish:
#undef REQUEST_OPT
    curl_easy_setopt(c,CURLOPT_ERRORBUFFER,NULL);
    curl_easy_setopt(c,CURLOPT_HTTPHEADER,NULL);
    curl_easy_setopt(c,CURLOPT_POSTFIELDS,NULL);
    curl_easy_setopt(c,CURLOPT_HTTPGET,1L);
    unsigned long long ms=(sceKernelGetProcessTimeWide()-t0)/1000ULL;
    if(!out->data)buf_append(out,"",0);
    if(res==CURLE_OK&&*status)__atomic_store_n(&tls_state,1,__ATOMIC_RELAXED);
    else if(res!=CURLE_OK&&!(abort_flag&&*abort_flag))__atomic_store_n(&tls_state,-1,__ATOMIC_RELAXED);
    if(res!=CURLE_OK){
        if(!(abort_flag&&*abort_flag))LOGE("HTTPS curl=%d HTTP=%ld elapsed=%llu ms",(int)res,*status,ms);
        if(res==CURLE_PEER_FAILED_VERIFICATION)LOGW("TLS certificate rejected: check console date/time and CA trust");
        if(res==CURLE_SSL_CACERT_BADFILE)LOGW("TLS CA store unavailable (77)");
        if(res==CURLE_OUT_OF_MEMORY)LOGW("TLS/curl allocation failure (27); use verified native recovery for reads");
        buf_reset(out);if(out->data)out->data[0]=0;
    }else if(*status>=400&&!(out->data&&strstr((const char*)out->data,"authorization_pending"))){
        LOGE("HTTPS HTTP=%ld elapsed=%llu ms",*status,ms);
    }else if(ms>4000)LOGW("HTTPS slow elapsed=%llu ms bytes=%u",ms,(unsigned)out->size);
    return res==CURLE_OK?0:-(int)res;
}

static pthread_mutex_t native_lock=PTHREAD_MUTEX_INITIALIZER;
static int native_ssl_ready,native_http_ready;
static void native_reset_locked(void){if(native_http_ready)sceHttpTerm();if(native_ssl_ready)sceSslTerm();native_http_ready=native_ssl_ready=0;}
void http_native_lock(void){pthread_mutex_lock(&native_lock);native_reset_locked();}
void http_native_unlock(void){pthread_mutex_unlock(&native_lock);}
static void native_shutdown(void){pthread_mutex_lock(&native_lock);native_reset_locked();pthread_mutex_unlock(&native_lock);}
#define VT_NATIVE_VERIFY (SCE_HTTPS_FLAG_SERVER_VERIFY | SCE_HTTPS_FLAG_CN_CHECK | SCE_HTTPS_FLAG_NOT_AFTER_CHECK | SCE_HTTPS_FLAG_NOT_BEFORE_CHECK | SCE_HTTPS_FLAG_KNOWN_CA_CHECK)
static int native_request(const char *url,const char *body,const char *oauth,int gql,int mode,const char *range,unsigned long long *total,size_t max_bytes,buf_t *out,long *status,volatile int *abort_flag){
    *status=0;buf_reset(out);if(out->data)out->data[0]=0;
    if(!net_policy_allows(url))return -CURLE_BAD_FUNCTION_ARGUMENT;
    /* API credentials are restricted to fixed hosts. CDN requests are anonymous. */
    int api=!strncmp(url,"https://api.twitch.tv/helix/",sizeof("https://api.twitch.tv/helix/")-1)||!strcmp(url,"https://gql.twitch.tv/gql");
    int identity=!strcmp(url,"https://id.twitch.tv/oauth2/validate")||!strcmp(url,"https://id.twitch.tv/oauth2/token")||!strcmp(url,"https://id.twitch.tv/oauth2/device")||!strcmp(url,"https://id.twitch.tv/oauth2/revoke");
    if(mode==1&&(!body||*body||!oauth||!( !strncmp(url,"https://api.twitch.tv/helix/clips?",sizeof("https://api.twitch.tv/helix/clips?")-1)||!strncmp(url,"https://api.twitch.tv/helix/videos/clips?",sizeof("https://api.twitch.tv/helix/videos/clips?")-1))))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(mode==2&&!identity)return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(!api&&!identity&&(oauth||body||gql))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(oauth&&(strlen(oauth)>100||strpbrk(oauth,"\r\n")))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(body&&!mode&&(!gql||strstr(body,"mutation")))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(identity&&mode!=2)return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(range&&(api||identity||body||oauth))return -CURLE_BAD_FUNCTION_ARGUMENT;
    *status=0;buf_reset(out);if(out->data)out->data[0]=0;
    int tpl=-1,conn=-1,req=-1,rc=-1,code=0;int stage=0;
    char auth[160]="",chunk[4096];pthread_mutex_lock(&native_lock);
#define NATIVE(expr) do{rc=(expr);if(rc<0)goto done;}while(0)
    if(abort_flag&&*abort_flag)goto done;
    if(sceSysmoduleIsLoaded(SCE_SYSMODULE_HTTPS)!=0)NATIVE(sceSysmoduleLoadModule(SCE_SYSMODULE_HTTPS));
    stage=1;if(!native_ssl_ready){NATIVE(sceSslInit(1024*1024));native_ssl_ready=1;}
    stage=2;if(!native_http_ready){NATIVE(sceHttpInit(1024*1024));native_http_ready=1;}
    stage=3;NATIVE(sceHttpsEnableOption(VT_NATIVE_VERIFY));
    stage=4;NATIVE(tpl=sceHttpCreateTemplate("VitaTwitch/1.34",SCE_HTTP_VERSION_1_1,0));
    NATIVE(sceHttpSetResolveTimeOut(tpl,3000000));NATIVE(sceHttpSetResolveRetry(tpl,1));
    NATIVE(sceHttpSetConnectTimeOut(tpl,5000000));NATIVE(sceHttpSetSendTimeOut(tpl,5000000));NATIVE(sceHttpSetRecvTimeOut(tpl,5000000));
    NATIVE(sceHttpSetAutoRedirect(tpl,SCE_HTTP_DISABLE));NATIVE(sceHttpSetCookieEnabled(tpl,SCE_HTTP_DISABLE));
    NATIVE(sceHttpSetResponseHeaderMaxSize(tpl,16384));
    stage=5;NATIVE(conn=sceHttpCreateConnectionWithURL(tpl,url,SCE_HTTP_DISABLE));
    NATIVE(req=sceHttpCreateRequestWithURL(conn,body?SCE_HTTP_METHOD_POST:SCE_HTTP_METHOD_GET,url,body?strlen(body):0));
    if(api)NATIVE(sceHttpAddRequestHeader(req,"Client-Id",TWITCH_CLIENT_ID,SCE_HTTP_HEADER_OVERWRITE));
    if(oauth&&*oauth){snprintf(auth,sizeof(auth),"%s %s",(gql||identity)?"OAuth":"Bearer",oauth);NATIVE(sceHttpAddRequestHeader(req,"Authorization",auth,SCE_HTTP_HEADER_OVERWRITE));}
    NATIVE(sceHttpAddRequestHeader(req,"Accept-Encoding","identity",SCE_HTTP_HEADER_OVERWRITE));
    if(body)NATIVE(sceHttpAddRequestHeader(req,"Content-Type",mode==2?"application/x-www-form-urlencoded":mode==1?"application/json":"text/plain;charset=UTF-8",SCE_HTTP_HEADER_OVERWRITE));
    if(range)NATIVE(sceHttpAddRequestHeader(req,"Range",range,SCE_HTTP_HEADER_OVERWRITE));
    stage=6;if(abort_flag&&*abort_flag){rc=-1;goto done;}NATIVE(sceHttpSendRequest(req,body,body?(unsigned)strlen(body):0));
    NATIVE(sceHttpGetStatusCode(req,&code));*status=code;
    size_t limit=(api||identity)?2u*1024u*1024u:16u*1024u*1024u;
    if(max_bytes&&max_bytes<limit)limit=max_bytes;
    if(range){
        char *headers=NULL;unsigned int hn=0,vn=0;const char *value=NULL;
        unsigned long long start=0,end=0,full=0,want=0,last=0;char tail[128];
        if(code!=206){rc=-1;goto done;}
        NATIVE(sceHttpGetAllResponseHeaders(req,&headers,&hn));
        NATIVE(sceHttpParseResponseHeader(headers,hn,"Content-Range",&value,&vn));
        if(!value||vn>=sizeof(tail)){rc=-1;goto done;}
        memcpy(tail,value,vn);tail[vn]=0;
        if(sscanf(range,"bytes=%llu-%llu",&want,&last)!=2||sscanf(tail,"bytes %llu-%llu/%llu",&start,&end,&full)!=3||
           start!=want||end<start||end>last||end>=full||end!=(last<full?last:full-1)||full>64ULL*1024*1024){rc=-1;goto done;}
        if(*total&&*total!=full){rc=-1;goto done;}
        *total=full;limit=(size_t)(end-start+1);
    }
    stage=7;while(!(abort_flag&&*abort_flag)){
        int n=sceHttpReadData(req,chunk,sizeof(chunk));if(n<0){rc=n;goto done;}if(!n){rc=range&&out->size!=limit?-1:0;goto done;}
        if(out->size>limit||(size_t)n>limit-out->size||buf_append(out,chunk,(size_t)n)<0){rc=-1;goto done;}
    }rc=-1;
done:
    if(rc<0){int se=0;unsigned detail=0;if(req>=0)sceHttpsGetSslError(req,&se,&detail);
        if(!(abort_flag&&*abort_flag))LOGW("native HTTPS: stage=%d rc=%08X ssl=%08X detail=%08X",stage,(unsigned)rc,(unsigned)se,detail);
        if(!(abort_flag&&*abort_flag))__atomic_store_n(&tls_state,-2,__ATOMIC_RELAXED);
        buf_reset(out);if(out->data)out->data[0]=0;}
    else {LOGI("native HTTPS: HTTP %ld bytes=%u",*status,(unsigned)out->size);if(*status)__atomic_store_n(&tls_state,2,__ATOMIC_RELAXED);}
    (void)stage;
    if(req>=0)sceHttpDeleteRequest(req);if(conn>=0)sceHttpDeleteConnection(conn);if(tpl>=0)sceHttpDeleteTemplate(tpl);
    if(rc<0||body||oauth||mode)native_reset_locked();OPENSSL_cleanse(auth,sizeof(auth));OPENSSL_cleanse(chunk,sizeof(chunk));http_native_unlock();
    if(!out->data)buf_append(out,"",0);
#undef NATIVE
    return rc<0?((abort_flag&&*abort_flag)?-CURLE_ABORTED_BY_CALLBACK:-CURLE_SSL_CONNECT_ERROR):0;
}

int http_native_read(const char *url,const char *body,const char *oauth,int gql,buf_t *out,long *status,volatile int *abort_flag){
    return native_request(url,body,oauth,gql,0,NULL,NULL,0,out,status,abort_flag);
}
int http_native_clip_post(const char *url,const char *oauth,buf_t *out,long *status,volatile int *abort_flag){
    return native_request(url,"",oauth,0,1,NULL,NULL,0,out,status,abort_flag);
}
int http_native_identity(const char *url,const char *form,const char *oauth,buf_t *out,long *status,volatile int *abort_flag){
    return native_request(url,form,oauth,0,2,NULL,NULL,0,out,status,abort_flag);
}
int http_native_range(const char *url,unsigned long long start,size_t count,unsigned long long *total,buf_t *out,long *status,volatile int *abort_flag){
    if(!count||count>1024u*1024u||start>64ULL*1024*1024||!total)return -CURLE_BAD_FUNCTION_ARGUMENT;
    char range[80];snprintf(range,sizeof(range),"bytes=%llu-%llu",start,start+count-1);
    return native_request(url,NULL,NULL,0,0,range,total,0,out,status,abort_flag);
}
/* Prefer native verified transport after a proven CA-file incompatibility.
 * No changes to write/mutation requests; no unverified fallback. A failed
 * native read still allows a verified curl attempt. */
int http_verified_read(CURL *c,int trust,const char *url,const char *body,struct curl_slist *headers,const char *oauth,int gql,buf_t *out,long *status,volatile int *abort_flag){
    *status=0;
    if(body&&(!gql||strcmp(url,"https://gql.twitch.tv/gql")||strstr(body,"mutation")))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(abort_flag&&*abort_flag)return -CURLE_ABORTED_BY_CALLBACK;
    int preferred=__atomic_load_n(&native_preferred,__ATOMIC_RELAXED);
#ifdef __vita__
    /* API reads are small and the native transport avoids the curl/OpenSSL
       initialization regression. Media remains curl-first until recovery. */
    if(gql||!strncmp(url,"https://api.twitch.tv/helix/",sizeof("https://api.twitch.tv/helix/")-1))preferred=1;
#endif
    if(preferred){
        int rc=http_native_read(url,body,oauth,gql,out,status,abort_flag);
        if(!rc||(abort_flag&&*abort_flag))return rc;
        if(!c||trust!=CURLE_OK)return rc;
    }
    int rc=(c&&trust==CURLE_OK)?http_request(c,url,body,headers,out,status,abort_flag):-(trust!=CURLE_OK?trust:CURLE_SSL_CACERT_BADFILE);
    if(!preferred&&vt_http_recovery_allowed(rc,*status,abort_flag&&*abort_flag)){
        int original=rc;
        rc=http_native_read(url,body,oauth,gql,out,status,abort_flag);
        if(!rc&&!__atomic_exchange_n(&native_preferred,1,__ATOMIC_RELAXED))
            LOGI("tls: verified native transport preferred after curl=%d",-original);
        else if(rc)LOGW("HTTPS read recovery: curl=%d native=%d",-original,-rc);
    }
    return rc;
}
int http_media_get(CURL *c,int trust,const char *url,buf_t *out,long *status,volatile int *abort_flag){
    return http_verified_read(c,trust,url,NULL,NULL,NULL,0,out,status,abort_flag);
}

int http_public_get(CURL *c,const char *url,buf_t *out,long *status,volatile int *abort_flag,size_t limit){
    *status=0;
    if(!limit||limit>16u*1024u*1024u||!net_policy_allows(url))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(abort_flag&&*abort_flag)return -CURLE_ABORTED_BY_CALLBACK;
    int preferred=__atomic_load_n(&native_preferred,__ATOMIC_RELAXED);
    int rc;
    if(preferred){
        rc=native_request(url,NULL,NULL,0,0,NULL,NULL,limit,out,status,abort_flag);
        if(!rc||(abort_flag&&*abort_flag)||!c)return rc;
    }
    rc=c?http_request(c,url,NULL,NULL,out,status,abort_flag):-CURLE_SSL_CACERT_BADFILE;
    if(!preferred&&vt_http_recovery_allowed(rc,*status,abort_flag&&*abort_flag)){
        rc=native_request(url,NULL,NULL,0,0,NULL,NULL,limit,out,status,abort_flag);
        if(!rc)__atomic_store_n(&native_preferred,1,__ATOMIC_RELAXED);
    }
    if(!rc&&out->size>limit){buf_reset(out);if(out->data)out->data[0]=0;return -CURLE_WRITE_ERROR;}
    return rc;
}
