#include "net_policy.h"
#include <string.h>
static unsigned services=VT_EXT_ALL;
void net_policy_set_services(unsigned mask){__atomic_store_n(&services,mask&VT_EXT_ALL,__ATOMIC_RELAXED);}
unsigned net_policy_services(void){return __atomic_load_n(&services,__ATOMIC_RELAXED);}
static int domain(const char *host,size_t n,const char *base){
    size_t k=strlen(base);
    return n>=k&&!memcmp(host+n-k,base,k)&&(n==k||host[n-k-1]=='.');
}
int net_policy_allows(const char *url){
    if(!url||strncmp(url,"https://",8)||strlen(url)>16383)return 0;
    for(const unsigned char *p=(const unsigned char*)url;*p;p++)if(*p<=32||*p==127||*p=='\\')return 0;
    const char *h=url+8;size_t n=strcspn(h,"/?#");
    if(!n||n>253||h[0]=='.'||h[n-1]=='.')return 0;
    for(size_t i=0;i<n;i++){
        char a=h[i];if(!((a>='a'&&a<='z')||(a>='0'&&a<='9')||a=='.'||a=='-'))return 0;
        if(a=='.'&&i&&h[i-1]=='.')return 0;
    }
    if(domain(h,n,"twitch.tv")||domain(h,n,"ttvnw.net")||domain(h,n,"jtvnw.net")||
       domain(h,n,"twitchcdn.net")||domain(h,n,"cloudfront.net"))return 1;
    unsigned m=net_policy_services();
    if(domain(h,n,"7tv.io")||domain(h,n,"7tv.app"))return !!(m&VT_EXT_7TV);
    if(domain(h,n,"betterttv.net"))return !!(m&VT_EXT_BTTV);
    if(domain(h,n,"frankerfacez.com"))return !!(m&VT_EXT_FFZ);
    return 0;
}
