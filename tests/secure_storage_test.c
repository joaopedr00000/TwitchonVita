#include "secure_storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    const char *p="/tmp/vt-vault-test.dat";
    auth_t a={0},b={0};strcpy(a.access,"sensitive-access-token");strcpy(a.refresh,"sensitive-refresh-token");
    remove(p);remove("/tmp/vt-vault-test.dat.tmp");
    assert(secure_storage_save(p,&a)<0);
    assert(secure_storage_unlock(p,"long test passphrase 123",1)==0);
    assert(secure_storage_save(p,&a)==0);
    unsigned char first[1024],second[1024];FILE *f=fopen(p,"rb");assert(f);
    size_t n=fread(first,1,sizeof(first),f);fclose(f);
    assert(n>sizeof(a));for(size_t i=0;i+strlen(a.access)<=n;i++)assert(memcmp(first+i,a.access,strlen(a.access)));
    assert(secure_storage_save(p,&a)==0);
    f=fopen(p,"rb");assert(f);assert(fread(second,1,sizeof(second),f)==n);fclose(f);
    assert(memcmp(first+24,second+24,12)!=0);
    secure_storage_lock();assert(secure_storage_load(p,&b)<0);
    assert(secure_storage_unlock(p,"wrong test passphrase",0)<0);
    assert(secure_storage_unlock(p,"long test passphrase 123",0)==0);
    assert(secure_storage_load(p,&b)==0&&!memcmp(&a,&b,sizeof(a)));
    f=fopen(p,"r+b");assert(f);assert(fseek(f,40,SEEK_SET)==0);int c=fgetc(f);assert(c!=EOF);
    assert(fseek(f,40,SEEK_SET)==0&&fputc(c^1,f)!=EOF);fclose(f);
    assert(secure_storage_load(p,&b)<0&&!b.access[0]);
    secure_storage_lock();assert(secure_storage_unlock(p,"long test passphrase 123",0)<0);
    remove(p);return 0;
}
