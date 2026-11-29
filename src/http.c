#include "http.h"
#include "log.h"
#include "tls_trust.h"

#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <psp2/net/http.h>
#include <psp2/libssl.h>
#include <psp2/sysmodule.h>
#include "twitch.h"
#include <psp2/kernel/processmgr.h>

int http_global_init(void)
{
    return curl_global_init(CURL_GLOBAL_ALL) == CURLE_OK ? 0 : -1;
}

void http_global_term(void)
{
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
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 64L * 1024L);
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
    if(vt_tls_configure(c)!=CURLE_OK)goto fail;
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

    if(!c||!url||strncmp(url,"https://",8)||strpbrk(url,"\r\n\\")||strlen(url)>16383)
        return -CURLE_BAD_FUNCTION_ARGUMENT;
    int api=!strncmp(url,"https://api.twitch.tv/helix/",sizeof("https://api.twitch.tv/helix/")-1)
           ||!strcmp(url,"https://gql.twitch.tv/gql");
    /* Custom headers and POSTs stay on fixed first-party endpoints. */
    if((headers||post_body)&&!api)return -CURLE_BAD_FUNCTION_ARGUMENT;
    if((headers||post_body||strchr(url,'?'))&&curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L)!=CURLE_OK)
        return -CURLE_FAILED_INIT;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, (void *)abort_flag);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    if (post_body) {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, post_body);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)strlen(post_body));
    } else {
        curl_easy_setopt(c, CURLOPT_HTTPGET, 1L);
    }

    unsigned long long t0 = sceKernelGetProcessTimeWide();
    CURLcode res = curl_easy_perform(c);
    unsigned long long ms = (sceKernelGetProcessTimeWide() - t0) / 1000ULL;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, status);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, NULL);
    if (!out->data)
        buf_append(out, "", 0);

    char u[160];
    const char *m = post_body ? "POST" : "GET";
    if (res != CURLE_OK) {
        if (!(abort_flag && *abort_flag)) /* user cancels are not errors */
            LOGE("%s %s -> curl %d (%s) tras %llu ms", m, log_url(url, u, sizeof(u)), (int)res,
                 curl_easy_strerror(res), ms);
    } else if (*status >= 400 && !(out->data && strstr((const char *)out->data, "authorization_pending"))) {
        LOGE("%s %s -> HTTP %ld (%llu ms)", m, log_url(url, u, sizeof(u)), *status, ms);
    } else if (ms > 4000) {
        LOGW("%s %s lenta: %llu ms, %u bytes", m, log_url(url, u, sizeof(u)), ms, (unsigned)out->size);
    }
    if(res!=CURLE_OK){buf_reset(out);if(out->data)out->data[0]=0;}
    return res == CURLE_OK ? 0 : -(int)res;
}

static pthread_mutex_t native_lock=PTHREAD_MUTEX_INITIALIZER;
void http_native_lock(void){pthread_mutex_lock(&native_lock);}
void http_native_unlock(void){pthread_mutex_unlock(&native_lock);}
#define VT_NATIVE_VERIFY (SCE_HTTPS_FLAG_SERVER_VERIFY | SCE_HTTPS_FLAG_CN_CHECK | SCE_HTTPS_FLAG_NOT_AFTER_CHECK | SCE_HTTPS_FLAG_NOT_BEFORE_CHECK | SCE_HTTPS_FLAG_KNOWN_CA_CHECK)
static int native_request(const char *url,const char *body,const char *oauth,int gql,int mode,const char *range,unsigned long long *total,buf_t *out,long *status,volatile int *abort_flag){
    /* API credentials are restricted to fixed hosts. CDN requests are anonymous. */
    int api=!strncmp(url,"https://api.twitch.tv/helix/",sizeof("https://api.twitch.tv/helix/")-1)||!strcmp(url,"https://gql.twitch.tv/gql");
    int identity=!strcmp(url,"https://id.twitch.tv/oauth2/validate")||!strcmp(url,"https://id.twitch.tv/oauth2/token")||!strcmp(url,"https://id.twitch.tv/oauth2/device");
    if(mode==1&&(!body||*body||!oauth||!( !strncmp(url,"https://api.twitch.tv/helix/clips?",sizeof("https://api.twitch.tv/helix/clips?")-1)||!strncmp(url,"https://api.twitch.tv/helix/videos/clips?",sizeof("https://api.twitch.tv/helix/videos/clips?")-1))))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(mode==2&&!identity)return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(!api&&!identity){
        if(oauth||body||gql||strncmp(url,"https://",8)||strpbrk(url,"\r\n\\")||strlen(url)>16383)return -CURLE_BAD_FUNCTION_ARGUMENT;
        const char *host=url+8,*end=strchr(host,'/');
        if(!end||end==host)return -CURLE_BAD_FUNCTION_ARGUMENT;
        size_t n=(size_t)(end-host);
        const char *suffixes[]={".ttvnw.net",".twitchcdn.net",".cloudfront.net",".twitch.tv"};
        int valid=0;
        for(unsigned i=0;i<sizeof(suffixes)/sizeof(suffixes[0]);i++){
            size_t k=strlen(suffixes[i]);if(n>k&&!strncmp(end-k,suffixes[i],k))valid=1;
        }
        for(const char *p=host;p<end;p++)if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='.'||*p=='-'))valid=0;
        if(!valid)return -CURLE_BAD_FUNCTION_ARGUMENT;
    }
    if(oauth&&(strlen(oauth)>100||strpbrk(oauth,"\r\n")))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(body&&!mode&&(!gql||strstr(body,"mutation")))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(identity&&mode!=2)return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(range&&(api||identity||body||oauth))return -CURLE_BAD_FUNCTION_ARGUMENT;
    *status=0;buf_reset(out);if(out->data)out->data[0]=0;
    int ssl=0,http=0,tpl=-1,conn=-1,req=-1,rc=-1,code=0;const char *stage="module";
    char auth[160]="",chunk[4096];http_native_lock();
#define NATIVE(expr) do{rc=(expr);if(rc<0)goto done;}while(0)
    if(abort_flag&&*abort_flag)goto done;
    if(sceSysmoduleIsLoaded(SCE_SYSMODULE_HTTPS)!=0)NATIVE(sceSysmoduleLoadModule(SCE_SYSMODULE_HTTPS));
    stage="ssl-init";NATIVE(sceSslInit(1024*1024));ssl=1;
    stage="http-init";NATIVE(sceHttpInit(1024*1024));http=1;
    stage="verify";NATIVE(sceHttpsEnableOption(VT_NATIVE_VERIFY));
    stage="template";NATIVE(tpl=sceHttpCreateTemplate("VitaTwitch/1.34",SCE_HTTP_VERSION_1_1,0));
    NATIVE(sceHttpSetResolveTimeOut(tpl,3000000));NATIVE(sceHttpSetResolveRetry(tpl,1));
    NATIVE(sceHttpSetConnectTimeOut(tpl,5000000));NATIVE(sceHttpSetSendTimeOut(tpl,5000000));NATIVE(sceHttpSetRecvTimeOut(tpl,5000000));
    NATIVE(sceHttpSetAutoRedirect(tpl,SCE_HTTP_DISABLE));NATIVE(sceHttpSetCookieEnabled(tpl,SCE_HTTP_DISABLE));
    NATIVE(sceHttpSetResponseHeaderMaxSize(tpl,16384));
    stage="connection";NATIVE(conn=sceHttpCreateConnectionWithURL(tpl,url,SCE_HTTP_DISABLE));
    NATIVE(req=sceHttpCreateRequestWithURL(conn,body?SCE_HTTP_METHOD_POST:SCE_HTTP_METHOD_GET,url,body?strlen(body):0));
    if(api)NATIVE(sceHttpAddRequestHeader(req,"Client-Id",TWITCH_CLIENT_ID,SCE_HTTP_HEADER_OVERWRITE));
    if(oauth&&*oauth){snprintf(auth,sizeof(auth),"%s %s",(gql||identity)?"OAuth":"Bearer",oauth);NATIVE(sceHttpAddRequestHeader(req,"Authorization",auth,SCE_HTTP_HEADER_OVERWRITE));}
    NATIVE(sceHttpAddRequestHeader(req,"Accept-Encoding","identity",SCE_HTTP_HEADER_OVERWRITE));
    if(body)NATIVE(sceHttpAddRequestHeader(req,"Content-Type",mode==2?"application/x-www-form-urlencoded":mode==1?"application/json":"text/plain;charset=UTF-8",SCE_HTTP_HEADER_OVERWRITE));
    if(range)NATIVE(sceHttpAddRequestHeader(req,"Range",range,SCE_HTTP_HEADER_OVERWRITE));
    stage="send";if(abort_flag&&*abort_flag){rc=-1;goto done;}NATIVE(sceHttpSendRequest(req,body,body?(unsigned)strlen(body):0));
    NATIVE(sceHttpGetStatusCode(req,&code));*status=code;
    size_t limit=(api||identity)?2u*1024u*1024u:16u*1024u*1024u;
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
    stage="read";while(!(abort_flag&&*abort_flag)){
        int n=sceHttpReadData(req,chunk,sizeof(chunk));if(n<0){rc=n;goto done;}if(!n){rc=range&&out->size!=limit?-1:0;goto done;}
        if(out->size>limit||(size_t)n>limit-out->size||buf_append(out,chunk,(size_t)n)<0){rc=-1;goto done;}
    }rc=-1;
done:
    if(rc<0){int se=0;unsigned detail=0;if(req>=0)sceHttpsGetSslError(req,&se,&detail);
        LOGW("media native HTTPS: stage=%s rc=%08X ssl=%08X detail=%08X",stage,(unsigned)rc,(unsigned)se,detail);}
    else LOGI("media native HTTPS: HTTP %ld bytes=%u",*status,(unsigned)out->size);
    if(req>=0)sceHttpDeleteRequest(req);if(conn>=0)sceHttpDeleteConnection(conn);if(tpl>=0)sceHttpDeleteTemplate(tpl);
    if(http)sceHttpTerm();if(ssl)sceSslTerm();memset(auth,0,sizeof(auth));http_native_unlock();
    if(!out->data)buf_append(out,"",0);
#undef NATIVE
    return rc<0?-CURLE_SSL_CONNECT_ERROR:0;
}

int http_native_read(const char *url,const char *body,const char *oauth,int gql,buf_t *out,long *status,volatile int *abort_flag){
    return native_request(url,body,oauth,gql,0,NULL,NULL,out,status,abort_flag);
}
int http_native_clip_post(const char *url,const char *oauth,buf_t *out,long *status,volatile int *abort_flag){
    return native_request(url,"",oauth,0,1,NULL,NULL,out,status,abort_flag);
}
int http_native_identity(const char *url,const char *form,const char *oauth,buf_t *out,long *status,volatile int *abort_flag){
    return native_request(url,form,oauth,0,2,NULL,NULL,out,status,abort_flag);
}
int http_native_range(const char *url,unsigned long long start,size_t count,unsigned long long *total,buf_t *out,long *status,volatile int *abort_flag){
    if(!count||count>1024u*1024u||start>64ULL*1024*1024||!total)return -CURLE_BAD_FUNCTION_ARGUMENT;
    char range[80];snprintf(range,sizeof(range),"bytes=%llu-%llu",start,start+count-1);
    return native_request(url,NULL,NULL,0,0,range,total,out,status,abort_flag);
}
/* Prefer native verified transport after a proven CA-file incompatibility.
 * No changes to write/mutation requests; no unverified fallback. A failed
 * native read still allows a verified curl attempt. */
static int native_preferred;
int http_verified_read(CURL *c,int trust,const char *url,const char *body,struct curl_slist *headers,const char *oauth,int gql,buf_t *out,long *status,volatile int *abort_flag){
    *status=0;
    if(body&&(!gql||strcmp(url,"https://gql.twitch.tv/gql")||strstr(body,"mutation")))return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(abort_flag&&*abort_flag)return -CURLE_ABORTED_BY_CALLBACK;
    int preferred=__atomic_load_n(&native_preferred,__ATOMIC_RELAXED);
    if(preferred){
        int rc=http_native_read(url,body,oauth,gql,out,status,abort_flag);
        if(!rc||(abort_flag&&*abort_flag))return rc;
        if(trust!=CURLE_OK)return rc;
    }
    int rc=trust==CURLE_OK?http_request(c,url,body,headers,out,status,abort_flag):-trust;
    if((trust!=CURLE_OK||rc==-CURLE_SSL_CACERT_BADFILE)&&!*status&&!(abort_flag&&*abort_flag)&&!preferred){
        int ca_failure=trust==CURLE_SSL_CACERT_BADFILE||rc==-CURLE_SSL_CACERT_BADFILE;
        rc=http_native_read(url,body,oauth,gql,out,status,abort_flag);
        if(!rc&&ca_failure&&!__atomic_exchange_n(&native_preferred,1,__ATOMIC_RELAXED))
            LOGI("tls: verified native transport preferred for read-only requests after CA error 77");
    }
    return rc;
}
int http_media_get(CURL *c,int trust,const char *url,buf_t *out,long *status,volatile int *abort_flag){
    return http_verified_read(c,trust,url,NULL,NULL,NULL,0,out,status,abort_flag);
}
