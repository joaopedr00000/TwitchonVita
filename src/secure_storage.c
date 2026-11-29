#include "secure_storage.h"
#include <openssl/evp.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#ifdef __vita__
#include <psp2/kernel/rng.h>
#endif

#define SALT_LEN 16
#define NONCE_LEN 12
#define TAG_LEN 16
#define KEY_LEN 32
#define ITERATIONS 600000
#define HEADER_LEN (8+SALT_LEN+NONCE_LEN)
#define FILE_LEN (HEADER_LEN+sizeof(auth_t)+TAG_LEN)
static const unsigned char magic[8]={'V','T','A','U','T','H',1,0};
static unsigned char key[KEY_LEN], salt[SALT_LEN];
static int ready;

void secure_storage_wipe(void *p,size_t n){if(p&&n)OPENSSL_cleanse(p,n);}
void secure_storage_lock(void){ready=0;secure_storage_wipe(key,sizeof(key));secure_storage_wipe(salt,sizeof(salt));}
int secure_storage_ready(void){return ready;}

static int random_bytes(unsigned char *p,int n){
#ifdef __vita__
    return sceKernelGetRandomNumber(p,(unsigned)n)==0?0:-1;
#else
    return RAND_bytes(p,n)==1?0:-1;
#endif
}
static int auth_valid(const auth_t *a){
    return a->access[0]&&memchr(a->access,0,sizeof(a->access))&&
        memchr(a->refresh,0,sizeof(a->refresh))&&memchr(a->user_id,0,sizeof(a->user_id))&&
        memchr(a->login,0,sizeof(a->login))&&memchr(a->display,0,sizeof(a->display))&&
        memchr(a->avatar,0,sizeof(a->avatar));
}
static int read_record(const char *path,unsigned char *record){
    FILE *f=fopen(path,"rb");if(!f)return errno==ENOENT?1:-1;
    int ok=fread(record,1,FILE_LEN,f)==FILE_LEN&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);
    return ok&&CRYPTO_memcmp(record,magic,sizeof(magic))==0?0:-1;
}
static int decrypt_record(const unsigned char *r,auth_t *out){
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();auth_t tmp={0};int n=0,total=0,ok=0;
    if(!c||CRYPTO_memcmp(r+8,salt,SALT_LEN))goto done;
    if(EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),NULL,NULL,NULL)!=1||
       EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_IVLEN,NONCE_LEN,NULL)!=1||
       EVP_DecryptInit_ex(c,NULL,NULL,key,r+8+SALT_LEN)!=1||
       EVP_DecryptUpdate(c,NULL,&n,r,HEADER_LEN)!=1||
       EVP_DecryptUpdate(c,(unsigned char*)&tmp,&n,r+HEADER_LEN,sizeof(tmp))!=1)goto done;
    total=n;
    if(EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,TAG_LEN,(void*)(r+HEADER_LEN+sizeof(tmp)))!=1||
       EVP_DecryptFinal_ex(c,(unsigned char*)&tmp+total,&n)!=1||
       total+n!=(int)sizeof(tmp)||!auth_valid(&tmp))goto done;
    *out=tmp;ok=1;
done:
    if(!ok)secure_storage_wipe(out,sizeof(*out));
    secure_storage_wipe(&tmp,sizeof(tmp));EVP_CIPHER_CTX_free(c);return ok?0:-1;
}
int secure_storage_unlock(const char *path,const char *password,int create){
    unsigned char r[FILE_LEN];auth_t tmp={0};int rc=-1;
    secure_storage_lock();
    if(!password||strlen(password)<12||strlen(password)>192)return -1;
    int found=read_record(path,r);
    if(found==0)memcpy(salt,r+8,SALT_LEN);
    else if(found==1&&create){if(random_bytes(salt,SALT_LEN)<0)goto done;}
    else goto done;
    if(PKCS5_PBKDF2_HMAC(password,(int)strlen(password),salt,SALT_LEN,ITERATIONS,EVP_sha256(),KEY_LEN,key)!=1)goto done;
    if(found==0&&decrypt_record(r,&tmp)<0)goto done;
    ready=1;rc=0;
done:
    secure_storage_wipe(&tmp,sizeof(tmp));secure_storage_wipe(r,sizeof(r));
    if(rc<0)secure_storage_lock();
    return rc;
}
/* Device-mode records use a different file and an independent random key.
 * Never replace an active password vault key. */
int secure_storage_open_device(const char *path,const unsigned char device_key[32],int create){
    unsigned char r[FILE_LEN];auth_t tmp={0};int rc=-1;
    if(ready||!device_key)return -1;
    int found=read_record(path,r);
    if(found==0)memcpy(salt,r+8,SALT_LEN);
    else if(found==1&&create){if(random_bytes(salt,SALT_LEN)<0)goto done;}
    else goto done;
    memcpy(key,device_key,KEY_LEN);
    if(found==0&&decrypt_record(r,&tmp)<0)goto done;
    ready=1;rc=0;
done:
    secure_storage_wipe(&tmp,sizeof(tmp));secure_storage_wipe(r,sizeof(r));
    if(rc<0)secure_storage_lock();
    return rc;
}
int secure_storage_load(const char *path,auth_t *out){
    unsigned char r[FILE_LEN];int rc=-1;
    secure_storage_wipe(out,sizeof(*out));
    if(ready&&read_record(path,r)==0)rc=decrypt_record(r,out);
    secure_storage_wipe(r,sizeof(r));return rc;
}
int secure_storage_save(const char *path,const auth_t *in){
    unsigned char r[FILE_LEN];char tmp_path[512];EVP_CIPHER_CTX *c=NULL;
    int n=0,total=0,rc=-1;auth_t check={0};FILE *f=NULL;
    if(!ready||!auth_valid(in))return -1;
    int k=snprintf(tmp_path,sizeof(tmp_path),"%s.tmp",path);
    if(k<0||k>=(int)sizeof(tmp_path))return -1;
    memcpy(r,magic,8);memcpy(r+8,salt,SALT_LEN);
    if(random_bytes(r+8+SALT_LEN,NONCE_LEN)<0)goto done;
    c=EVP_CIPHER_CTX_new();
    if(!c||EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),NULL,NULL,NULL)!=1||
       EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_IVLEN,NONCE_LEN,NULL)!=1||
       EVP_EncryptInit_ex(c,NULL,NULL,key,r+8+SALT_LEN)!=1||
       EVP_EncryptUpdate(c,NULL,&n,r,HEADER_LEN)!=1||
       EVP_EncryptUpdate(c,r+HEADER_LEN,&n,(const unsigned char*)in,sizeof(*in))!=1)goto done;
    total=n;
    if(EVP_EncryptFinal_ex(c,r+HEADER_LEN+total,&n)!=1||total+n!=(int)sizeof(*in)||
       EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,TAG_LEN,r+HEADER_LEN+sizeof(*in))!=1)goto done;
    f=fopen(tmp_path,"wb");if(!f)goto done;
    int ok=fwrite(r,1,sizeof(r),f)==sizeof(r)&&fflush(f)==0;
    if(fclose(f)!=0)ok=0;
    f=NULL;
    if(!ok||secure_storage_load(tmp_path,&check)<0||CRYPTO_memcmp(&check,in,sizeof(check)))goto done;
    if(rename(tmp_path,path)!=0)goto done;
    if(secure_storage_load(path,&check)<0||CRYPTO_memcmp(&check,in,sizeof(check)))goto done;
    rc=0;
done:
    if(f)fclose(f);
    if(rc<0)remove(tmp_path);
    EVP_CIPHER_CTX_free(c);secure_storage_wipe(&check,sizeof(check));secure_storage_wipe(r,sizeof(r));
    return rc;
}
