#include "i18n.h"
#include "auth.h"
#include "secure_storage.h"
#include "json.h"
#include "twitch.h"
#include <stdio.h>
#include <string.h>

#ifndef VT_NO_NET
#include "http.h"
#endif

static void copy_str(char *dst, size_t cap, const char *src)
{
    snprintf(dst, cap, "%s", src ? src : "");
}

int auth_parse_device(const char *json, auth_device_t *d, char *err, size_t errlen)
{
    json_t *r = json_parse(json);
    const char *dc = json_str(r, "device_code", NULL);
    const char *uc = json_str(r, "user_code", NULL);
    int ret = -1;

    memset(d, 0, sizeof(*d));
    if (dc&&*dc&&uc&&*uc&&strlen(dc)<sizeof(d->device_code)&&strlen(uc)<sizeof(d->user_code)) {
        copy_str(d->device_code, sizeof(d->device_code), dc);
        copy_str(d->user_code, sizeof(d->user_code), uc);
        copy_str(d->uri,sizeof(d->uri),"https://www.twitch.tv/activate");
        double interval=json_num(r,"interval",5),expiry=json_num(r,"expires_in",1800);
        d->interval=interval>=1&&interval<=300?(int)interval:5;
        d->expires_in=expiry>=1&&expiry<=3600?(int)expiry:1800;
        ret = 0;
    } else {
        snprintf(err, errlen, vt_msg("Twitch rechazo el inicio de sesion: %s"),
                 json_str(r, "message", vt_msg("respuesta no valida")));
    }
    json_free(r);
    return ret;
}

int auth_parse_token(const char *json, auth_t *a, char *err, size_t errlen)
{
    json_t *r = json_parse(json);
    const char *at = json_str(r, "access_token", NULL);
    int ret = -1;

    if (at && *at && strlen(at)<sizeof(a->access) && strlen(json_str(r,"refresh_token",""))<sizeof(a->refresh)) {
        copy_str(a->access, sizeof(a->access), at);
        const char *rt=json_str(r,"refresh_token",NULL);
        if(rt&&*rt)copy_str(a->refresh,sizeof(a->refresh),rt);
        ret = AUTH_OK;
    } else {
        const char *msg = json_str(r, "message", "");
        if (!strcmp(msg, "authorization_pending"))
            ret = AUTH_PENDING;
        else if (!strcmp(msg, "slow_down"))
            ret = AUTH_SLOW_DOWN;
        else if (!strcmp(msg, "expired_token"))
            snprintf(err, errlen, vt_msg("El codigo ha caducado. Vuelve a intentarlo."));
        else if (!strcmp(msg, "access_denied"))
            snprintf(err, errlen, vt_msg("Has rechazado el acceso en Twitch."));
        else
            snprintf(err, errlen, vt_msg("Error de Twitch: %s"), msg[0] ? msg : vt_msg("respuesta no valida"));
    }
    json_free(r);
    return ret;
}

int auth_parse_validate(const char *json, auth_t *a)
{
    json_t *r = json_parse(json);
    const char *login = json_str(r, "login", NULL);
    const char *uid = json_str(r, "user_id", NULL);
    int ret = -1;
    if (login && uid) {
        copy_str(a->login, sizeof(a->login), login);
        copy_str(a->user_id, sizeof(a->user_id), uid);
        if (!a->display[0])
            copy_str(a->display, sizeof(a->display), login);
        ret = 0;
    }
    json_free(r);
    return ret;
}

/* Read-only legacy migration; never write plaintext credentials. */
int auth_load_legacy(auth_t *a, const char *path)
{
    char line[320];
    FILE *f = fopen(path, "r");
    memset(a, 0, sizeof(*a));
    if (!f)
        return -1;
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            line[--n] = 0;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = 0;
        const char *v = eq + 1;
        if (!strcmp(line, "access")) copy_str(a->access, sizeof(a->access), v);
        else if (!strcmp(line, "refresh")) copy_str(a->refresh, sizeof(a->refresh), v);
        else if (!strcmp(line, "user_id")) copy_str(a->user_id, sizeof(a->user_id), v);
        else if (!strcmp(line, "login")) copy_str(a->login, sizeof(a->login), v);
        else if (!strcmp(line, "display")) copy_str(a->display, sizeof(a->display), v);
        else if (!strcmp(line, "avatar")) copy_str(a->avatar, sizeof(a->avatar), v);
    }
    int rc=ferror(f)?-1:(a->access[0]?0:-1);
    fclose(f);secure_storage_wipe(line,sizeof(line));
    if(rc<0)secure_storage_wipe(a,sizeof(*a));
    return rc;
}

int auth_load(auth_t *a,const char *path){return secure_storage_load(path,a);}
int auth_save(const auth_t *a,const char *path){return secure_storage_save(path,a);}

#ifndef VT_NO_NET
static int post_form(const char *url, const char *form, buf_t *resp, long *status,
                     volatile int *abort_flag)
{
    return http_native_identity(url,form,NULL,resp,status,abort_flag);
}

int auth_device_start(auth_device_t *d, char *err, size_t errlen, volatile int *abort_flag)
{
    buf_t resp = {0};
    long status = 0;
    int ret;
    char form[512];
    snprintf(form, sizeof(form), "client_id=%s&scopes=user%%3Aread%%3Afollows%%20user%%3Awrite%%3Achat%%20clips%%3Aedit%%20channel%%3Amanage%%3Aclips%%20editor%%3Amanage%%3Aclips",
             TWITCH_CLIENT_ID);
    if (post_form("https://id.twitch.tv/oauth2/device", form, &resp, &status, abort_flag) < 0) {
        snprintf(err, errlen, vt_msg("Error de red al contactar id.twitch.tv"));
        if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);
        return -1;
    }
    ret = status==200?auth_parse_device((const char*)resp.data,d,err,errlen):-1;
    if(status!=200)snprintf(err,errlen,"Twitch OAuth HTTP %ld",status);
    if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);
    return ret;
}

int auth_device_poll(const auth_device_t *d, auth_t *a, char *err, size_t errlen,
                     volatile int *abort_flag)
{
    buf_t resp = {0};
    long status = 0;
    int ret;
    char form[768];
    CURL *encoder=http_new();if(!encoder)return -1;
    char *dc=curl_easy_escape(encoder,d->device_code,0);
    if(!dc){http_free(encoder);return -1;}
    snprintf(form, sizeof(form),
             "client_id=%s&scopes=user%%3Aread%%3Afollows%%20user%%3Awrite%%3Achat%%20clips%%3Aedit%%20channel%%3Amanage%%3Aclips%%20editor%%3Amanage%%3Aclips"
             "&device_code=%s&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
             TWITCH_CLIENT_ID,dc);
    secure_storage_wipe(dc,strlen(dc));curl_free(dc);http_free(encoder);
    if (post_form("https://id.twitch.tv/oauth2/token", form, &resp, &status, abort_flag) < 0) {
        secure_storage_wipe(form,sizeof(form));
        if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);
        return AUTH_PENDING; /* transient network error: keep polling */
    }
    auth_t parsed=*a;
    ret=auth_parse_token((const char*)resp.data,&parsed,err,errlen);
    if(ret==AUTH_OK){if(status==200)*a=parsed;else ret=-1;}
    secure_storage_wipe(&parsed,sizeof(parsed));
    secure_storage_wipe(form,sizeof(form));
    if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);
    return ret;
}

static int validate(auth_t *a, volatile int *abort_flag)
{
    buf_t resp={0};long status=0;int ret=-2;
    if(!http_native_identity("https://id.twitch.tv/oauth2/validate",NULL,a->access,&resp,&status,abort_flag)){
        if(status==401)ret=-1;
        else if(status==200){
            json_t *r=json_parse((const char*)resp.data);
            const char *uid=json_str(r,"user_id",""),*cid=json_str(r,"client_id","");
            if(!strcmp(cid,TWITCH_CLIENT_ID)&&*uid&&(!a->user_id[0]||!strcmp(uid,a->user_id)))
                ret=auth_parse_validate((const char*)resp.data,a);
            else ret=-1;
            json_free(r);
        }
    }
    if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);return ret;
}

static int refresh(auth_t *a, char *err, size_t errlen, volatile int *abort_flag)
{
    buf_t resp = {0};
    long status = 0;
    char form[768];
    int ret = -1;
    CURL *c = http_new();
    char *rt;
    if (!c || !a->refresh[0]) {
        http_free(c);
        return -1;
    }
    rt = curl_easy_escape(c, a->refresh, 0);
    if(!rt){http_free(c);return -1;}
    int form_len=snprintf(form, sizeof(form), "client_id=%s&grant_type=refresh_token&refresh_token=%s",
             TWITCH_CLIENT_ID, rt ? rt : "");
    if(rt)secure_storage_wipe(rt,strlen(rt));
    curl_free(rt);
    http_free(c);
    if(form_len<0||form_len>=(int)sizeof(form)){secure_storage_wipe(form,sizeof(form));return -1;}
    if (post_form("https://id.twitch.tv/oauth2/token", form, &resp, &status, abort_flag) < 0)
        ret = -2;
    else if (status==200&&auth_parse_token((const char *)resp.data, a, err, errlen) == AUTH_OK)
        ret = 0;
    secure_storage_wipe(form,sizeof(form));
    if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);
    return ret;
}

int auth_revoke_access(const auth_t *a,volatile int *abort_flag){
    if(!a||!a->access[0])return -1;
    CURL *c=http_new();if(!c)return -1;
    char *token=curl_easy_escape(c,a->access,0);if(!token){http_free(c);return -1;}
    char form[512];int n=snprintf(form,sizeof(form),"client_id=%s&token=%s",TWITCH_CLIENT_ID,token);
    secure_storage_wipe(token,strlen(token));curl_free(token);http_free(c);
    if(n<0||n>=(int)sizeof(form)){secure_storage_wipe(form,sizeof(form));return -1;}
    buf_t b={0};long status=0;
    int rc=post_form("https://id.twitch.tv/oauth2/revoke",form,&b,&status,abort_flag);
    secure_storage_wipe(form,sizeof(form));if(b.data)secure_storage_wipe(b.data,b.cap);buf_free(&b);
    return !rc&&status==200?0:-1;
}

static void fetch_profile(auth_t *a, volatile int *abort_flag)
{
    buf_t resp = {0};
    char err[64];
    if (twitch_gql("{\"query\":\"query { currentUser { displayName profileImageURL(width: 70) } }\"}",
                   a->access, &resp, err, sizeof(err), abort_flag) == 0) {
        json_t *r = json_parse((const char *)resp.data);
        const char *dn = json_str(r, "data.currentUser.displayName", NULL);
        const char *av = json_str(r, "data.currentUser.profileImageURL", NULL);
        if (dn) copy_str(a->display, sizeof(a->display), dn);
        if (av) copy_str(a->avatar, sizeof(a->avatar), av);
        json_free(r);
    }
    if(resp.data)secure_storage_wipe(resp.data,resp.cap);
    buf_free(&resp);
}

int auth_ensure_token(auth_t *a, char *err, size_t errlen, volatile int *abort_flag)
{
    auth_t candidate=*a;
    int r = validate(&candidate, abort_flag);
    if (r == -1) {
        r = refresh(&candidate, err, errlen, abort_flag);
        if (r == 0)
            r = validate(&candidate, abort_flag);
    }
    if(r==0)*a=candidate;
    secure_storage_wipe(&candidate,sizeof(candidate));
    if (r == -1)
        snprintf(err, errlen, vt_msg("La sesion ha caducado. Vuelve a iniciar sesion."));
    else if(r!=0)
        snprintf(err, errlen, vt_msg("No se pudo comprobar la sesion (sin conexion?)"));
    return r;
}
int auth_ensure_valid(auth_t *a,char *err,size_t errlen,volatile int *abort_flag){
    int r=auth_ensure_token(a,err,errlen,abort_flag);
    if(!r)fetch_profile(a,abort_flag);return r;
}
#endif
