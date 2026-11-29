#include "device_session.h"
#include "secure_storage.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#ifdef __vita__
#include <psp2/apputil.h>
#include <psp2/kernel/rng.h>
static int platform_read(void *p,unsigned n){return sceAppUtilLoadSafeMemory(p,n,0)<0?-1:0;}
static int platform_write(void *p,unsigned n){return sceAppUtilSaveSafeMemory(p,n,0)<0?-1:0;}
static int random_key(unsigned char *p){return sceKernelGetRandomNumber(p,32)==0?0:-1;}
#else
/* Host test supplies a fake independent safe-memory backend. */
extern int vt_test_safe_read(void *p,unsigned n);
extern int vt_test_safe_write(void *p,unsigned n);
#define platform_read vt_test_safe_read
#define platform_write vt_test_safe_write
static int random_key(unsigned char *p){return RAND_bytes(p,32)==1?0:-1;}
#endif
#define RECORD_SIZE 40
static const unsigned char magic[8]={'V','T','D','E','V','K',1,0};
static int uniform(const unsigned char *p,unsigned n,unsigned char v){
    for(unsigned i=0;i<n;i++)if(p[i]!=v)return 0;
    return 1;
}
static int key_open(const char *path,int create){
    unsigned char record[RECORD_SIZE]={0},check[RECORD_SIZE]={0};
    int rc=-1;
    if(secure_storage_ready())return -1;
    if(platform_read(record,sizeof(record))<0)goto done;
    if(CRYPTO_memcmp(record,magic,sizeof(magic))){
        if(!create||(!uniform(record,sizeof(record),0)&&!uniform(record,sizeof(record),255)))goto done;
        /* Never regenerate a missing key for an existing encrypted record. */
        FILE *f=fopen(path,"rb");if(f){fclose(f);goto done;}
        if(errno!=ENOENT)goto done;
        memcpy(record,magic,sizeof(magic));
        if(random_key(record+8)<0||platform_write(record,sizeof(record))<0||
           platform_read(check,sizeof(check))<0||CRYPTO_memcmp(record,check,sizeof(record)))goto done;
    }
    if(uniform(record+8,32,0)||uniform(record+8,32,255))goto done;
    rc=secure_storage_open_device(path,record+8,create);
done:
    secure_storage_wipe(record,sizeof(record));secure_storage_wipe(check,sizeof(check));
    return rc;
}
int device_session_load(const char *path,auth_t *out){
    if(!out)return -1;
    secure_storage_wipe(out,sizeof(*out));
    if(key_open(path,0)<0)return -1;
    int rc=secure_storage_load(path,out);secure_storage_lock();return rc;
}
int device_session_save(const char *path,const auth_t *in){
    if(!in||key_open(path,1)<0)return -1;
    int rc=secure_storage_save(path,in);secure_storage_lock();return rc;
}
static int remove_if_present(const char *path){
    if(remove(path)==0||errno==ENOENT)return 0;
    return -1;
}
int device_session_delete(const char *path){
    char temp[512];int n=snprintf(temp,sizeof(temp),"%s.tmp",path);
    if(n<0||n>=(int)sizeof(temp))return -1;
    /* Erase ciphertext first; do not strand data by deleting its key early. */
    if(remove_if_present(path)<0||remove_if_present(temp)<0)return -1;
    unsigned char zero[RECORD_SIZE]={0},check[RECORD_SIZE]={0};
    int rc=platform_write(zero,sizeof(zero))==0&&platform_read(check,sizeof(check))==0&&
        !CRYPTO_memcmp(zero,check,sizeof(zero))?0:-1;
    secure_storage_wipe(check,sizeof(check));return rc;
}
