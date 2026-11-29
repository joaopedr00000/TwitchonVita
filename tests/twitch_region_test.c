#include "twitch.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
    char out[1024],global[1024];
    assert(twitch_build_list_body(TW_LIST_TOP,"PT",out,sizeof(out))>0);
    assert(strstr(out,"options: {languages: [PT]}"));
    assert(twitch_build_list_body(TW_LIST_TOP,"ZH_HK",out,sizeof(out))>0);
    assert(strstr(out,"[ZH_HK]"));
    assert(twitch_build_list_body(TW_LIST_TOP,"",global,sizeof(global))>0);
    assert(!strstr(global,"languages:"));
    assert(twitch_build_list_body(TW_LIST_TOP,"PT]} invalid",out,sizeof(out))>0);
    assert(!strcmp(out,global));
    assert(twitch_build_list_body(TW_LIST_SEARCH,"PT",out,sizeof(out))>0);
    assert(strstr(out,"searchFor") && !strstr(out,"languages:"));
    assert(twitch_build_list_body(TW_LIST_FOLLOWED,"PT",out,sizeof(out))>0);
    assert(strstr(out,"followedLiveUsers") && !strstr(out,"languages:"));
    twitch_category_t categories[4];
    int count=twitch_parse_gql_categories("{\"data\":{\"games\":{\"edges\":[{\"node\":{\"id\":\"42\",\"name\":\"Test\",\"displayName\":\"Test Category\",\"slug\":\"test\"}}]}}}",categories,4);
    assert(count==1 && !strcmp(categories[0].id,"42") && !strcmp(categories[0].slug,"test"));
    assert(categories[0].art[0]);
    count=twitch_parse_categories("{\"data\":[{\"id\":\"42\",\"name\":\"Test\",\"box_art_url\":\"https://static-cdn.jtvnw.net/ttv-boxart/Test-{width}x{height}.jpg\"}]}",categories,4);
    assert(count==1 && strstr(categories[0].art,"144x192"));
    assert(twitch_parse_categories("{\"error\":\"Unauthorized\"}",categories,4)<0);
    twitch_stream_t streams[4]={0};
    for(int i=0;i<4;i++)streams[i].live=1;
    strcpy(streams[0].game,"Test Category");strcpy(streams[0].game_id,"42");
    strcpy(streams[1].game,"Test Category");strcpy(streams[1].game_id,"99");
    strcpy(streams[2].game,"Other");strcpy(streams[2].game_id,"42");
    strcpy(streams[3].game,"test category");
    assert(twitch_filter_category(streams,4,"42","Test Category")==3);
    assert(!strcmp(streams[1].game_id,"42"));
    assert(twitch_category_matches(&streams[2],"","Test Category"));
    assert(!twitch_category_matches(&streams[1],"","Test Category"));
    count=twitch_parse_category_streams("{\"data\":[{\"user_login\":\"one\",\"game_id\":\"42\",\"game_name\":\"Test Category\"},{\"user_login\":\"two\",\"game_id\":\"99\",\"game_name\":\"Other\"}]}",streams,4);
    assert(count==2 && twitch_filter_category(streams,count,"42","Test Category")==1);
    char error[160];
    count=twitch_parse_list("{\"data\":{\"game\":{\"streams\":{\"edges\":[{\"node\":{\"broadcaster\":{\"login\":\"one\"},\"game\":{\"id\":\"42\",\"displayName\":\"Test Category\"}}},{\"node\":{\"broadcaster\":{\"login\":\"two\"},\"game\":{\"id\":\"99\",\"displayName\":\"Other\"}}}]}}}}",TW_LIST_CATEGORY,streams,4,error,sizeof(error));
    assert(count==2 && twitch_filter_category(streams,count,"42","Test Category")==1);
    puts("PASS Explore language filters, GQL and Helix category parsing, strict category matching");
    return 0;
}
