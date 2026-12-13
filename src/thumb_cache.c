#include "thumb_cache.h"
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#include <openssl/sha.h>
#ifdef __vita__
#include <psp2/io/stat.h>
#define ROOT "ux0:data/VitaTwitch/thumb-v136"
#else
#include <sys/stat.h>
#define ROOT "/tmp/vt-thumb-cache-test"
#endif
#define SLOTS 128
#define CAP (256u*1024u)
#define TTL 180
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static int enabled;
static int key(const char *url,unsigned char hash[32]){
    if(!url||strlen(url)>512||strpbrk(url,"?#@\r\n"))return 0;
    const char *hosts[]={"https://static-cdn.jtvnw.net/","https://static-cdn.ttvnw.net/","https://clips-media-assets2.twitch.tv/"};
    int ok=0;for(unsigned i=0;i<sizeof(hosts)/sizeof(hosts[0]);i++)if(!strncmp(url,hosts[i],strlen(hosts[i])))ok=1;
    if(!ok)return 0;
    return SHA256((const unsigned char*)url,strlen(url),hash)!=NULL;
}
static void path(char *out,size_t n,unsigned slot,int temp){snprintf(out,n,ROOT "/%03u%s",slot,temp?".tmp":".bin");}
void vt_thumb_enable(int on){pthread_mutex_lock(&lock);enabled=!!on;pthread_mutex_unlock(&lock);}
void vt_thumb_clear(void){pthread_mutex_lock(&lock);char f[128];for(unsigned i=0;i<SLOTS;i++)for(int t=0;t<2;t++){path(f,sizeof(f),i,t);remove(f);}pthread_mutex_unlock(&lock);}
int vt_thumb_read(const char *url,buf_t *out){
    unsigned char hash[32],stored[32];if(!out||!key(url,hash))return 0;
    pthread_mutex_lock(&lock);int ok=0;char name[128];path(name,sizeof(name),hash[0]%SLOTS,0);
    FILE *f=enabled?fopen(name,"rb"):NULL;
    if(f){uint64_t stamp=0;uint32_t size=0;time_t now=time(NULL);
        if(fread(stored,1,32,f)==32&&!memcmp(hash,stored,32)&&fread(&stamp,8,1,f)==1&&fread(&size,4,1,f)==1&&size>=8&&size<=CAP&&now>0&&(uint64_t)now>=stamp&&(uint64_t)now-stamp<=TTL&&buf_reserve(out,(size_t)size+1)==0&&fread(out->data,1,size,f)==size&&fgetc(f)==EOF){
            out->size=size;out->data[size]=0;ok=1;
        }
        fclose(f);
    }
    pthread_mutex_unlock(&lock);return ok;
}
void vt_thumb_write(const char *url,const buf_t *in){
    unsigned char hash[32];if(!in||in->size<8||in->size>CAP||!key(url,hash))return;
    pthread_mutex_lock(&lock);time_t now=time(NULL);
    if(enabled&&now>0){
#ifdef __vita__
        sceIoMkdir(ROOT,0777);
#else
        mkdir(ROOT,0700);
#endif
        char name[128],tmp[128];path(name,sizeof(name),hash[0]%SLOTS,0);path(tmp,sizeof(tmp),hash[0]%SLOTS,1);
        FILE *f=fopen(tmp,"wb");if(f){uint64_t stamp=(uint64_t)now;uint32_t size=(uint32_t)in->size;
            int ok=fwrite(hash,1,32,f)==32&&fwrite(&stamp,8,1,f)==1&&fwrite(&size,4,1,f)==1&&fwrite(in->data,1,size,f)==size;
            if(fclose(f)!=0)ok=0;
            if(ok){remove(name);if(rename(tmp,name)!=0)remove(tmp);}else remove(tmp);
        }
    }
    pthread_mutex_unlock(&lock);
}
