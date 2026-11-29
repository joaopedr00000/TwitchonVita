#include "tls_trust.h"
#include "vt_ca_bundle.h"
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/err.h>
#include <string.h>
#include <stdio.h>
#ifdef __vita__
#include "log.h"
#endif

/* Parse one PEM certificate at a time rather than requiring OpenSSL to
 * materialize the entire Mozilla bundle as an X509_INFO stack. The bundle
 * is immutable; unsupported roots may be skipped, never replaced with
 * untrusted certificates. A peer still needs a valid chain to a loaded CA. */
static CRYPTO_ONCE ca_once=CRYPTO_ONCE_STATIC_INIT;
static X509_STORE *ca_store;
static int ca_count,ca_skipped;
static void init_ca_store(void){
    static const char begin[]="-----BEGIN CERTIFICATE-----";
    static const char end[]="-----END CERTIFICATE-----";
    const char *cursor=(const char*)vt_ca_bundle;
    X509_STORE *store=X509_STORE_new();
    if(!store)return;
    while((cursor=strstr(cursor,begin))!=NULL){
        const char *tail=strstr(cursor,end);
        if(!tail)break;
        size_t len=(size_t)(tail-cursor)+sizeof(end)-1;
        BIO *bio=len<=16384?BIO_new_mem_buf(cursor,(int)len):NULL;
        X509 *cert=bio?PEM_read_bio_X509(bio,NULL,NULL,NULL):NULL;
        if(cert){
            if(X509_STORE_add_cert(store,cert)==1)ca_count++;
            else ca_skipped++;
        }else ca_skipped++;
        X509_free(cert);BIO_free(bio);ERR_clear_error();
        cursor=tail+sizeof(end)-1;
    }
    if(ca_count==0){X509_STORE_free(store);return;}
    ca_store=store;
}
CURLcode vt_tls_install_ca(void *ctx){
    if(!ctx||sizeof(vt_ca_bundle)<2)return CURLE_SSL_CACERT_BADFILE;
    if(!CRYPTO_THREAD_run_once(&ca_once,init_ca_store)||!ca_store)return CURLE_SSL_CACERT_BADFILE;
    if(X509_STORE_up_ref(ca_store)!=1)return CURLE_OUT_OF_MEMORY;
    SSL_CTX_set_cert_store((SSL_CTX*)ctx,ca_store);
#ifdef __vita__
    LOGI("tls: embedded CA roots loaded=%d skipped=%d",ca_count,ca_skipped);
#endif
    return CURLE_OK;
}
#if defined(__vita__) || defined(VT_TLS_FORCE_CALLBACK) || LIBCURL_VERSION_NUM < 0x074D00
static CURLcode trust_callback(CURL *c,void *ctx,void *unused){
    (void)c;(void)unused;return vt_tls_install_ca(ctx);
}
#endif
CURLcode vt_tls_configure(CURL *c)
{
    if(!c||sizeof(vt_ca_bundle)<2)return CURLE_SSL_CACERT_BADFILE;
    /* The host build with CAINFO_BLOB does not need backend introspection. */
#if defined(__vita__) || defined(VT_TLS_FORCE_CALLBACK) || LIBCURL_VERSION_NUM < 0x074D00
    const curl_version_info_data *info=curl_version_info(CURLVERSION_NOW);
#endif
#ifdef __vita__
    LOGI("tls: curl=%s backend=%s embedded_ca_bytes=%u",info?info->version:"?",info&&info->ssl_version?info->ssl_version:"?",(unsigned)(sizeof(vt_ca_bundle)-1));
#endif
    CURLcode rc;
#define OPT(k,v) do{rc=curl_easy_setopt(c,k,v);if(rc!=CURLE_OK){ \
    return rc;} }while(0)
    OPT(CURLOPT_SSL_VERIFYPEER,1L);
    OPT(CURLOPT_SSL_VERIFYHOST,2L);
    OPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPT(CURLOPT_CAINFO,(char*)NULL);
    OPT(CURLOPT_CAPATH,(char*)NULL);
#if !defined(__vita__) && !defined(VT_TLS_FORCE_CALLBACK) && LIBCURL_VERSION_NUM >= 0x074D00
    /* CAINFO_BLOB supersedes filesystem CAINFO; avoids Vita/newlib BIO path
     * failures before SSL_CTX_FUNCTION is called. Static bundle lifetime. */
    struct curl_blob ca={(void*)vt_ca_bundle,sizeof(vt_ca_bundle)-1,CURL_BLOB_NOCOPY};
    OPT(CURLOPT_CAINFO_BLOB,&ca);
#else
    if(!info||!info->ssl_version||strncmp(info->ssl_version,"OpenSSL/",8)!=0)return CURLE_NOT_BUILT_IN;
    /* Explicit in-memory store avoids Vita filesystem CA lookup (curl 77). */
    OPT(CURLOPT_SSL_CTX_FUNCTION,trust_callback);
#endif
#undef OPT
    return CURLE_OK;
}
