#include "tls_trust.h"
#include "vt_ca_bundle.h"
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/err.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <string.h>
#include <stdio.h>
#ifdef __vita__
#include "log.h"
#include <psp2/kernel/rng.h>
#endif

/* Vita/newlib may not expose the OS entropy sources OpenSSL expects.
 * Seed from the kernel CSPRNG; do not substitute timestamps or rand().
 * Each calling thread gets a chance to instantiate its OpenSSL DRBG. */
int vt_tls_seed(void){
#ifdef __vita__
    unsigned char entropy[64];
    int rc=sceKernelGetRandomNumber(entropy,sizeof(entropy));
    if(rc!=0){OPENSSL_cleanse(entropy,sizeof(entropy));LOGE("TLS kernel RNG rc=%08X",(unsigned)rc);return -1;}
    ERR_clear_error();
    RAND_seed(entropy,sizeof(entropy));
    OPENSSL_cleanse(entropy,sizeof(entropy));
    int ok=RAND_status();
    if(ok!=1)LOGE("TLS RNG not ready openssl=%08lX",ERR_peek_last_error());
    return ok==1?0:-1;
#else
    return RAND_status()==1?0:-1;
#endif
}

/* Avoid cross-context reference counting on the Vita OpenSSL port.
 * Import roots incrementally into the SSL_CTX's own certificate store.
 * A failed import never authorizes an untrusted peer. */
CURLcode vt_tls_install_ca(void *ctx){
    if(!ctx||sizeof(vt_ca_bundle)<2)return CURLE_SSL_CACERT_BADFILE;
    X509_STORE *store=SSL_CTX_get_cert_store((SSL_CTX*)ctx);
    if(!store)return CURLE_OUT_OF_MEMORY;
    static const char begin[]="-----BEGIN CERTIFICATE-----";
    static const char end[]="-----END CERTIFICATE-----";
    const char *cursor=(const char*)vt_ca_bundle;
    int count=0,skipped=0;
    while((cursor=strstr(cursor,begin))!=NULL){
        const char *tail=strstr(cursor,end);
        if(!tail)break;
        size_t len=(size_t)(tail-cursor)+sizeof(end)-1;
        BIO *bio=len<=16384?BIO_new_mem_buf(cursor,(int)len):NULL;
        X509 *cert=bio?PEM_read_bio_X509(bio,NULL,NULL,NULL):NULL;
        if(cert){
            if(X509_STORE_add_cert(store,cert)==1)count++;
            else {
                unsigned long e=ERR_peek_last_error();
                if(ERR_GET_LIB(e)==ERR_LIB_X509&&ERR_GET_REASON(e)==X509_R_CERT_ALREADY_IN_HASH_TABLE)count++;
                else skipped++;
            }
        }else skipped++;
        X509_free(cert);BIO_free(bio);ERR_clear_error();
        cursor=tail+sizeof(end)-1;
    }
#ifdef __vita__
    LOGI("tls: context CA roots loaded=%d skipped=%d",count,skipped);
#else
    (void)skipped;
#endif
    return count?CURLE_OK:CURLE_SSL_CACERT_BADFILE;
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
