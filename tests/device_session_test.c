#include "device_session.h"
#include "secure_storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char safe[40];static int fail_read,fail_write;
int vt_test_safe_read(void *p,unsigned n){if(fail_read||n!=sizeof(safe))return -1;memcpy(p,safe,n);return 0;}
int vt_test_safe_write(void *p,unsigned n){if(fail_write||n!=sizeof(safe))return -1;memcpy(safe,p,n);return 0;}
int main(void){
    const char *path="/tmp/vt-device-session-test.dat";
    auth_t a={0},b={0};strcpy(a.access,"test-access-credential");strcpy(a.refresh,"test-refresh-credential");
    remove(path);remove("/tmp/vt-device-session-test.dat.tmp");
    fail_write=1;assert(device_session_save(path,&a)<0);assert(!fopen(path,"rb"));fail_write=0;
    assert(device_session_save(path,&a)==0&&!secure_storage_ready());
    unsigned char key[40];memcpy(key,safe,sizeof(key));
    FILE *f=fopen(path,"rb");assert(f);unsigned char data[1024];size_t n=fread(data,1,sizeof(data),f);fclose(f);
    assert(n>sizeof(a));for(size_t i=0;i+strlen(a.access)<=n;i++)assert(memcmp(data+i,a.access,strlen(a.access)));
    for(size_t i=0;i+32<=n;i++)assert(memcmp(data+i,key+8,32));
    assert(device_session_load(path,&b)==0&&!memcmp(&a,&b,sizeof(a))&&!secure_storage_ready());
    fail_read=1;assert(device_session_load(path,&b)<0&&!b.access[0]);fail_read=0;
    memset(safe,0,sizeof(safe));assert(device_session_save(path,&a)<0);memcpy(safe,key,sizeof(key));
    safe[8]^=1;assert(device_session_load(path,&b)<0&&!b.access[0]);memcpy(safe,key,sizeof(key));
    f=fopen(path,"r+b");assert(f);assert(fseek(f,40,SEEK_SET)==0);int c=fgetc(f);assert(c!=EOF);assert(fseek(f,40,SEEK_SET)==0&&fputc(c^1,f)!=EOF);fclose(f);
    assert(device_session_load(path,&b)<0&&!b.access[0]);
    assert(device_session_delete(path)==0);assert(!fopen(path,"rb"));assert(device_session_load(path,&b)<0);
    assert(device_session_save(path,&a)==0);assert(memcmp(safe,key,sizeof(key)));
    assert(device_session_delete(path)==0);
    puts("PASS automatic encrypted session, separate key, corruption, unavailable backend, deletion");
    return 0;
}
