#include "i18n.h"
#include "twitch.h"
#include "ad_policy.h"
#include "json.h"
#include "log.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef VT_NO_NET
#include "http.h"
#include "tls_trust.h"
#include <psp2/kernel/threadmgr.h>
#endif

int twitch_sanitize_login(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    for (; *in && n + 1 < cap; in++) {
        char c = (char)tolower((unsigned char)*in);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')
            out[n++] = c;
    }
    out[n] = 0;
    return (int)n;
}

int twitch_json_escape(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        char tmp[8];
        const char *rep = NULL;
        if (c == '"') rep = "\\\"";
        else if (c == '\\') rep = "\\\\";
        else if (c == '\n') rep = "\\n";
        else if (c == '\r') rep = "\\r";
        else if (c == '\t') rep = "\\t";
        else if (c < 0x20) { snprintf(tmp, sizeof(tmp), "\\u%04x", c); rep = tmp; }
        if (rep) {
            size_t l = strlen(rep);
            if (n + l + 1 > cap) return -1;
            memcpy(out + n, rep, l);
            n += l;
        } else {
            if (n + 2 > cap) return -1;
            out[n++] = (char)c;
        }
    }
    out[n] = 0;
    return (int)n;
}

int twitch_channel_url(const char *login, char *out, size_t cap)
{
    if (!login || !*login || !out || !cap || strlen(login) > 25) return -1;
    for (const unsigned char *p=(const unsigned char *)login;*p;p++)
        if (!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='_')) return -1;
    int n=snprintf(out,cap,"https://www.twitch.tv/%s",login);
    return n>=0 && (size_t)n<cap?0:-1;
}

/* VOD and live Usher endpoints use different names for the signed token.
 * Arguments are URL-escaped by the caller. Never log this complete URL. */
int twitch_build_vod_url(const char *id,const char *token,const char *sig,unsigned nonce,char *out,size_t cap){
    if(!id||!*id||strlen(id)>31||strspn(id,"0123456789")!=strlen(id)||!token||!*token||!sig||!*sig||!out||!cap)return -1;
    int n=snprintf(out,cap,"https://usher.ttvnw.net/vod/v2/%s.m3u8?platform=web&p=%u&allow_source=true&allow_audio_only=false&playlist_include_framerate=true&multigroup_video=true&supported_codecs=h264&nauth=%s&nauthsig=%s",id,nonce%1000000,token,sig);
    return n>0&&(size_t)n<cap?0:-1;
}
/* Classify error responses rather than logging arbitrary server text or tokens. */
const char *twitch_vod_rejection(const char *body){
    json_t *r=body?json_parse(body):NULL;
    char lower[1024];
    snprintf(lower,sizeof(lower),"%s %s %s %s",
        json_str(r,"0.error",""),json_str(r,"0.message",""),
        json_str(r,"error",""),json_str(r,"message",""));
    for(size_t i=0;lower[i];i++)lower[i]=(char)tolower((unsigned char)lower[i]);
    const char *code=json_str(r,"0.error_code",json_str(r,"error_code",""));
    const char *why=strstr(lower,"subscriber")||strstr(lower,"subscription")?"SUBSCRIPTION":
        !strcmp(code,"vod_manifest_restricted")||!strcmp(code,"unauthorized_entitlements")?"DENIED":
        strstr(lower,"geo")||strstr(lower,"region")?"REGION":
        strstr(lower,"expired")?"EXPIRED":
        strstr(lower,"signature")?"SIGNATURE":
        strstr(lower,"token")||strstr(lower,"nauth")?"TOKEN":
        strstr(lower,"not found")||strstr(lower,"unavailable")?"UNAVAILABLE":
        strstr(lower,"forbidden")||strstr(lower,"denied")?"DENIED":"UNKNOWN";
    json_free(r);return why;
}
/* A bare HTTP 403 does not establish a subscriber restriction. */
const char *twitch_vod_access_message(const char *reason){
    static const char *const subscriber[VT_LANG_COUNT]={
        "This video is available to channel subscribers only.",
        "Este vídeo solo está disponible para los suscriptores del canal.",
        "Este vídeo está disponível apenas para inscritos no canal.",
        "Cette vidéo est réservée aux abonnés de la chaîne.",
        "Questo video è disponibile solo per gli abbonati al canale.",
        "Dieses Video ist nur für Kanalabonnenten verfügbar.",
        "Это видео доступно только платным подписчикам канала.",
        "Video ini hanya tersedia untuk pelanggan berlangganan kanal.",
        "Available lang ang video na ito sa mga subscriber ng channel.",
        "Kini nga video para lamang sa mga subscriber sa channel.",
        "Deze video is alleen beschikbaar voor abonnees van het kanaal.",
        "Ten film jest dostępny tylko dla subskrybentów kanału.",
        "Bu video yalnızca kanal abonelerine açıktır.",
        "Це відео доступне лише платним підписникам каналу.",
        "Den här videon är endast tillgänglig för kanalens prenumeranter.",
        "この動画はチャンネルのサブスクライバー限定です。",
        "이 동영상은 채널 유료 구독자만 볼 수 있습니다.",
        "此视频仅限频道付费订阅者观看。",
        "此影片僅供頻道付費訂閱者觀看。"
    };
    static const char *const denied[VT_LANG_COUNT]={
        "Unable to access this video. Check your account or video availability.",
        "No se puede acceder al vídeo. Comprueba tu cuenta o su disponibilidad.",
        "Não foi possível acessar este vídeo. Verifique sua conta ou a disponibilidade do vídeo.",
        "Impossible d'accéder à cette vidéo. Vérifiez votre compte ou sa disponibilité.",
        "Impossibile accedere al video. Verifica il tuo account o la disponibilità.",
        "Kein Zugriff auf dieses Video. Prüfe dein Konto oder die Verfügbarkeit.",
        "Нет доступа к видео. Проверьте аккаунт или доступность видео.",
        "Video tidak dapat diakses. Periksa akun atau ketersediaan video.",
        "Hindi ma-access ang video. Suriin ang account o availability nito.",
        "Dili ma-access ang video. Susiha ang account o pagkaanaa niini.",
        "Geen toegang tot deze video. Controleer je account of de beschikbaarheid.",
        "Brak dostępu do filmu. Sprawdź konto lub dostępność filmu.",
        "Videoya erişilemiyor. Hesabını veya videonun erişilebilirliğini kontrol et.",
        "Немає доступу до відео. Перевірте акаунт або доступність відео.",
        "Videon kan inte nås. Kontrollera ditt konto eller videons tillgänglighet.",
        "動画にアクセスできません。アカウントや公開状況を確認してください。",
        "동영상에 접근할 수 없습니다. 계정 또는 동영상 공개 상태를 확인하세요.",
        "无法访问此视频。请检查账号或视频是否可用。",
        "無法存取此影片。請檢查帳號或影片是否可用。"
    };
    static const char *const possible[VT_LANG_COUNT]={
        "Unable to access this video. It may be exclusive to channel subscribers (subs).",
        "No se pudo acceder al vídeo. Puede ser exclusivo para suscriptores del canal.",
        "Não foi possível acessar este vídeo. Talvez ele seja exclusivo para inscritos (subs) do canal.",
        "Impossible d'accéder à cette vidéo. Elle est peut-être réservée aux abonnés de la chaîne.",
        "Impossibile accedere al video. Potrebbe essere riservato agli abbonati al canale.",
        "Kein Zugriff auf dieses Video. Es könnte nur für Kanalabonnenten verfügbar sein.",
        "Нет доступа к видео. Возможно, оно доступно только платным подписчикам канала.",
        "Video tidak dapat diakses. Mungkin khusus untuk pelanggan kanal.",
        "Hindi ma-access ang video. Maaaring para lang ito sa mga subscriber ng channel.",
        "Dili ma-access ang video. Basin para lamang kini sa mga subscriber sa channel.",
        "Geen toegang tot deze video. Mogelijk alleen voor abonnees van het kanaal.",
        "Brak dostępu do filmu. Może być dostępny tylko dla subskrybentów kanału.",
        "Videoya erişilemiyor. Yalnızca kanal abonelerine özel olabilir.",
        "Немає доступу до відео. Можливо, воно лише для платних підписників каналу.",
        "Videon kan inte nås. Den kan vara reserverad för kanalens prenumeranter.",
        "動画にアクセスできません。チャンネルのサブスクライバー限定の可能性があります。",
        "동영상에 접근할 수 없습니다. 채널 유료 구독자 전용일 수 있습니다.",
        "无法访问此视频。可能仅限频道付费订阅者观看。",
        "無法存取此影片。可能僅供頻道付費訂閱者觀看。"
    };
    int lang=vt_lang_current();
    if(lang<0||lang>=VT_LANG_COUNT)lang=0;
    if(reason&&!strcmp(reason,"SUBSCRIPTION"))return subscriber[lang];
    if(!reason||!strcmp(reason,"DENIED")||!strcmp(reason,"UNKNOWN"))return possible[lang];
    return denied[lang];
}
int twitch_video_subscriber_type(const char *type){
    if(!type)return 0;
    char key[80];size_t len=strlen(type);
    if(len>=sizeof(key))return 0;
    for(size_t i=0;i<=len;i++)key[i]=(char)toupper((unsigned char)type[i]);
    return !strcmp(key,"SUB_ONLY_LIVE")||!strcmp(key,"SUB_ONLY_VOD")||
        !strcmp(key,"SUBSCRIBER_ONLY")||!strcmp(key,"SUB_ONLY")||
        !strcmp(key,"SUBS_ONLY")||!strcmp(key,"SUBSCRIBERS_ONLY")||
        !strcmp(key,"SUBSCRIBERS ONLY")||!strcmp(key,"SUBSCRIBER ONLY");
}
/* Read only explicit restriction metadata; missing fields and unrelated
 * GraphQL errors are not evidence of a subscription. Keep positive results
 * across independent current/legacy queries, verifying each returned video ID. */
/* Pagination is provider-specific. Never invent a cursor from an item ID. */
int twitch_parse_media_cursor(const char *body,int source,int kind,char *next,size_t cap){
    if(!next||!cap)return -1;
    next[0]=0;
    json_t *root=body?json_parse(body):NULL;
    const char *cur="";
    int rc=0;
    if(source==VT_MEDIA_HELIX){
        json_t *a=json_get(root,"data");
        if(!a||a->type!=JSON_ARRAY)rc=-1;
        else cur=json_str(root,"pagination.cursor","");
    }else if(source==VT_MEDIA_GQL){
        json_t *connection=json_path(root,kind==4?"data.user.clips":"data.user.videos");
        json_t *edges=json_get(connection,"edges");
        if(!edges||edges->type!=JSON_ARRAY||json_get(root,"errors"))rc=-1;
        else if(json_num(connection,"pageInfo.hasNextPage",0)){
            json_t *last=edges->child;
            if(last){while(last->next)last=last->next;cur=json_str(last,"cursor","");}
            if(!*cur)rc=-1;
        }
    }else rc=-1;
    if(rc==0&&*cur){
        if(strlen(cur)>=cap||strpbrk(cur,"\r\n"))rc=-1;
        else snprintf(next,cap,"%s",cur);
    }
    json_free(root);return rc;
}
int twitch_parse_media_restrictions(const char *body,twitch_media_t *out,int n,int *seen){
    if(seen)*seen=0;
    if(!body||!out||n<0||n>VT_MEDIA_MAX)return -1;
    json_t *root=json_parse(body);
    json_t *data=json_get(root,"data");
    if(!data||data->type!=JSON_OBJECT){json_free(root);return -1;}
    int marked=0;
    for(int i=0;i<n;i++){
        char alias[24];snprintf(alias,sizeof(alias),"v%d",i);
        json_t *v=json_get(data,alias);
        if(!v||v->type!=JSON_OBJECT||strcmp(json_str(v,"id",""),out[i].id))continue;
        json_t *current=json_get(v,"resourceRestriction"),*legacy=json_get(v,"restriction");
        if(seen&&(current||legacy))(*seen)++;
        if(twitch_video_subscriber_type(json_str(current,"type",NULL))||
           twitch_video_subscriber_type(json_str(legacy,"type",NULL))||
           twitch_video_subscriber_type(json_str(legacy,"reason",NULL)))out[i].subscriber_only=1;
        if(out[i].subscriber_only)marked++;
    }
    json_free(root);return marked;
}
int twitch_parse_clip_source(const char *json,char *vod,size_t cap,int *offset){
    if(!json||!vod||!cap||!offset)return -1;
    json_t *root=json_parse(json);
    const char *id=json_str(root,"data.clip.video.id","");
    double s=json_num(root,"data.clip.videoOffsetSeconds",-1);
    int ok=!json_get(root,"errors")&&*id&&strlen(id)<cap&&strspn(id,"0123456789")==strlen(id)&&s>=0&&s<=604800;
    if(ok){snprintf(vod,cap,"%s",id);*offset=(int)s;}
    json_free(root);return ok?0:-1;
}
int twitch_parse_channel_bio(const char *json, char *bio, size_t cap)
{
    if (!bio || !cap) return -1;
    bio[0]=0;
    if (!json) return -1;
    json_t *root=json_parse(json);
    json_t *u=json_path(root,"data.user");
    if (!u || u->type!=JSON_OBJECT) {json_free(root);return -1;}
    const char *s=json_str(u,"description","");
    size_t n=strlen(s);
    if(n>=cap){n=cap-1;while(n&&((unsigned char)s[n]&0xc0)==0x80)--n;}
    memcpy(bio,s,n);bio[n]=0;
    json_free(root);return 0;
}

int twitch_parse_follow_state(const char *json,char *id,size_t cap)
{
    if(!id||!cap)return -1;
    id[0]=0;if(!json)return -1;
    json_t *root=json_parse(json);
    json_t *u=json_path(root,"data.user");
    const char *s=json_str(u,"id",NULL);
    json_t *rel=json_path(u,"self.follower"),*can=json_path(u,"self.canFollow");
    int state=-1;
    if(!json_get(root,"errors")&&s&&*s&&strlen(s)<cap&&strlen(s)==strspn(s,"0123456789")&&rel){
        if(rel->type==JSON_OBJECT)state=1;
        else if(rel->type==JSON_NULL&&can&&can->type==JSON_BOOL)state=can->num?0:2;
        if(state>=0)snprintf(id,cap,"%s",s);
    }
    json_free(root);return state;
}
int twitch_parse_helix_follow(const char *json,const char *target)
{
    if(!json||!target||!*target)return -1;
    json_t *root=json_parse(json);
    json_t *data=json_get(root,"data");
    int state=-1;
    if(data&&data->type==JSON_ARRAY&&!json_get(root,"error")){
        if(data->count==0)state=0;
        else for(json_t *x=data->child;x;x=x->next){
            const char *id=json_str(x,"broadcaster_id","");
            if(!strcmp(id,target)){state=1;break;}
        }
    }
    json_free(root);return state;
}
const char *twitch_follow_label(int state,int saved)
{
    int l=vt_lang_current();
    if(state==1)return l==2?"Seguindo na Twitch":l==1?"Siguiendo en Twitch":"Following on Twitch";
    if(saved)return l==2?"Salvo no Vita":l==1?"Guardado en Vita":"Saved on Vita";
    return l==2||l==1?"Seguir":"Follow";
}
const char *twitch_follow_notice(int status)
{
    int l=vt_lang_current();
    switch(status){
    case 1:return l==2?"Entre na conta para consultar os canais seguidos.":l==1?"Inicia sesión para consultar tus canales.":"Sign in to read your account follows.";
    case 2:return l==2?"Consultando a Twitch...":l==1?"Consultando Twitch...":"Checking Twitch...";
    case 3:return l==2?"Estado da conta consultado.":l==1?"Estado de la cuenta consultado.":"Account status checked.";
    case 5:return l==2?"Não foi possível consultar a integridade da sessão.":l==1?"No se pudo comprobar la sesión.":"Could not verify session integrity.";
    case 6:return l==2?"Sessão ou permissão de leitura recusada.":l==1?"Sesión o permiso de lectura rechazado.":"Session or read permission rejected.";
    case 7:return l==2?"Falha na conexão segura (TLS).":l==1?"Error de conexión segura (TLS).":"Secure connection failed (TLS).";
    case 8:return l==2?"Falha de rede ao consultar Twitch.":l==1?"Error de red al consultar Twitch.":"Twitch network request failed.";
    case 9:return l==2?"Resposta da API incompatível.":l==1?"Respuesta de API incompatible.":"Unsupported API response.";
    case TW_FOLLOW_LOCAL_SAVED:return l==2?"Ainda não é possível seguir novos canais na Twitch pelo Vita.":l==1?"Aún no se pueden seguir canales en Twitch desde Vita.":"Following new channels on Twitch from Vita is not yet possible.";
    case TW_FOLLOW_LOCAL_ERROR:return l==2?"Não foi possível salvar o canal no Vita.":l==1?"No se pudo guardar el canal en Vita.":"Could not save the channel on Vita.";
    case TW_FOLLOW_ALREADY:return l==2?"Você já segue este canal na sua conta Twitch.":l==1?"Ya sigues este canal en tu cuenta Twitch.":"You already follow this channel on Twitch.";
    case TW_FOLLOW_LOCAL_REMOVED:return l==2?"Canal removido dos favoritos locais.":l==1?"Canal eliminado de favoritos locales.":"Channel removed from local favorites.";
    default:return l==2?"Não foi possível confirmar o estado da conta.":l==1?"No se pudo confirmar el estado de la cuenta.":"Account follow status could not be confirmed.";
    }
}
const char *twitch_follow_notice_detail(int status)
{
    int l=vt_lang_current();
    if(status==TW_FOLLOW_LOCAL_SAVED)return l==2?"Mesmo assim, o canal foi salvo no Vita.":l==1?"De todos modos, el canal se guardó en Vita.":"The channel has still been saved on Vita.";
    if(status==TW_FOLLOW_LOCAL_ERROR)return l==2?"Sua conta Twitch não foi alterada.":l==1?"Tu cuenta Twitch no se modificó.":"Your Twitch account was not changed.";
    if(status==TW_FOLLOW_ALREADY)return l==2?"Nenhuma alteração na sua conta.":l==1?"Sin cambios en tu cuenta.":"No change to your account.";
    return "";
}

static int build_gql_profile(const char *login,const char *profile,char *out,size_t cap)
{
    /* Inline query (no persisted-query hash) so it keeps working when hashes rotate. */
    return snprintf(out, cap,
        "{\"operationName\":\"PlaybackAccessToken_Template\","
        "\"query\":\"query PlaybackAccessToken_Template($login: String!, $playerType: String!, $platform: String!) "
        "{ streamPlaybackAccessToken(channelName: $login, params: {platform: $platform, playerBackend: \\\"mediaplayer\\\", playerType: $playerType}) "
        "{ value signature __typename } }\","
        "\"variables\":{\"login\":\"%s\",\"playerType\":\"%s\",\"platform\":\"web\"}}",
        login,profile);
}

int twitch_build_gql_body(const char *login,char *out,size_t cap)
{
    return build_gql_profile(login,"site",out,cap);
}

#define STREAM_FIELDS \
    "title viewersCount previewImageURL(width: 320, height: 180) game { id displayName }"
#define USER_FIELDS \
    "login displayName profileImageURL(width: 70) stream { " STREAM_FIELDS " }"

int twitch_build_list_body(twitch_list_t kind, const char *query, char *out, size_t cap)
{
    switch (kind) {
    case TW_LIST_FOLLOWED:
        return snprintf(out, cap,
            "{\"query\":\"query { currentUser { followedLiveUsers(first: 100) { edges { node { "
            USER_FIELDS " } } } } }\"}");
    case TW_LIST_TOP: {
        /* Only a fixed set of valid GraphQL language enums can enter the query. */
        static const char *const langs[]={"PT","EN","ES","FR","DE","IT","RU","JA","KO","ZH","ZH_HK","ID","TL","NL","PL","TR","UK","SV","AR","TH","VI","OTHER"};
        const char *lang=NULL;
        for(unsigned i=0;query && i<sizeof(langs)/sizeof(langs[0]);i++)
            if(!strcmp(query,langs[i])){lang=langs[i];break;}
        char filter[64]="";
        if(lang)snprintf(filter,sizeof(filter),", options: {languages: [%s]}",lang);
        return snprintf(out,cap,
            "{\"query\":\"query { streams(first: 30%s) { edges { node { " STREAM_FIELDS
            " broadcaster { login displayName profileImageURL(width: 70) } } } } }\"}",filter);
    }
    case TW_LIST_SAVED:
    case TW_LIST_ALL_FOLLOWS:
    case TW_LIST_CATEGORY: return -1; /* Helix path, not GQL */
    case TW_LIST_SEARCH: {
        char q[256];
        if (twitch_json_escape(query ? query : "", q, sizeof(q)) < 0)
            return -1;
        return snprintf(out, cap,
            "{\"query\":\"query Search($q: String!) { searchFor(userQuery: $q, platform: \\\"web\\\", "
            "options: {targets: [{index: CHANNEL}]}) { channels { edges { item { ... on User { "
            USER_FIELDS " } } } } } }\",\"variables\":{\"q\":\"%s\"}}", q);
    }
    }
    return -1;
}

int twitch_parse_token(const char *json, char *token, size_t token_cap,
                       char *sig, size_t sig_cap)
{
    json_t *root = json_parse(json);
    json_t *t = json_path(root, "data.streamPlaybackAccessToken");
    const char *v = json_str(t, "value", NULL);
    const char *s = json_str(t, "signature", NULL);
    int ret = -1;
    if (v && s && strlen(v) < token_cap && strlen(s) < sig_cap) {
        strcpy(token, v);
        strcpy(sig, s);
        ret = 0;
    }
    json_free(root);
    return ret;
}

static void copy_str(char *dst, size_t cap, const char *src)
{
    snprintf(dst, cap, "%s", src ? src : "");
}

/* Twitch Helix image templates, bounded before inserting them into cache. */
static void category_image_url(const char *src,char *out,size_t cap,int w,int h)
{
    out[0]=0;
    if(!src||strncmp(src,"https://",8))return;
    size_t n=0;
    while(*src){
        char tmp[16];const char *piece=src;size_t len=1,advance=1;
        if(!strncmp(src,"%{width}",8)){snprintf(tmp,sizeof(tmp),"%d",w);piece=tmp;len=strlen(tmp);advance=8;}
        else if(!strncmp(src,"%{height}",9)){snprintf(tmp,sizeof(tmp),"%d",h);piece=tmp;len=strlen(tmp);advance=9;}
        else if(!strncmp(src,"{width}",7)){snprintf(tmp,sizeof(tmp),"%d",w);piece=tmp;len=strlen(tmp);advance=7;}
        else if(!strncmp(src,"{height}",8)){snprintf(tmp,sizeof(tmp),"%d",h);piece=tmp;len=strlen(tmp);advance=8;}
        if(n+len>=cap){out[0]=0;return;}
        memcpy(out+n,piece,len);n+=len;src+=advance;
    }
    out[n]=0;
}
void twitch_category_cover(const char *name,char *out,size_t cap)
{
    if(!out||!cap)return;
    out[0]=0;if(!name||!*name)return;
    static const char prefix[]="https://static-cdn.jtvnw.net/ttv-boxart/";
    static const char suffix[]="-144x192.jpg";
    static const char hex[]="0123456789ABCDEF";
    size_t n=sizeof(prefix)-1;
    if(n+sizeof(suffix)>=cap)return;
    memcpy(out,prefix,n);
    for(const unsigned char *s=(const unsigned char*)name;*s;s++){
        int plain=(*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='-'||*s=='_'||*s=='.'||*s=='~';
        if(n+(plain?1:3)+sizeof(suffix)>cap){out[0]=0;return;}
        if(plain)out[n++]=(char)*s;
        else{out[n++]='%';out[n++]=hex[*s>>4];out[n++]=hex[*s&15];}
    }
    memcpy(out+n,suffix,sizeof(suffix));
}
int twitch_parse_gql_categories(const char *json,twitch_category_t *out,int max)
{
    if(!json||!out||max<0)return -1;
    json_t *root=json_parse(json),*edges=json_path(root,"data.games.edges");
    if(!edges||edges->type!=JSON_ARRAY){json_free(root);return -1;}
    int n=0;
    for(json_t *e=edges->child;e&&n<max;e=e->next){
        json_t *v=json_get(e,"node");
        const char *id=json_str(v,"id",""),*name=json_str(v,"name","");
        const char *display=json_str(v,"displayName",name);
        if(!*id||strlen(id)>=sizeof(out[n].id)||strlen(id)!=strspn(id,"0123456789")||!*name)continue;
        twitch_category_t *g=&out[n++];memset(g,0,sizeof(*g));
        copy_str(g->id,sizeof(g->id),id);copy_str(g->name,sizeof(g->name),*display?display:name);
        copy_str(g->slug,sizeof(g->slug),json_str(v,"slug",""));
        category_image_url(json_str(v,"boxArtURL",""),g->art,sizeof(g->art),144,192);
        if(!g->art[0])twitch_category_cover(name,g->art,sizeof(g->art));
    }
    json_free(root);return n;
}
int twitch_parse_categories(const char *json,twitch_category_t *out,int max)
{
    if(!json||!out||max<0)return -1;
    json_t *root=json_parse(json),*data=json_get(root,"data");
    int n=0;
    if(!data||data->type!=JSON_ARRAY){json_free(root);return -1;}
    for(json_t *v=data->child;v&&n<max;v=v->next){
        const char *id=json_str(v,"id",""),*name=json_str(v,"name","");
        if(!*id||strlen(id)>=sizeof(out[n].id)||strlen(id)!=strspn(id,"0123456789")||!*name)continue;
        twitch_category_t *g=&out[n++];memset(g,0,sizeof(*g));
        copy_str(g->id,sizeof(g->id),id);copy_str(g->name,sizeof(g->name),name);
        category_image_url(json_str(v,"box_art_url",""),g->art,sizeof(g->art),144,192);
        if(!g->art[0])twitch_category_cover(name,g->art,sizeof(g->art));
    }
    json_free(root);return n;
}
int twitch_category_matches(const twitch_stream_t *s,const char *id,const char *name){
    if(!s||!s->live)return 0;
    if(id&&*id&&s->game_id[0])return !strcmp(id,s->game_id);
    if(!name||!*name||!s->game[0])return 0;
    const unsigned char *a=(const unsigned char*)s->game,*b=(const unsigned char*)name;
    while(*a&&*b){if(tolower(*a)!=tolower(*b))return 0;a++;b++;}
    return !*a&&!*b;
}
int twitch_filter_category(twitch_stream_t *out,int n,const char *id,const char *name){
    if(!out||n<0)return -1;
    int k=0;for(int i=0;i<n;i++)if(twitch_category_matches(&out[i],id,name)){if(k!=i)out[k]=out[i];k++;}
    return k;
}
int twitch_parse_category_streams(const char *json,twitch_stream_t *out,int max)
{
    if(!json||!out||max<0)return -1;
    json_t *root=json_parse(json),*data=json_get(root,"data");
    int n=0;
    if(!data||data->type!=JSON_ARRAY){json_free(root);return -1;}
    for(json_t *v=data->child;v&&n<max;v=v->next){
        const char *login=json_str(v,"user_login","");char url[96];
        if(twitch_channel_url(login,url,sizeof(url))<0)continue;
        twitch_stream_t *s=&out[n++];memset(s,0,sizeof(*s));s->live=1;
        copy_str(s->login,sizeof(s->login),login);copy_str(s->display,sizeof(s->display),json_str(v,"user_name",login));
        copy_str(s->title,sizeof(s->title),json_str(v,"title",""));copy_str(s->game,sizeof(s->game),json_str(v,"game_name",""));copy_str(s->game_id,sizeof(s->game_id),json_str(v,"game_id",""));
        double count=json_num(v,"viewer_count",0);s->viewers=count>=0&&count<=2147483647.0?(int)count:0;
        category_image_url(json_str(v,"thumbnail_url",""),s->preview,sizeof(s->preview),320,180);
    }
    json_free(root);return n;
}

/* user: object with login/displayName/profileImageURL/stream{...} */
static void fill_from_user(twitch_stream_t *s, const json_t *user, const json_t *stream)
{
    copy_str(s->login, sizeof(s->login), json_str(user, "login", ""));
    copy_str(s->display, sizeof(s->display), json_str(user, "displayName", s->login));
    copy_str(s->avatar, sizeof(s->avatar), json_str(user, "profileImageURL", ""));
    if (stream && stream->type == JSON_OBJECT) {
        s->live = 1;
        s->viewers = (int)json_num(stream, "viewersCount", 0);
        copy_str(s->title, sizeof(s->title), json_str(stream, "title", ""));
        copy_str(s->game, sizeof(s->game), json_str(stream, "game.displayName", ""));
        copy_str(s->game_id,sizeof(s->game_id),json_str(stream,"game.id",""));
        copy_str(s->preview, sizeof(s->preview), json_str(stream, "previewImageURL", ""));
    }
}

/* "service error (currentUser.followedLiveUsers)"; NULL when there are no errors */
static const char *gql_error_text(const json_t *root, char *buf, size_t cap)
{
    const char *msg = json_str(root, "errors.0.message", NULL);
    if (!msg)
        return NULL;
    size_t n = (size_t)snprintf(buf, cap, "%s", msg);
    json_t *path = json_path(root, "errors.0.path");
    if (path && path->type == JSON_ARRAY && path->child && n + 4 < cap) {
        n += (size_t)snprintf(buf + n, cap - n, " (");
        for (json_t *p = path->child; p && n + 2 < cap; p = p->next) {
            if (p->type == JSON_STRING)
                n += (size_t)snprintf(buf + n, cap - n, "%s%s", p == path->child ? "" : ".", p->str);
            else if (p->type == JSON_NUMBER)
                n += (size_t)snprintf(buf + n, cap - n, "[%d]", (int)p->num);
        }
        if (n + 2 < cap)
            snprintf(buf + n, cap - n, ")");
    }
    return buf;
}

int twitch_parse_list(const char *json, twitch_list_t kind, twitch_stream_t *out, int max,
                      char *err, size_t errlen)
{
    json_t *root = json_parse(json);
    json_t *edges = NULL;
    int n = 0;
    char gerr[160];

    if (!root) {
        snprintf(err, errlen, vt_msg("Respuesta de Twitch no valida"));
        return -1;
    }
    /* GraphQL may return errors next to valid data (e.g. one broken stream in
     * the list): only fail when the list itself is missing. */
    const char *gql_err = gql_error_text(root, gerr, sizeof(gerr));
    if (gql_err)
        LOGW("gql: %s", gql_err);

    switch (kind) {
    case TW_LIST_FOLLOWED: {
        json_t *cu = json_path(root, "data.currentUser");
        if ((!cu || cu->type != JSON_OBJECT) && !gql_err) {
            snprintf(err, errlen, vt_msg("Sesion caducada: vuelve a iniciar sesion"));
            json_free(root);
            return -2;
        }
        edges = json_path(cu, "followedLiveUsers.edges");
        break;
    }
    case TW_LIST_TOP:
        edges = json_path(root, "data.streams.edges");
        break;
    case TW_LIST_SAVED:
    case TW_LIST_ALL_FOLLOWS: break;
    case TW_LIST_CATEGORY: edges=json_path(root,"data.game.streams.edges");break;
    case TW_LIST_SEARCH:
        edges = json_path(root, "data.searchFor.channels.edges");
        break;
    }
    if (!edges || edges->type != JSON_ARRAY) {
        snprintf(err, errlen, vt_msg("Twitch: %s"), gql_err ? gql_err : vt_msg("respuesta sin lista"));
        json_free(root);
        return -1;
    }

    for (json_t *e = edges ? edges->child : NULL; e && n < max; e = e->next) {
        twitch_stream_t *s = &out[n];
        memset(s, 0, sizeof(*s));
        if (kind == TW_LIST_TOP || kind == TW_LIST_CATEGORY) {
            json_t *node = json_get(e, "node");
            json_t *b = json_get(node, "broadcaster");
            if (!b || b->type != JSON_OBJECT)
                continue;
            fill_from_user(s, b, node);
        } else {
            json_t *u = json_get(e, kind == TW_LIST_SEARCH ? "item" : "node");
            if (!u || u->type != JSON_OBJECT)
                continue;
            fill_from_user(s, u, json_get(u, "stream"));
        }
        if (s->login[0])
            n++;
    }
    json_free(root);
    return n;
}

int twitch_build_follows_body(const char *after, char *out, size_t cap)
{
    char cur[256];
    if (twitch_json_escape(after ? after : "", cur, sizeof(cur)) < 0)
        return -1;
    return snprintf(out, cap,
        "{\"query\":\"query F($after: Cursor) { currentUser { follows(first: 100, after: $after) { "
        "edges { cursor node { " USER_FIELDS " } } pageInfo { hasNextPage } } } }\","
        "\"variables\":{\"after\":%s%s%s}}",
        after && after[0] ? "\"" : "", after && after[0] ? cur : "null", after && after[0] ? "\"" : "");
}

static int parse_follows_mode(const char *json, twitch_stream_t *out, int max, int *n,
                         char *cursor, size_t cursor_cap, int *has_next, char *err, size_t errlen,int all)
{
    char gerr[160];
    json_t *root = json_parse(json);
    *has_next = 0;
    if (!root) {
        snprintf(err, errlen, vt_msg("Respuesta de Twitch no valida"));
        return -1;
    }
    const char *gql_err = gql_error_text(root, gerr, sizeof(gerr));
    if (gql_err)
        LOGW("gql follows: %s", gql_err);
    json_t *cu = json_path(root, "data.currentUser");
    if ((!cu || cu->type != JSON_OBJECT) && !gql_err) {
        snprintf(err, errlen, vt_msg("Sesion caducada: vuelve a iniciar sesion"));
        json_free(root);
        return -2;
    }
    json_t *edges = json_path(cu, "follows.edges");
    if (!edges || edges->type != JSON_ARRAY) {
        snprintf(err, errlen, vt_msg("Twitch: %s"), gql_err ? gql_err : vt_msg("respuesta sin lista"));
        json_free(root);
        return -1;
    }
    for (json_t *e = edges->child; e; e = e->next) {
        copy_str(cursor, cursor_cap, json_str(e, "cursor", ""));
        json_t *u = json_get(e, "node");
        json_t *st = json_get(u, "stream");
        if (!u || u->type != JSON_OBJECT || (!all&&(!st || st->type != JSON_OBJECT)) || *n >= max)
            continue;
        twitch_stream_t *s = &out[*n];
        memset(s, 0, sizeof(*s));
        fill_from_user(s, u, st);
        if (s->login[0])
            (*n)++;
    }
    *has_next = json_num(cu, "follows.pageInfo.hasNextPage", 0) != 0 && cursor[0];
    json_free(root);
    return 0;
}

int twitch_parse_follows(const char *json,twitch_stream_t *out,int max,int *n,char *cursor,size_t cursor_cap,int *has_next,char *err,size_t errlen){
    return parse_follows_mode(json,out,max,n,cursor,cursor_cap,has_next,err,errlen,0);
}
int twitch_parse_follows_all(const char *json,twitch_stream_t *out,int max,int *n,char *cursor,size_t cursor_cap,int *has_next,char *err,size_t errlen){
    return parse_follows_mode(json,out,max,n,cursor,cursor_cap,has_next,err,errlen,1);
}
static int by_viewers(const void *a, const void *b)
{
    return ((const twitch_stream_t *)b)->viewers - ((const twitch_stream_t *)a)->viewers;
}

void twitch_sort_by_viewers(twitch_stream_t *s, int n)
{
    if (n > 1)
        qsort(s, (size_t)n, sizeof(*s), by_viewers);
}

#ifndef VT_NO_NET
int twitch_gql(const char *body, const char *oauth, buf_t *resp,
               char *err, size_t errlen, volatile int *abort_flag)
{
    struct curl_slist *hdr = NULL;
    long status = 0;
    int ret = -1;
    char auth[128];
    CURL *c = http_new();

    /* A failed curl CA initialization must not disable verified native GQL. */
    hdr = curl_slist_append(hdr, "Client-ID: " TWITCH_CLIENT_ID);
    hdr = curl_slist_append(hdr, "Content-Type: text/plain;charset=UTF-8");
    if (oauth && oauth[0]) {
        snprintf(auth, sizeof(auth), "Authorization: OAuth %s", oauth);
        hdr = curl_slist_append(hdr, auth);
    }
    int net=http_verified_read(c,CURLE_OK,"https://gql.twitch.tv/gql",body,hdr,oauth,1,resp,&status,abort_flag);
    if(net==-(int)CURLE_COULDNT_RESOLVE_HOST||net==-(int)CURLE_COULDNT_CONNECT||
       net==-(int)CURLE_OPERATION_TIMEDOUT||net==-(int)CURLE_RECV_ERROR||
       net==-(int)CURLE_SEND_ERROR){
        if(!(abort_flag&&*abort_flag))
            net=http_verified_read(c,CURLE_OK,"https://gql.twitch.tv/gql",body,hdr,oauth,1,resp,&status,abort_flag);
    }
    if(net<0)
        snprintf(err,errlen,"%s (curl %d)",vt_msg("Error de red al contactar con Twitch"),-net);
    else if (status == 401)
        snprintf(err, errlen, vt_msg("Sesion caducada: vuelve a iniciar sesion"));
    else if (status != 200)
        snprintf(err, errlen, vt_msg("gql.twitch.tv respondio HTTP %ld"), status);
    else
        ret = 0;
    curl_slist_free_all(hdr);
    http_free(c);
    return ret;
}

/* Authenticated GraphQL requests: verified TLS only, no redirect, no automatic
 * mutation retry and no logging of credentials or response bodies. */
/* Use verified TLS for all new account operations. Do not bypass integrity
 * checks or retry mutations. Log only fixed categories and HTTP/curl codes. */
static int follow_request(const char *url,const char *body,twitch_follow_job_t *j,
                          int helix,buf_t *resp,volatile int *abort_flag)
{
    if(!j->oauth[0]||strlen(j->oauth)>100||strpbrk(j->oauth,"\r\n")){j->status=6;return -1;}
    CURL *c=http_new();
    int trust=c?CURLE_OK:CURLE_SSL_CACERT_BADFILE;
    if(c){
        curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
        curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,5L);
        curl_easy_setopt(c,CURLOPT_TIMEOUT,10L);
    }
    char auth[160];snprintf(auth,sizeof(auth),"Authorization: %s %s",helix?"Bearer":"OAuth",j->oauth);
    struct curl_slist *h=NULL,*next;
    const char *headers[]={"Client-ID: " TWITCH_CLIENT_ID,"Content-Type: text/plain;charset=UTF-8",auth};
    int rc=-1;long status=0;
    for(int i=0;i<3;i++){
        next=curl_slist_append(h,headers[i]);if(!next){j->status=8;goto done;}h=next;
    }
    int read_only=!body||!strstr(body,"mutation");
    int net=read_only?http_verified_read(c,trust,url,body,h,j->oauth,!helix,resp,&status,abort_flag):(c?http_request(c,url,body,h,resp,&status,abort_flag):-CURLE_SSL_CACERT_BADFILE);
    LOGI("follow: %s %s http=%ld curl=%d",helix?"helix":"gql",body&&strstr(body,"mutation")?"mutation":"read",status,net);
    if(net<0){
        j->status=(net==-(int)CURLE_SSL_CONNECT_ERROR||net==-(int)CURLE_PEER_FAILED_VERIFICATION||net==-(int)CURLE_SSL_CACERT_BADFILE)?7:8;
    }else if(status==401||status==403)j->status=6;
    else if(status!=200)j->status=8;
    else{
        json_t *root=resp->data?json_parse((const char*)resp->data):NULL;
        const char *msg=json_str(root,"errors.0.message","");
        const char *challenge=json_str(root,"extensions.challenge.type","");
        if(strstr(msg,"integrity")||!strcmp(challenge,"integrity"))j->status=5;
        else if(strstr(msg,"unauthorized")||strstr(msg,"Unauthorized")||strstr(msg,"authentication"))j->status=6;
        else if(!root||json_get(root,"errors")||json_get(root,"error"))j->status=9;
        else rc=0;
        json_free(root);
    }
    if(rc<0)LOGW("follow: failure category=%d",j->status);
done:
    curl_slist_free_all(h);http_free(c);return rc;
}
static int numeric_id(const char *id)
{
    return id&&*id&&strlen(id)<32&&strlen(id)==strspn(id,"0123456789");
}
static int follow_read_helix(twitch_follow_job_t *j,volatile int *abort_flag)
{
    char url[192];
    if(!numeric_id(j->user_id)){j->status=6;return -1;}
    if(!numeric_id(j->id)){
        char check[96];if(twitch_channel_url(j->login,check,sizeof(check))<0){j->status=9;return -1;}
        snprintf(url,sizeof(url),"https://api.twitch.tv/helix/users?login=%s",j->login);
        buf_t resp={0};
        int rc=follow_request(url,NULL,j,1,&resp,abort_flag);
        if(rc==0){
            json_t *root=json_parse((const char*)resp.data);
            const char *id=json_str(root,"data.0.id","");
            if(numeric_id(id))snprintf(j->id,sizeof(j->id),"%s",id);
            else {j->status=9;rc=-1;}
            json_free(root);
        }
        buf_free(&resp);if(rc<0)return -1;
    }
    snprintf(url,sizeof(url),"https://api.twitch.tv/helix/channels/followed?user_id=%s&broadcaster_id=%s",j->user_id,j->id);
    buf_t resp={0};int rc=follow_request(url,NULL,j,1,&resp,abort_flag);
    if(rc==0){
        j->state=twitch_parse_helix_follow((const char*)resp.data,j->id);
        if(j->state<0){j->status=9;rc=-1;}
    }
    buf_free(&resp);return rc;
}
static int follow_read(twitch_follow_job_t *j,volatile int *abort_flag)
{
    char url[96],body[512];
    j->state=-1;
    if(follow_read_helix(j,abort_flag)==0)return 0;
    if(abort_flag&&*abort_flag)return -1;
    if(twitch_channel_url(j->login,url,sizeof(url))<0){j->status=9;return -1;}
    snprintf(body,sizeof(body),"{\"query\":\"query { user(login: \\\"%s\\\") { id self { canFollow follower { __typename } } } }\"}",j->login);
    buf_t resp={0};
    if(follow_request("https://gql.twitch.tv/gql",body,j,0,&resp,abort_flag)==0){
        j->state=twitch_parse_follow_state((const char*)resp.data,j->id,sizeof(j->id));
        if(j->state<0)j->status=9;
    }
    buf_free(&resp);return j->state>=0?0:-1;
}
static void follow_metadata(twitch_follow_job_t *j,volatile int *abort_flag)
{
    if(!numeric_id(j->id))return;
    j->followers=-1;j->started_at[0]=j->created_at[0]=j->avatar[0]=0;
    const char *paths[]={"users?id=","channels/followers?first=1&broadcaster_id=","streams?user_id="};
    for(int i=0;i<3&&!(abort_flag&&*abort_flag);i++){
        char url[160];snprintf(url,sizeof(url),"https://api.twitch.tv/helix/%s%s",paths[i],j->id);
        buf_t b={0};if(follow_request(url,NULL,j,1,&b,abort_flag)==0&&b.data){
            json_t *root=json_parse((const char*)b.data);
            if(i==0){copy_str(j->created_at,sizeof(j->created_at),json_str(root,"data.0.created_at",""));copy_str(j->avatar,sizeof(j->avatar),json_str(root,"data.0.profile_image_url",""));}
            else if(i==1){double n=json_num(root,"total",-1);if(n>=0&&n<=2147483647.)j->followers=(int)n;}
            else copy_str(j->started_at,sizeof(j->started_at),json_str(root,"data.0.started_at",""));
            json_free(root);
        }buf_free(&b);
    }
}
int twitch_follow_run(void *arg,volatile int *abort_flag)
{
    twitch_follow_job_t *j=arg;j->status=4;j->followers=-1;
    /* Only read account relationship and public metadata. No follow/unfollow mutation. */
    if(follow_read(j,abort_flag)<0)return -1;
    follow_metadata(j,abort_flag);
    j->status=3;
    return 0;
}

int twitch_fetch_channel_bio(const char *login,char *bio,size_t cap,volatile int *abort_flag)
{
    char url[96],body[384],err[128];
    if(!bio||!cap)return -1;
    bio[0]=0;
    if(twitch_channel_url(login,url,sizeof(url))<0)return -1;
    int n=snprintf(body,sizeof(body),
        "{\"query\":\"query { user(login: \\\"%s\\\") { description } }\"}",login);
    if(n<0||(size_t)n>=sizeof(body))return -1;
    buf_t resp={0};
    int rc=twitch_gql(body,NULL,&resp,err,sizeof(err),abort_flag);
    if(rc==0)rc=twitch_parse_channel_bio((const char *)resp.data,bio,cap);
    buf_free(&resp);return rc;
}

int twitch_fetch_categories(const char *oauth,twitch_category_t *out,int max,volatile int *abort_flag)
{
    if(!out||max<=0)return -1;
    buf_t resp={0};int n=-1;
    if(oauth&&*oauth){
        twitch_follow_job_t auth={0};snprintf(auth.oauth,sizeof(auth.oauth),"%s",oauth);
        if(follow_request("https://api.twitch.tv/helix/games/top?first=60",NULL,&auth,1,&resp,abort_flag)==0)
            n=twitch_parse_categories((const char*)resp.data,out,max);
        buf_free(&resp);
    }
    if(n>0)return n;
    /* Public directory, independent of the regional live stream list.
       Read only; no account token in the anonymous compatibility path. */
    const char *bodies[]={
        "{\"query\":\"query { games(first: 60) { edges { node { id name displayName slug boxArtURL(width:144,height:192) } } } }\"}",
        "{\"query\":\"query { games(first: 60) { edges { node { id name displayName slug } } } }\"}"
    };
    char err[160];
    for(int i=0;i<2&&n<=0&&!(abort_flag&&*abort_flag);i++){
        buf_t b={0};
        if(twitch_gql(bodies[i],NULL,&b,err,sizeof(err),abort_flag)==0)
            n=twitch_parse_gql_categories((const char*)b.data,out,max);
        buf_free(&b);
        LOGI("categories: anonymous directory attempt=%d count=%d",i+1,n);
    }
    return n;
}
static int fetch_category_streams(const char *query,const char *oauth,twitch_stream_t *out,int max,volatile int *abort_flag)
{
    if(!query)return -1;
    char id[32]={0},region[16]={0},name[96]={0},language[16]={0},url[192];
    size_t k=strcspn(query,"|");
    if(k>=sizeof(id)||query[k]!='|')return -1;
    memcpy(id,query,k);
    if(*id&&!numeric_id(id))return -1;
    const char *p=query+k+1;size_t r=strcspn(p,"|");
    if(r>=sizeof(region)||p[r]!='|'||strlen(p+r+1)>=sizeof(name))return -1;
    memcpy(region,p,r);snprintf(name,sizeof(name),"%s",p+r+1);
    if(!*name)return -1;
    static const char *const valid[]={"PT","EN","ES","FR","DE","IT","RU","JA","KO","ZH","ID","TL","NL","PL","TR","UK","SV","AR","TH","VI","OTHER","ZH_HK"};
    for(unsigned i=0;i<sizeof(valid)/sizeof(valid[0]);i++)if(!strcmp(region,valid[i])){
        snprintf(language,sizeof(language),"%s",!strcmp(region,"ZH_HK")?"zh-hk":region);
        for(char *q=language;*q;q++)*q=(char)tolower((unsigned char)*q);
        break;
    }
    int n=-1;
    if(*id&&oauth&&*oauth){
        snprintf(url,sizeof(url),"https://api.twitch.tv/helix/streams?first=60&game_id=%s%s%s",id,language[0]?"&language=":"",language);
        twitch_follow_job_t auth={0};snprintf(auth.oauth,sizeof(auth.oauth),"%s",oauth);
        buf_t resp={0};
        if(follow_request(url,NULL,&auth,1,&resp,abort_flag)==0){
            n=twitch_parse_category_streams((const char*)resp.data,out,max);
            if(n>=0)n=twitch_filter_category(out,n,id,name);
        }
        buf_free(&resp);
        if(n>=0)return n;
    }
    /* Query the selected game by ID, or exact name when the catalog was
       reconstructed locally. The old slug argument was not portable. */
    char body[1024],err[160],escaped[256],filter[96]="";
    if(twitch_json_escape(*id?id:name,escaped,sizeof(escaped))<0)return -1;
    if(language[0])snprintf(filter,sizeof(filter),", options: {languages: [%s]}",region);
    for(int attempt=0;attempt<2&&!(abort_flag&&*abort_flag);attempt++){
        /* Second request uses the documented legacy language parameter,
           never a global or unfiltered directory. */
        if(attempt&&language[0])snprintf(filter,sizeof(filter),", languages: [\\\"%s\\\"]",language);
        else if(attempt)break;
        int written=snprintf(body,sizeof(body),"{\"query\":\"query G($game: %s!) { game(%s: $game) { id streams(first: 60%s) { edges { node { " STREAM_FIELDS " broadcaster { login displayName profileImageURL(width:70) } } } } } }\",\"variables\":{\"game\":\"%s\"}}",*id?"ID":"String",*id?"id":"name",filter,escaped);
        if(written<0||written>=(int)sizeof(body))return -1;
        buf_t resp={0};
        if(twitch_gql(body,NULL,&resp,err,sizeof(err),abort_flag)==0){
            n=twitch_parse_list((const char*)resp.data,TW_LIST_CATEGORY,out,max,err,sizeof(err));
            if(n>=0)n=twitch_filter_category(out,n,id,name);
        }
        buf_free(&resp);
        LOGI("category streams: attempt=%d count=%d",attempt+1,n);
        if(n>=0)return n;
    }
    return -1;
}

void twitch_refresh_saved(twitch_stream_t *items,int count,volatile int *abort_flag)
{
    for(int first=0;first<count&&!(abort_flag&&*abort_flag);first+=8){
        char body[4096],err[128];size_t used=0;int n=count-first<8?count-first:8;
        int k=snprintf(body,sizeof(body),"{\"query\":\"query {");if(k<0)return;used=(size_t)k;
        for(int i=0;i<n;i++){
            char url[96];if(twitch_channel_url(items[first+i].login,url,sizeof(url))<0)continue;
            k=snprintf(body+used,sizeof(body)-used," c%d: user(login: \\\"%s\\\") { " USER_FIELDS " }",i,items[first+i].login);
            if(k<0||(size_t)k>=sizeof(body)-used)return;used+=(size_t)k;
        }
        if(used+5>=sizeof(body))return;snprintf(body+used,sizeof(body)-used," }\"}");
        buf_t b={0};if(twitch_gql(body,NULL,&b,err,sizeof(err),abort_flag)==0&&b.data){
            json_t *root=json_parse((const char*)b.data);
            for(int i=0;i<n;i++){
                char path[40];snprintf(path,sizeof(path),"data.c%d",i);
                json_t *u=json_path(root,path);if(!u||u->type!=JSON_OBJECT)continue;
                twitch_stream_t s={0};fill_from_user(&s,u,json_get(u,"stream"));if(s.login[0]&&!strcmp(s.login,items[first+i].login))items[first+i]=s;
            }
            json_free(root);
        }buf_free(&b);
    }
}
int twitch_fetch_list(twitch_list_t kind, const char *query, const char *oauth,
                      twitch_stream_t *out, int max, char *err, size_t errlen,
                      volatile int *abort_flag)
{
    char body[1024];
    buf_t resp = {0};
    int n;
    if(kind==TW_LIST_ALL_FOLLOWS){
        if(!oauth||!*oauth)return -2;
        char cursor[256]="",request[1536];int count=0,more=1,rc=0;
        for(int page=0;page<20&&more&&count<max&&!(abort_flag&&*abort_flag);page++){
            if(twitch_build_follows_body(cursor,request,sizeof(request))<0||twitch_gql(request,oauth,&resp,err,errlen,abort_flag)<0){rc=-1;break;}
            rc=twitch_parse_follows_all((const char*)resp.data,out,max,&count,cursor,sizeof(cursor),&more,err,errlen);
            if(rc<0)break;
        }
        buf_free(&resp);
        if(rc<0&&!count)return rc;
        twitch_sort_by_viewers(out,count);return count;
    }
    if(kind==TW_LIST_CATEGORY){
        int r=fetch_category_streams(query,oauth,out,max,abort_flag);
        if(r<0)snprintf(err,errlen,vt_lang_current()==2?"Não foi possível carregar a categoria.":"Could not load category.");
        return r;
    }
    /* followedLiveUsers fails for some accounts every time: once it has failed,
     * go straight to the fallback for the rest of the session */
    static int followed_broken;

    if (kind == TW_LIST_FOLLOWED && (!oauth || !oauth[0])) {
        snprintf(err, errlen, vt_msg("Inicia sesion para ver tus canales seguidos"));
        return -2;
    }
    if (kind == TW_LIST_FOLLOWED && followed_broken) {
        n = -1;
        snprintf(err, errlen, vt_msg("fallo antes en esta sesion"));
    } else {
        if (twitch_build_list_body(kind, query, body, sizeof(body)) < 0) {
            snprintf(err, errlen, vt_msg("Busqueda demasiado larga"));
            return -1;
        }
        if (twitch_gql(body, oauth, &resp, err, errlen, abort_flag) < 0) {
            buf_free(&resp);
            return -1;
        }
        n = twitch_parse_list((const char *)resp.data, kind, out, max, err, errlen);
    }
    if (kind == TW_LIST_FOLLOWED && n == -1 && !(abort_flag && *abort_flag)) {
        followed_broken = 1;
        /* followedLiveUsers fails for some accounts ("service error"): walk the
         * full follow list instead and keep the channels that are live. */
        static char body2[1536];
        char cursor[256] = "";
        int count = 0, has_next = 1, page;
        LOGW("Siguiendo: followedLiveUsers fallo (%s), uso la lista completa de seguidos", err);
        for (page = 0; page < 20 && has_next; page++) {
            if (twitch_build_follows_body(cursor, body2, sizeof(body2)) < 0 ||
                twitch_gql(body2, oauth, &resp, err, errlen, abort_flag) < 0) {
                n = -1;
                break;
            }
            n = twitch_parse_follows((const char *)resp.data, out, max, &count, cursor, sizeof(cursor),
                                     &has_next, err, errlen);
            if (n < 0)
                break;
        }
        if (n >= 0 || count > 0) {
            LOGI("Siguiendo: %d paginas de seguidos, %d en directo", page, count);
            twitch_sort_by_viewers(out, count);
            n = count;
        }
    }
    buf_free(&resp);
    return n;
}

static int get_variants_profile(const char *channel,const char *oauth,const char *profile,m3u8_variant_t *out,int max,
                        char *err, size_t errlen, volatile int *abort_flag)
{
    char login[64];
    char body[1024];
    char token[8192];
    char sig[128];
    char url[12288];
    buf_t resp = {0};
    long status = 0;
    int ret = -1;
    CURL *c = NULL;

    if (twitch_sanitize_login(channel, login, sizeof(login)) == 0) {
        snprintf(err, errlen, vt_msg("Nombre de canal no valido"));
        return -1;
    }

    /* 1) Playback access token through Twitch's GraphQL API. With the user's
     *    OAuth token, subscribers/Turbo users get their ad-free playlist. */
    build_gql_profile(login,profile,body,sizeof(body));
    if (twitch_gql(body, oauth, &resp, err, errlen, abort_flag) < 0) {
        /* an expired login must not block anonymous viewing */
        if (!(oauth && oauth[0]) ||
            twitch_gql(body, NULL, &resp, err, errlen, abort_flag) < 0)
            goto out;
    }
    if (twitch_parse_token((const char *)resp.data, token, sizeof(token), sig, sizeof(sig)) < 0) {
        snprintf(err, errlen, vt_msg("El canal '%s' no existe"), login);
        goto out;
    }

    c = http_new();
    if (!c) {
        snprintf(err, errlen, vt_msg("No se pudo iniciar curl"));
        goto out;
    }

    /* 2) Master playlist from usher (same parameters streamlink sends) */
    char *etoken = curl_easy_escape(c, token, 0);
    snprintf(url, sizeof(url),
             "https://usher.ttvnw.net/api/channel/hls/%s.m3u8"
             "?player=twitchweb&p=%d&type=any&allow_source=true&allow_audio_only=true"
             "&allow_spectre=false&playlist_include_framerate=true&supported_codecs=h264"
             "&sig=%s&token=%s",
             login, rand() % 1000000, sig, etoken ? etoken : "");
    curl_free(etoken);

    if (http_media_get(c, CURLE_OK, url, &resp, &status, abort_flag) < 0) {
        snprintf(err, errlen, vt_msg("Error de red al contactar usher.ttvnw.net"));
        goto out;
    }
    if (status == 404) {
        snprintf(err, errlen, vt_msg("'%s' no esta en directo"), login);
        goto out;
    }
    if (status == 403) {
        snprintf(err, errlen, vt_msg("Twitch no permite ver este canal (bloqueo regional o solo suscriptores)"));
        goto out;
    }
    if (status != 200) {
        snprintf(err, errlen, vt_msg("usher respondio HTTP %ld"), status);
        goto out;
    }

    ret = m3u8_parse_master((const char *)resp.data, out, max);
    if (ret <= 0) {
        snprintf(err, errlen, vt_msg("No se encontraron calidades en la playlist"));
        ret = -1;
    }

out:
    buf_free(&resp);
    http_free(c);
    return ret;
}

/* Official Helix requests with verified TLS. Never retry a POST. */
static int media_request(const char *url,const char *oauth,const char *post,buf_t *b,long *status,volatile int *abort_flag){
    *status=0;
    if(!oauth||!*oauth||strpbrk(oauth,"\r\n")||strlen(oauth)>100)return -CURLE_BAD_FUNCTION_ARGUMENT;
    if(post)return http_native_clip_post(url,oauth,b,status,abort_flag);
    CURL *c=http_new();if(!c)return -CURLE_FAILED_INIT;
    CURLcode trust=vt_tls_configure(c);if(trust!=CURLE_OK){http_free(c);return http_native_read(url,NULL,oauth,0,b,status,abort_flag);}
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    char auth[160];snprintf(auth,sizeof(auth),"Authorization: Bearer %s",oauth);
    struct curl_slist *h=NULL,*next;
    h=curl_slist_append(h,"Client-ID: " TWITCH_CLIENT_ID);if(!h){http_free(c);return -CURLE_OUT_OF_MEMORY;}
    next=curl_slist_append(h,auth);if(!next){curl_slist_free_all(h);http_free(c);return -1;}h=next;
    int rc=http_request(c,url,post,h,b,status,abort_flag);
    curl_slist_free_all(h);http_free(c);
    if(!post&&rc==-(int)CURLE_SSL_CACERT_BADFILE&&!*status&&!(abort_flag&&*abort_flag))return http_native_read(url,NULL,oauth,0,b,status,abort_flag);
    return rc;
}
static int media_user_id_detail(const char *login,const char *oauth,char *id,size_t cap,long *status_out,int *net_out,volatile int *abort_flag){
    char check[96],url[160];if(twitch_channel_url(login,check,sizeof(check))<0)return -1;
    snprintf(url,sizeof(url),"https://api.twitch.tv/helix/users?login=%s",login);
    buf_t b={0};long status=0;int rc=-1;
    int net=media_request(url,oauth,NULL,&b,&status,abort_flag);*status_out=status;*net_out=net;
    if(!net&&status==200){
        json_t *root=json_parse((const char*)b.data);const char *s=json_str(root,"data.0.id","");
        if(numeric_id(s)){snprintf(id,cap,"%s",s);rc=0;}json_free(root);
    }buf_free(&b);return rc;
}
static int media_user_id(const char *login,const char *oauth,char *id,size_t cap,volatile int *abort_flag){
    long status=0;int net=0;return media_user_id_detail(login,oauth,id,cap,&status,&net,abort_flag);
}
int twitch_fetch_about(const char *login,const char *oauth,twitch_about_t *out,volatile int *abort_flag){
    memset(out,0,sizeof(*out));out->followers=-1;
    char check[96],url[256],id[32]="";buf_t b={0};long status=0;
    if(twitch_channel_url(login,check,sizeof(check))<0)return -1;
    if(oauth&&*oauth){
        snprintf(url,sizeof(url),"https://api.twitch.tv/helix/users?login=%s",login);
        if(!media_request(url,oauth,NULL,&b,&status,abort_flag)&&status==200){
            json_t *root=json_parse((const char*)b.data);
            snprintf(out->created,sizeof(out->created),"%s",json_str(root,"data.0.created_at",""));
            snprintf(out->bio,sizeof(out->bio),"%s",json_str(root,"data.0.description",""));
            snprintf(id,sizeof(id),"%s",json_str(root,"data.0.id",""));json_free(root);
        }
        if(numeric_id(id)){
            snprintf(url,sizeof(url),"https://api.twitch.tv/helix/channels/followers?first=1&broadcaster_id=%s",id);
            if(!media_request(url,oauth,NULL,&b,&status,abort_flag)&&status==200){
                json_t *root=json_parse((const char*)b.data);double n=json_num(root,"total",-1);if(n>=0&&n<=2147483647.)out->followers=(int)n;json_free(root);
            }
        }
    }
    if(!(abort_flag&&*abort_flag)){
        /* Independent public read; fields can disappear from Twitch's GQL. */
        char body[512];snprintf(body,sizeof(body),"{\"query\":\"query { user(login: \\\"%s\\\") { description createdAt followers { totalCount } } }\"}",login);
        if(!http_native_read("https://gql.twitch.tv/gql",body,NULL,1,&b,&status,abort_flag)&&status==200){
            json_t *root=json_parse((const char*)b.data);
            if(!out->bio[0])snprintf(out->bio,sizeof(out->bio),"%s",json_str(root,"data.user.description",""));
            if(!out->created[0])snprintf(out->created,sizeof(out->created),"%s",json_str(root,"data.user.createdAt",""));
            double n=json_num(root,"data.user.followers.totalCount",-1);if(out->followers<0&&n>=0&&n<=2147483647.)out->followers=(int)n;json_free(root);
        }
        snprintf(body,sizeof(body),"{\"query\":\"query { user(login: \\\"%s\\\") { channel { socialMedias { name url } } } }\"}",login);
        if(!http_native_read("https://gql.twitch.tv/gql",body,NULL,1,&b,&status,abort_flag)&&status==200){
            json_t *root=json_parse((const char*)b.data),*arr=json_path(root,"data.user.channel.socialMedias");size_t used=0;
            if(arr&&arr->type==JSON_ARRAY)for(json_t *j=arr->child;j&&used<sizeof(out->links)-1;j=j->next){
                const char *link=json_str(j,"url",""),*name=json_str(j,"name","");
                if(strncmp(link,"https://",8)||strpbrk(link,"\r\n"))continue;
                int n=snprintf(out->links+used,sizeof(out->links)-used,"%s%.40s: %.100s",used?"\n":"",name,link);
                if(n<0||(size_t)n>=sizeof(out->links)-used)break;used+=(size_t)n;
            }json_free(root);
        }
    }
    buf_free(&b);return 0;
}
static int media_duration(const char *s){
    int total=0;
    while(s&&*s){char *end;long n=strtol(s,&end,10);if(end==s||n<0||n>86400)return 0;
        int mul=*end=='h'?3600:*end=='m'?60:*end=='s'?1:0;if(!mul)return 0;
        if(n> (604800-total)/mul)return 0;total+=(int)(n*mul);s=end+1;
    }return total;
}
static int clip_id_ok(const char *s){return s&&*s&&strlen(s)<80&&strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==strlen(s);}
/* Public channel catalogs do not depend on the account token. This is
 * a read-only compatibility request, with TLS verification and no redirect.
 * No account credentials or integrity-challenge workarounds are used. */
static int media_public_gql(const char *login,int kind,twitch_media_t *out,int max,const char *after,char *next_cursor,size_t next_cap,long *status,int *net,volatile int *abort_flag){
    char check[96],body[4096];
    *status=0;*net=0;
    if(twitch_channel_url(login,check,sizeof(check))<0||max<=0)return -1;
    if(max>VT_MEDIA_MAX)max=VT_MEDIA_MAX;
    const char *types[]={"","ARCHIVE","HIGHLIGHT","UPLOAD"};
    char escaped[VT_MEDIA_CURSOR*2+1],filter[64]="";
    if(kind>=1&&kind<=3)snprintf(filter,sizeof(filter),", type: %s",types[kind]);
    int paging=next_cursor!=NULL, written;
    if(twitch_json_escape(after?after:"",escaped,sizeof(escaped))<0)return -1;
    const char *fields=kind==4?"slug title createdAt durationSeconds url thumbnailURL":"id title createdAt lengthSeconds broadcastType previewThumbnailURL(width:160,height:90)";
    const char *connection=kind==4?"clips":"videos";
    const char *sort=kind==4?", criteria: {period: ALL_TIME, sort: VIEWS_DESC}":", sort: TIME";
    if(paging)
        written=snprintf(body,sizeof(body),"{\"query\":\"query M($after: Cursor) { user(login: \\\"%s\\\") { id %s(first: %d, after: $after%s%s) { edges { cursor node { %s } } pageInfo { hasNextPage } } } }\",\"variables\":{\"after\":%s%s%s}}",login,connection,max,filter,sort,fields,after&&*after?"\"":"",after&&*after?escaped:"null",after&&*after?"\"":"");
    else
        written=snprintf(body,sizeof(body),"{\"query\":\"query { user(login: \\\"%s\\\") { id %s(first: %d%s%s) { edges { node { %s } } } } }\"}",login,connection,max,filter,sort,fields);
    if(written<0||(size_t)written>=sizeof(body))return -1;
    CURL *c=http_new();if(!c){*net=-CURLE_FAILED_INIT;return -1;}
    CURLcode trust=vt_tls_configure(c);
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    struct curl_slist *h=curl_slist_append(NULL,"Client-ID: " TWITCH_CLIENT_ID),*next=h?curl_slist_append(h,"Content-Type: text/plain;charset=UTF-8"):NULL;
    if(!next){curl_slist_free_all(h);http_free(c);*net=-CURLE_OUT_OF_MEMORY;return -1;}h=next;
    buf_t b={0};int n=-1;
    *net=http_verified_read(c,trust,"https://gql.twitch.tv/gql",body,h,NULL,1,&b,status,abort_flag);
    if(kind==4&&!*net&&*status==200&&b.data){
        json_t *check_root=json_parse((const char*)b.data);
        int retry=json_get(check_root,"errors")!=NULL;json_free(check_root);
        if(retry&&!(abort_flag&&*abort_flag)){
            char *field=strstr(body," thumbnailURL");
            if(field)memmove(field,field+strlen(" thumbnailURL"),strlen(field+strlen(" thumbnailURL"))+1);
            buf_free(&b);memset(&b,0,sizeof(b));*status=0;
            *net=http_verified_read(c,trust,"https://gql.twitch.tv/gql",body,h,NULL,1,&b,status,abort_flag);
        }
    }
    if(!*net&&*status==200&&b.data){
        json_t *root=json_parse((const char*)b.data);
        const char *id=json_str(root,"data.user.id","");
        json_t *edges=json_path(root,kind==4?"data.user.clips.edges":"data.user.videos.edges");
        if(numeric_id(id)&&edges&&edges->type==JSON_ARRAY&&!json_get(root,"errors")){
            if(next_cursor&&twitch_parse_media_cursor((const char*)b.data,VT_MEDIA_GQL,kind,next_cursor,next_cap)<0)next_cursor[0]=0;
            n=0;for(json_t *e=edges->child;e&&n<max;e=e->next){
                json_t *j=json_get(e,"node");const char *mid=json_str(j,kind==4?"slug":"id","");
                if(kind==4?!clip_id_ok(mid):!numeric_id(mid))continue;
                twitch_media_t *v=&out[n++];memset(v,0,sizeof(*v));
                snprintf(v->id,sizeof(v->id),"%s",mid);snprintf(v->title,sizeof(v->title),"%s",json_str(j,"title",""));
                snprintf(v->date,sizeof(v->date),"%s",json_str(j,"createdAt",""));
                snprintf(v->channel,sizeof(v->channel),"%s",login);snprintf(v->broadcaster,sizeof(v->broadcaster),"%s",id);
                const char *type=json_str(j,"broadcastType","");
                snprintf(v->type,sizeof(v->type),"%s",kind==4?"clip":!strcmp(type,"HIGHLIGHT")?"highlight":!strcmp(type,"UPLOAD")?"upload":"archive");
                double secs=json_num(j,kind==4?"durationSeconds":"lengthSeconds",0);v->seconds=secs>=0&&secs<=604800?(int)secs:0;
                v->offset=-1;
                if(kind==4){snprintf(v->url,sizeof(v->url),"https://clips.twitch.tv/%s",mid);category_image_url(json_str(j,"thumbnailURL",""),v->thumb,sizeof(v->thumb),160,90);}
                else{snprintf(v->url,sizeof(v->url),"https://www.twitch.tv/videos/%s",mid);category_image_url(json_str(j,"previewThumbnailURL",""),v->thumb,sizeof(v->thumb),160,90);}
            }
        }
        json_free(root);
    }
    buf_free(&b);curl_slist_free_all(h);http_free(c);
    LOGI("media: public catalog kind=%d http=%ld curl=%d count=%d",kind,*status,*net,n);
    return n;
}
/* Public, read-only restriction lookups. Try the modern and legacy fields
 * independently so a removed field cannot invalidate the entire query.
 * Use the same verified HTTPS transport as the public catalog, with native
 * fallback on CA failure. Never infer subscription from an HTTP status. */
static void media_restrictions(twitch_media_t *out,int n,volatile int *abort_flag){
    if(n<1||n>VT_MEDIA_MAX)return;
    CURL *c=http_new();
    CURLcode trust=c?vt_tls_configure(c):CURLE_FAILED_INIT;
    struct curl_slist *h=NULL;
    if(c){
        curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
        h=curl_slist_append(NULL,"Client-ID: " TWITCH_CLIENT_ID);
        struct curl_slist *next=h?curl_slist_append(h,"Content-Type: text/plain;charset=UTF-8"):NULL;
        if(next)h=next;else trust=CURLE_OUT_OF_MEMORY;
    }
    const char *fields[]={"resourceRestriction { type }","restriction { type reason }"};
    int marked=0;
    for(int pass=0;pass<2&&marked<n&&!(abort_flag&&*abort_flag);pass++){
        char body[4096]="{\"query\":\"query { ";size_t used=strlen(body);int count=0;
        for(int i=0;i<n;i++){
            if(out[i].subscriber_only||!numeric_id(out[i].id))continue;
            int k=snprintf(body+used,sizeof(body)-used,"v%d: video(id: \\\"%s\\\") { id %s } ",i,out[i].id,fields[pass]);
            if(k<0||(size_t)k>=sizeof(body)-used-8)break;
            used+=(size_t)k;count++;
        }
        if(!count)break;
        snprintf(body+used,sizeof(body)-used,"}\"}");
        buf_t buf={0};long status=0;
        int net=http_verified_read(c,trust,"https://gql.twitch.tv/gql",body,h,NULL,1,&buf,&status,abort_flag);
        int seen=0,parsed=-1,errors=0;
        if(!net&&status==200&&buf.data){
            parsed=twitch_parse_media_restrictions((const char*)buf.data,out,n,&seen);
            json_t *r=json_parse((const char*)buf.data);errors=json_get(r,"errors")!=NULL;json_free(r);
            if(parsed>=0){marked=0;for(int i=0;i<n;i++)marked+=!!out[i].subscriber_only;}
        }
        LOGI("media restrictions: pass=%d http=%ld net=%d requested=%d seen=%d marked=%d gql_errors=%d parse=%d",pass+1,status,net,count,seen,marked,errors,parsed);
        buf_free(&buf);
    }
    curl_slist_free_all(h);http_free(c);
}
int twitch_fetch_media_page(const char *login,const char *oauth,int kind,twitch_media_t *out,int max,const char *after,int *source,char *next,size_t next_cap,char *err,size_t errlen,volatile int *abort_flag){
    char id[32],url[2048];buf_t b={0};long status=0;int n=-1,net=0;
    int more=after&&*after;
    if(next&&next_cap)next[0]=0;
    if(!out||max<=0||max>VT_MEDIA_MAX||!source||(next&&!next_cap)||(more&&*source==VT_MEDIA_AUTO))return -1;
    if(*source==VT_MEDIA_GQL||!oauth||!*oauth){if(more&&*source!=VT_MEDIA_GQL)goto failed;goto public_catalog;}
    if(media_user_id_detail(login,oauth,id,sizeof(id),&status,&net,abort_flag)<0){LOGW("media: account channel lookup HTTP %ld curl=%d",status,net);goto public_catalog;}
    static const char *types[]={"all","archive","highlight","upload"};
    if(kind==4)snprintf(url,sizeof(url),"https://api.twitch.tv/helix/clips?broadcaster_id=%s&first=%d",id,max);
    else snprintf(url,sizeof(url),"https://api.twitch.tv/helix/videos?user_id=%s&first=%d&type=%s",id,max,types[kind>=0&&kind<4?kind:0]);
    if(more){
        CURL *c=http_new();if(!c)goto failed;
        char *esc=curl_easy_escape(c,after,0);size_t used=strlen(url);
        int k=esc?snprintf(url+used,sizeof(url)-used,"&after=%s",esc):-1;
        curl_free(esc);http_free(c);if(k<0||(size_t)k>=sizeof(url)-used)goto failed;
    }
    net=media_request(url,oauth,NULL,&b,&status,abort_flag);
    if(!net&&status==200){
        json_t *root=json_parse((const char*)b.data),*arr=json_get(root,"data");
        if(arr&&arr->type==JSON_ARRAY){
            if(next&&twitch_parse_media_cursor((const char*)b.data,VT_MEDIA_HELIX,kind,next,next_cap)<0)next[0]=0;
            n=0;for(json_t *j=arr->child;j&&n<max;j=j->next){
                const char *mid=json_str(j,"id","");
                if(kind==4?!clip_id_ok(mid):!numeric_id(mid))continue;
                twitch_media_t *v=&out[n++];memset(v,0,sizeof(*v));
                snprintf(v->id,sizeof(v->id),"%s",mid);snprintf(v->title,sizeof(v->title),"%s",json_str(j,"title",""));
                snprintf(v->date,sizeof(v->date),"%s",json_str(j,"created_at",""));
                snprintf(v->broadcaster,sizeof(v->broadcaster),"%s",id);snprintf(v->channel,sizeof(v->channel),"%s",login);
                snprintf(v->type,sizeof(v->type),"%s",kind==4?"clip":json_str(j,"type","archive"));
                snprintf(v->url,sizeof(v->url),"%s",json_str(j,"url",""));
                category_image_url(json_str(j,"thumbnail_url",""),v->thumb,sizeof(v->thumb),160,90);
                v->seconds=kind==4?(int)json_num(j,"duration",0):media_duration(json_str(j,"duration",""));
                v->offset=(int)json_num(j,"vod_offset",-1);
                snprintf(v->vod_id,sizeof(v->vod_id),"%s",json_str(j,"video_id",""));
            }
        }json_free(root);
    }
    buf_free(&b);LOGI("media: Helix catalog kind=%d HTTP %ld curl=%d count=%d",kind,status,net,n);
    if(n>=0){*source=VT_MEDIA_HELIX;if(kind!=4&&n>0)media_restrictions(out,n,abort_flag);return n;}
public_catalog:
    if(abort_flag&&*abort_flag)return -1;
    if(more&&*source!=VT_MEDIA_GQL)goto failed;
    long public_status=0;int public_net=0;
    n=media_public_gql(login,kind,out,max,after,next,next_cap,&public_status,&public_net,abort_flag);
    /* Preserve compatibility for the initial catalog if a public schema no longer exposes cursors. */
    if(n<0&&!more&&next&&!(abort_flag&&*abort_flag)){
        next[0]=0;n=media_public_gql(login,kind,out,max,NULL,NULL,0,&public_status,&public_net,abort_flag);
    }
    if(n>=0){*source=VT_MEDIA_GQL;if(kind!=4&&n>0)media_restrictions(out,n,abort_flag);return n;}
    if(status==401)snprintf(err,errlen,"Twitch recusou a sessao na API (401); catalogo publico indisponivel. / API session rejected; public catalog unavailable.");
    else if(net<0||public_net<0)snprintf(err,errlen,"Falha de rede/TLS / Network/TLS error (curl %d/%d)",-net,-public_net);
    else snprintf(err,errlen,"Catalogo indisponivel / Catalog unavailable (HTTP %ld/%ld)",status,public_status);
    return -1;
failed:
    snprintf(err,errlen,vt_lang_current()==2?"Não foi possível carregar mais itens. Tente novamente.":"Could not load more items. Try again.");
    return -1;
}
int twitch_fetch_media(const char *login,const char *oauth,int kind,twitch_media_t *out,int max,char *err,size_t errlen,volatile int *abort_flag){
    int source=VT_MEDIA_AUTO;
    return twitch_fetch_media_page(login,oauth,kind,out,max,NULL,&source,NULL,0,err,errlen,abort_flag);
}
int twitch_vod_variants(const char *id,const char *oauth,m3u8_variant_t *out,int max,char *err,size_t errlen,volatile int *abort_flag){
    if(!numeric_id(id))return -1;
    char body[512];snprintf(body,sizeof(body),"{\"query\":\"query { videoPlaybackAccessToken(id: \\\"%s\\\", params: {platform: \\\"web\\\", playerBackend: \\\"mediaplayer\\\", playerType: \\\"site\\\"}) { value signature } }\"}",id);
    CURL *c=http_new();buf_t b={0};long status=0;int n=-1;struct curl_slist *h=NULL;
    if(!c)goto done;
    CURLcode trust=vt_tls_configure(c);
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    h=curl_slist_append(h,"Client-ID: " TWITCH_CLIENT_ID);if(!h)goto done;
    struct curl_slist *next=curl_slist_append(h,"Content-Type: text/plain;charset=UTF-8");if(!next)goto done;h=next;
    if(oauth&&*oauth&&!strpbrk(oauth,"\r\n")){char a[160];snprintf(a,sizeof(a),"Authorization: OAuth %s",oauth);next=curl_slist_append(h,a);if(!next)goto done;h=next;}
    int net=http_verified_read(c,trust,"https://gql.twitch.tv/gql",body,h,oauth,1,&b,&status,abort_flag);
    if(net<0||status!=200){
        if(status==403){
            const char *reason=twitch_vod_rejection((const char*)b.data);
            snprintf(err,errlen,"%s",twitch_vod_access_message(reason));
            LOGW("vod: token request HTTP 403 class=%s curl=%d",reason,-net);
        }
        goto done;
    }
    json_t *root=json_parse((const char*)b.data);
    const char *token=json_str(root,"data.videoPlaybackAccessToken.value",""),*sig=json_str(root,"data.videoPlaybackAccessToken.signature","");
    char *et=*token?curl_easy_escape(c,token,0):NULL,*es=*sig?curl_easy_escape(c,sig,0):NULL;
    static char url[16384];
    int built=et&&es?twitch_build_vod_url(id,et,es,(unsigned)rand(),url,sizeof(url)):-1;
    curl_free(et);curl_free(es);json_free(root);
    if(built<0){snprintf(err,errlen,"VOD playback token missing or URL too long");goto done;}
    net=http_media_get(c,(int)trust,url,&b,&status,abort_flag);
    if(net<0||status!=200){
        if(status==403){
            const char *reason=twitch_vod_rejection((const char*)b.data);
            snprintf(err,errlen,"%s",twitch_vod_access_message(reason));
            LOGW("vod: Usher HTTP 403 class=%s curl=%d",reason,-net);
        }else snprintf(err,errlen,"VOD playlist HTTP %ld curl %d",status,-net);
        goto done;
    }
    LOGI("vod: signed v2 master playlist HTTP 200 bytes=%u",(unsigned)b.size);
    n=m3u8_parse_master((const char*)b.data,out,max);
    if(n<=0){
        if(!strcmp(twitch_vod_rejection((const char*)b.data),"SUBSCRIPTION"))snprintf(err,errlen,"%s",twitch_vod_access_message("SUBSCRIPTION"));
        n=-1;
    }
done:
    if(n<0&&!err[0])snprintf(err,errlen,"VOD unavailable / Vídeo indisponível (HTTP %ld)",status);
    curl_slist_free_all(h);buf_free(&b);http_free(c);return n;
}
int twitch_clip_mp4(const char *id,int max_height,char *url,size_t cap,int *height,char *err,size_t errlen,char *vod,size_t vod_cap,int *offset,volatile int *abort_flag){
    if(!clip_id_ok(id))return -1;
    char body[768];snprintf(body,sizeof(body),"{\"operationName\":\"VideoAccessToken_Clip\",\"variables\":{\"slug\":\"%s\",\"platform\":\"web\"},\"extensions\":{\"persistedQuery\":{\"version\":1,\"sha256Hash\":\"993d9a5131f15a37bd16f32342c44ed1e0b1a9b968c6afdb662d2cddd595f6c5\"}}}",id);
    buf_t b={0};long status=0;int rc=-1;
    CURL *c=http_new();if(!c)return -1;
    CURLcode trust=vt_tls_configure(c);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    struct curl_slist *h=curl_slist_append(NULL,"Client-ID: " TWITCH_CLIENT_ID),*next=h?curl_slist_append(h,"Content-Type: text/plain;charset=UTF-8"):NULL;
    if(!next)goto done_clip;h=next;
    int net=http_verified_read(c,trust,"https://gql.twitch.tv/gql",body,h,NULL,1,&b,&status,abort_flag);
    if(net||status!=200){snprintf(err,errlen,"Clip HTTP %ld / network %d",status,-net);goto done_clip;}
    json_t *root=json_parse((const char*)b.data),*arr=json_path(root,"data.clip.videoQualities");
    const char *token=json_str(root,"data.clip.playbackAccessToken.value",""),*sig=json_str(root,"data.clip.playbackAccessToken.signature","");
    const char *src=NULL;int best=0;
    if(arr&&arr->type==JSON_ARRAY)for(json_t *j=arr->child;j;j=j->next){
        int q=atoi(json_str(j,"quality",""));const char *s=json_str(j,"sourceURL","");
        if(q<160||q>max_height||strncmp(s,"https://",8)||strpbrk(s,"\r\n"))continue;
        if(!src||(q<=360&&(best>360||q>best))||(q>360&&best>360&&q<best)){src=s;best=q;}
    }
    if(json_get(root,"errors"))snprintf(err,errlen,"Clip playback query rejected (GQL)");
    else if(!*token||!*sig)snprintf(err,errlen,"Clip playback token unavailable");
    else if(!src)snprintf(err,errlen,"Clip has no compatible MP4 quality");
    else {
        char *et=curl_easy_escape(c,token,0),*es=curl_easy_escape(c,sig,0);
        if(et&&es){int n=snprintf(url,cap,"%s%c%s%s%s%s",src,strchr(src,'?')?'&':'?',"sig=",es,"&token=",et);if(n>0&&(size_t)n<cap){*height=best;rc=0;}}
        curl_free(et);curl_free(es);
    }
    json_free(root);
done_clip:
    if(rc<0&&!err[0])snprintf(err,errlen,"Clip MP4 unavailable (HTTP %ld)",status);
    LOGI("clip: resolver HTTP %ld result=%d",status,rc);
    if(rc<0&&status==200&&(!vod[0]||*offset<0)&&!(abort_flag&&*abort_flag)&&h){
        snprintf(body,sizeof(body),"{\"query\":\"query { clip(slug: \\\"%s\\\") { video { id } videoOffsetSeconds } }\"}",id);
        long ms=0;
        int mn=http_verified_read(c,trust,"https://gql.twitch.tv/gql",body,h,NULL,1,&b,&ms,abort_flag);
        if(!mn&&ms==200&&b.data)twitch_parse_clip_source((const char*)b.data,vod,vod_cap,offset);
        LOGI("clip: source lookup HTTP %ld net=%d available=%d",ms,mn,vod[0]&&*offset>=0);
    }
    curl_slist_free_all(h);buf_free(&b);http_free(c);return rc;
}
int twitch_create_clip(void *arg,volatile int *abort_flag){
    twitch_clip_job_t *j=arg;buf_t b={0};long status=0;char url[1024];
    j->confirmed=0;j->id[0]=j->url[0]=0;
    if(!j->oauth[0]){snprintf(j->error,sizeof(j->error),"Sign in / Entre na conta");return -1;}
    if(!numeric_id(j->broadcaster)&&media_user_id(j->login,j->oauth,j->broadcaster,sizeof(j->broadcaster),abort_flag)<0){snprintf(j->error,sizeof(j->error),"Channel unavailable");return -1;}
    if(j->duration<5||j->duration>60)return -1;
    if(http_native_identity("https://id.twitch.tv/oauth2/validate",NULL,j->oauth,&b,&status,abort_flag)||status!=200){
        snprintf(j->error,sizeof(j->error),"Session validation failed (HTTP %ld)",status);goto done;
    }
    json_t *identity=json_parse((const char*)b.data),*scopes=json_get(identity,"scopes");
    int live_scope=0,owner_scope=0,editor_scope=0;
    for(int i=0;scopes&&scopes->type==JSON_ARRAY&&i<scopes->count;i++){
        const char *s=json_str(json_at(scopes,i),NULL,"");
        live_scope|=!strcmp(s,"clips:edit");owner_scope|=!strcmp(s,"channel:manage:clips");editor_scope|=!strcmp(s,"editor:manage:clips");
    }
    int identity_ok=!strcmp(json_str(identity,"client_id",""),TWITCH_CLIENT_ID)&&numeric_id(j->user_id)&&!strcmp(json_str(identity,"user_id",""),j->user_id);
    json_free(identity);buf_free(&b);
    if(!identity_ok||(!j->vod_id[0]&&!live_scope)||(j->vod_id[0]&&!editor_scope&&!(owner_scope&&!strcmp(j->broadcaster,j->user_id)))){
        snprintf(j->error,sizeof(j->error),"Missing clip permission; authorize again (VOD: owner/editor)");return -1;
    }
    if(j->vod_id[0]){
        if(!numeric_id(j->vod_id)||!numeric_id(j->user_id)||j->offset<j->duration){snprintf(j->error,sizeof(j->error),"Invalid clip range");return -1;}
        CURL *c=http_new();if(!c)return -1;char *title=curl_easy_escape(c,j->title[0]?j->title:"VitaTwitch clip",0);
        if(!title){http_free(c);return -1;}
        int len=snprintf(url,sizeof(url),"https://api.twitch.tv/helix/videos/clips?broadcaster_id=%s&editor_id=%s&vod_id=%s&vod_offset=%d&duration=%d&title=%s",j->broadcaster,j->user_id,j->vod_id,j->offset,j->duration,title);
        curl_free(title);http_free(c);if(len<0||(size_t)len>=sizeof(url))return -1;
    }else{
        CURL *c=http_new();if(!c)return -1;char *title=curl_easy_escape(c,j->title[0]?j->title:"VitaTwitch clip",0);
        if(!title){http_free(c);return -1;}
        int len=snprintf(url,sizeof(url),"https://api.twitch.tv/helix/clips?broadcaster_id=%s&duration=%d&title=%s",j->broadcaster,j->duration,title);
        curl_free(title);http_free(c);if(len<0||(size_t)len>=sizeof(url))return -1;
    }
    int submit=media_request(url,j->oauth,"",&b,&status,abort_flag);
    if(submit<0||status!=202){
        snprintf(j->error,sizeof(j->error),status==401?"Authorize again / Entre novamente (clip scope)":status==403?"Clips blocked or editor permission required":status==404?"Stream or VOD unavailable":status==429?"Rate limit; wait before publishing":submit<0?"Publication uncertain; check channel before retrying":"Clip request failed (HTTP %ld)",status);goto done;
    }
    json_t *root=json_parse((const char*)b.data);const char *id=json_str(root,"data.0.id","");
    if(clip_id_ok(id))snprintf(j->id,sizeof(j->id),"%s",id);
    json_free(root);
    if(!j->id[0]){snprintf(j->error,sizeof(j->error),"Twitch did not return a clip ID");goto done;}
    snprintf(j->url,sizeof(j->url),"https://clips.twitch.tv/%s",j->id);
    snprintf(url,sizeof(url),"https://api.twitch.tv/helix/clips?id=%s",j->id);
    for(int i=0;i<20&&!(abort_flag&&*abort_flag);i++){
        if(i)for(int k=0;k<30&&!(abort_flag&&*abort_flag);k++)sceKernelDelayThread(100000);
        if(abort_flag&&*abort_flag)break;
        if(!http_native_read(url,NULL,j->oauth,0,&b,&status,abort_flag)&&status==200){
            root=json_parse((const char*)b.data);
            if(!strcmp(json_str(root,"data.0.id",""),j->id))j->confirmed=1;
            json_free(root);if(j->confirmed)break;
        }
    }
    if(!j->confirmed)snprintf(j->error,sizeof(j->error),"Clip requested, not confirmed");
done:
    buf_free(&b);return j->confirmed?0:-1;
}

int twitch_get_variants(const char *channel,const char *oauth,m3u8_variant_t *out,int max,
                        char *err,size_t errlen,volatile int *abort_flag)
{
    return get_variants_profile(channel,oauth,"site",out,max,err,errlen,abort_flag);
}

/* Experimental direct fallback: no external proxy; never swap incompatible
 * renditions. Probe current media, not just the master playlist. The caller
 * reopens its decoder rather than mixing timestamps from two HLS sessions. */
int twitch_find_clean_variant(const char *channel,const char *oauth,const char *current,
                              int width,int height,float fps,m3u8_variant_t *out,
                              volatile int *abort_flag)
{
    static m3u8_variant_t variants[M3U8_MAX_VARIANTS];
    static m3u8_media_t media;
    static const char *profiles[]={"embed","popout","autoplay","site"};
    char err[160];buf_t pl={0};CURL *c=http_new();
    if(!out||!c){http_free(c);return 0;}
    int found=0;
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,3L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,5L);
    for(int p=0;p<4&&!found&&!(abort_flag&&*abort_flag);p++){
        int n=get_variants_profile(channel,oauth,profiles[p],variants,M3U8_MAX_VARIANTS,
                                   err,sizeof(err),abort_flag);
        LOGW("AD profile=%d variants=%d",p,n);
        int best=-1,low=-1;long score=-1,low_score=0;
        for(int i=0;i<n;i++){
            const m3u8_variant_t *v=&variants[i];
            long rank=vt_ad_rank(v,width,height,fps);
            if(rank<0||strncmp(v->url,"https://",8)||!strcmp(v->url,current))continue;
            if(rank>score){best=i;score=rank;}
            if(low<0||rank<low_score){low=i;low_score=rank;}
        }
        int choices[]={best,low};
        for(int k=0;k<2&&!(abort_flag&&*abort_flag);k++){
            int i=choices[k];if(i<0||(k&&i==choices[0]))continue;
            const m3u8_variant_t *v=&variants[i];long status=0;
            int net=http_media_get(c,CURLE_OK,v->url,&pl,&status,abort_flag);
            int parsed=net==0&&status==200?m3u8_parse_media((const char*)pl.data,v->url,&media):-1;
            if(parsed==0&&vt_ad_clean_tail(&media)){
                *out=*v;found=1;
                LOGW("AD clean fallback profile=%d width=%d height=%d fps=%.1f",p,v->width,v->height,v->fps);
                break;
            }
            LOGW("AD candidate rejected profile=%d width=%d height=%d HTTP=%ld net=%d parsed=%d tail_ad=%d",p,v->width,v->height,status,net,parsed,parsed==0&&media.count>0?media.seg[media.count-1].is_ad:-1);
        }
    }
    buf_free(&pl);http_free(c);return found;
}

#endif
