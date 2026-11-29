#ifndef VT_NET_POLICY_H
#define VT_NET_POLICY_H
enum { VT_EXT_7TV=1, VT_EXT_BTTV=2, VT_EXT_FFZ=4, VT_EXT_ALL=7 };
void net_policy_set_services(unsigned mask);
unsigned net_policy_services(void);
int net_policy_allows(const char *url);
#endif
