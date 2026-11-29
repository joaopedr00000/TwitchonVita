#include "net_policy.h"
#include <assert.h>
int main(void){
    assert(net_policy_allows("https://api.twitch.tv/helix/users"));
    assert(net_policy_allows("https://cdn.7tv.app/emote/id/1x.png"));
    assert(!net_policy_allows("http://api.twitch.tv/"));
    assert(!net_policy_allows("https://api.twitch.tv.evil.example/"));
    assert(!net_policy_allows("https://evil.example@api.twitch.tv/"));
    assert(!net_policy_allows("https://api.twitch.tv:443/"));
    assert(!net_policy_allows("https://api.twitch.tv\\evil.example/"));
    net_policy_set_services(VT_EXT_BTTV);
    assert(!net_policy_allows("https://7tv.io/v3/emote-sets/global"));
    assert(net_policy_allows("https://api.betterttv.net/3/cached/emotes/global"));
    assert(!net_policy_allows("https://api.frankerfacez.com/v1/set/global"));
    net_policy_set_services(0);assert(net_policy_allows("https://usher.ttvnw.net/api/channel/hls/test.m3u8"));
    return 0;
}
