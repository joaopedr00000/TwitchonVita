/* Adapted from ThePurpleChat / Cordless inlinekbd.c, MIT, Copyright (c) 2026 Brendon Moncada. See docs/INLINEKBD-LICENSE.txt. */
#include "inlinekbd.h"
#include "ui.h"
#include "log.h"
#include "i18n.h"

#include <string.h>
#include <stdint.h>
#include <stdio.h>

#include <vita2d.h>
#include <psp2/libime.h>
#include <psp2/ctrl.h>
#include <psp2/ime_dialog.h>
#include <psp2/sysmodule.h>

// <= SCE_IME_MAX_TEXT_LENGTH (2048); Discord's message cap is 2000.
#define IME_MAXLEN 150

// Kept alive for the whole session; libime writes into them asynchronously.
// The initial and input buffers are distinct.
static uint8_t    s_work[SCE_IME_WORK_BUFFER_SIZE] __attribute__((aligned(4)));
static SceWChar16 s_initial[IME_MAXLEN + 1];
static SceWChar16 s_text16[IME_MAXLEN + 1];
static char       s_text8[(IME_MAXLEN + 1) * 4];

static bool s_open;
static bool s_secret;
static int s_limit=IME_MAXLEN;
static bool s_dialog;
static int s_pending_dialog;
static bool s_abort;
static bool s_done;
static bool s_committed;
static bool s_inline_live;
static int s_close_result,s_close_attempts;
static int s_dialog_abort_ticks;
static int  s_caret_tick;  // drives the blinking caret in inlinekbd_draw
static int  s_caret_byte;  // caret position as a byte offset into s_text8
static int  s_kbd_top;  // keyboard panel top (screen y) from CHANGE_SIZE; 0=unknown

// UTF-16 -> UTF-8 (surrogate-pair aware).
static void utf16_to_utf8(const SceWChar16 *src, uint8_t *dst)
{
    for(int i=0;i<IME_MAXLEN && src[i];i++){
        uint32_t cp=src[i];
        if(cp>=0xd800&&cp<=0xdbff&&i+1<IME_MAXLEN&&src[i+1]>=0xdc00&&src[i+1]<=0xdfff){
            cp=0x10000+((cp-0xd800)<<10)+(src[++i]-0xdc00);
        }else if(cp>=0xd800&&cp<=0xdfff)cp=0xfffd;
        if(cp<0x80)*dst++=cp;
        else if(cp<0x800){*dst++=0xc0|(cp>>6);*dst++=0x80|(cp&63);}
        else if(cp<0x10000){*dst++=0xe0|(cp>>12);*dst++=0x80|((cp>>6)&63);*dst++=0x80|(cp&63);}
        else {*dst++=0xf0|(cp>>18);*dst++=0x80|((cp>>12)&63);*dst++=0x80|((cp>>6)&63);*dst++=0x80|(cp&63);}
    }
    *dst=0;
}

static void utf8_to_utf16(const uint8_t *src, SceWChar16 *dst)
{
    size_t n = 0;
    while (*src && n < IME_MAXLEN) {
        uint32_t cp = *src++;
        unsigned extra = 0;
        uint32_t minimum = 0;
        if (cp < 0x80) {}
        else if (cp >= 0xC2 && cp <= 0xDF) { cp &= 31; extra = 1; minimum = 0x80; }
        else if (cp >= 0xE0 && cp <= 0xEF) { cp &= 15; extra = 2; minimum = 0x800; }
        else if (cp >= 0xF0 && cp <= 0xF4) { cp &= 7; extra = 3; minimum = 0x10000; }
        else cp = 0xFFFD;
        for (unsigned i = 0; i < extra; i++) {
            if ((*src & 0xC0) != 0x80) { cp = 0xFFFD; minimum = 0; break; }
            cp = (cp << 6) | (*src++ & 63);
        }
        if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        if (cp > 0xFFFF) {
            if (n + 2 > IME_MAXLEN) break;
            cp -= 0x10000; dst[n++] = 0xD800 | (cp >> 10);
            dst[n++] = 0xDC00 | (cp & 1023);
        } else dst[n++] = (SceWChar16)cp;
    }
    dst[n] = 0;
}

static bool dialog_open(void)
{
    SceImeDialogParam p;
    sceImeDialogParamInit(&p);
    p.supportedLanguages = 0;
    p.languagesForced = SCE_FALSE;
    p.type = SCE_IME_TYPE_DEFAULT;
    p.textBoxMode = s_secret?SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD:SCE_IME_DIALOG_TEXTBOX_MODE_DEFAULT;
    p.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
    p.title = (const SceWChar16 *)u"Twitch";
    p.maxTextLength = s_limit;
    p.initialText = s_initial;
    p.inputTextBuffer = s_text16;
    int r = sceImeDialogInit(&p);
    LOGI("[ime] fallback dialog init 0x%08X", (unsigned)r);
    if (r < 0) return false;
    s_dialog = s_open = true;
    return true;
}

void inlinekbd_present(void)
{
    if (s_dialog && s_open) { vita2d_common_dialog_update(); vita2d_wait_rendering_done(); }
}

// UTF-8 byte length of the first `units` UTF-16 code units of `s`. Maps the
// caret index (UTF-16 units) to a byte offset in the UTF-8 text.
static int u16_prefix_bytes(const SceWChar16 *s, int units)
{
    int bytes = 0;
    if(units>IME_MAXLEN)units=IME_MAXLEN;
    for (int i = 0; i < units && s[i]; i++) {
        SceWChar16 c = s[i];
        if ((c & 0xFC00) == 0xD800 && i + 1 < units && (s[i + 1] & 0xFC00) == 0xDC00) {
            bytes += 4; i++;  // surrogate pair: 2 units, 4 bytes
        } else if (c < 0x80)  bytes += 1;
        else if (c < 0x800)   bytes += 2;
        else                  bytes += 3;
    }
    return bytes;
}

// Event handler; fires synchronously from inside sceImeUpdate() on the same
// thread. Reads state and sets flags.
static void ime_handler(void *arg, const SceImeEventData *e)
{
    (void)arg;
    switch (e->id) {
    case SCE_IME_EVENT_UPDATE_TEXT:
        utf16_to_utf8(s_text16, (uint8_t *)s_text8);  // whole buffer -> UTF-8 view
        s_caret_byte = u16_prefix_bytes(s_text16, (int)e->param.text.caretIndex);
        break;
    case SCE_IME_EVENT_UPDATE_CARET:  // arrow keys move the caret
        s_caret_byte = u16_prefix_bytes(s_text16, (int)e->param.caretIndex);
        break;
    case SCE_IME_EVENT_CHANGE_SIZE:  // keyboard panel geometry
        s_kbd_top = (int)e->param.rect.y;
        break;
    case SCE_IME_EVENT_PRESS_ENTER:
        s_committed = true;  s_done = true;
        break;
    case SCE_IME_EVENT_PRESS_CLOSE:
        s_committed = false; s_done = true;
        break;
    default:
        break;
    }
}

static bool open_mode(const char *initial_utf8,bool system,bool secret,int limit)
{
    if (s_open) return false;
    s_secret=secret;s_limit=limit>0&&limit<=IME_MAXLEN?limit:IME_MAXLEN;
    sceSysmoduleLoadModule(SCE_SYSMODULE_IME);

    s_done = s_committed = false;
    s_dialog = false; s_pending_dialog=0; s_abort=false;
    s_inline_live=false;s_close_result=s_close_attempts=s_dialog_abort_ticks=0;
    s_caret_tick = 0;
    s_kbd_top = 0;  // re-learned via CHANGE_SIZE
    memset(s_initial,0,sizeof s_initial);
    memset(s_text16,0,sizeof s_text16);
    if (initial_utf8 && initial_utf8[0]) utf8_to_utf16((const uint8_t *)initial_utf8, s_initial);
    if(s_initial[s_limit-1]>=0xD800&&s_initial[s_limit-1]<=0xDBFF)s_initial[s_limit-1]=0;
    s_initial[s_limit]=0;
    memcpy(s_text16, s_initial, sizeof s_text16);
    if (s_initial[0]) utf16_to_utf8(s_initial, (uint8_t *)s_text8);  // seed the UTF-8 view with the draft
    else s_text8[0] = 0;
    s_caret_byte = (int)strlen(s_text8);  // caret starts at the end of the draft

    SceImeParam p;
    sceImeParamInit(&p);  // sets sdkVersion
    p.supportedLanguages = 0;  // all languages
    p.languagesForced    = SCE_FALSE;
    p.type               = SCE_IME_TYPE_DEFAULT;
    p.option             = SCE_IME_OPTION_NO_ASSISTANCE|(secret?SCE_IME_OPTION_NO_AUTO_CAPITALIZATION:0);  // compact keyboard, no predictive bar
    p.work               = s_work;
    p.arg                = NULL;
    p.handler            = ime_handler;
    p.filter             = NULL;
    p.initialText        = s_initial;  // distinct from inputTextBuffer
    p.maxTextLength      = s_limit;
    p.inputTextBuffer    = s_text16;
    p.enterLabel         = SCE_IME_ENTER_LABEL_SEND;

    vita2d_wait_rendering_done();
    if(system)return dialog_open();
    int r=sceImeOpen(&p);
    LOGI("[ime] inline open 0x%08X",(unsigned)r);
    s_open=true;
    if(r>=0)s_inline_live=true;
    else if((uint32_t)r==(uint32_t)SCE_IME_ERROR_ALREADY_OPENED){s_open=false;return false;} // never close another owner's IME
    else s_pending_dialog=3;
    return true;
}

bool inlinekbd_open(const char *initial_utf8,int limit){return open_mode(initial_utf8,false,false,limit);}
void inlinekbd_wipe(void){if(s_open)return;volatile uint8_t *a=(volatile uint8_t*)s_initial,*b=(volatile uint8_t*)s_text16,*c=(volatile uint8_t*)s_text8,*w=(volatile uint8_t*)s_work;for(size_t i=0;i<sizeof s_initial;i++)a[i]=0;for(size_t i=0;i<sizeof s_text16;i++)b[i]=0;for(size_t i=0;i<sizeof s_text8;i++)c[i]=0;for(size_t i=0;i<sizeof s_work;i++)w[i]=0;s_secret=false;s_caret_byte=0;}
bool inlinekbd_system_modal(void){return s_dialog||s_pending_dialog>0;}

// Finish only after the native keyboard has actually closed. A failed update
// must not create a second IME while the first one is still alive.
static int finish_inline(void)
{
    vita2d_wait_rendering_done();
    int rc=sceImeClose();
    if(rc>=0||(uint32_t)rc==(uint32_t)SCE_IME_ERROR_NOT_OPENED){
        int result=s_close_result;
        utf16_to_utf8(s_text16,(uint8_t *)s_text8);
        LOGI("[ime] close rc=0x%08X result=%d",(unsigned)rc,result);
        s_inline_live=false;s_close_result=0;s_close_attempts=0;
        s_done=s_committed=false;
        if(result==-2){memcpy(s_initial,s_text16,sizeof s_initial);s_pending_dialog=3;return 0;}
        s_open=false;return result;
    }
    if((++s_close_attempts%30)==1)LOGI("[ime] close retry rc=0x%08X",(unsigned)rc);
    // Allow libime to process its outstanding requests before retrying next frame.
    int ur=sceImeUpdate();
    if((uint32_t)ur==(uint32_t)SCE_IME_ERROR_NOT_OPENED){
        int result=s_close_result;
        utf16_to_utf8(s_text16,(uint8_t *)s_text8);
        s_inline_live=false;s_close_result=0;s_close_attempts=0;
        s_done=s_committed=false;
        if(result==-2){memcpy(s_initial,s_text16,sizeof s_initial);s_pending_dialog=3;return 0;}
        s_open=false;return result;
    }
    return 0;
}
void inlinekbd_request_finish(int commit)
{
    if(!s_open)return;
    if(s_pending_dialog){s_pending_dialog=0;s_open=false;return;}
    if(s_dialog){
        if(!commit&&!s_abort){s_abort=true;s_dialog_abort_ticks=0;sceImeDialogAbort();}
        return;
    }
    if(s_close_result){
        // A later button must not change an already accepted Send into Cancel.
        // It can still cancel an automatic fallback that has not opened yet.
        if(!commit&&s_close_result==-2)s_close_result=-1;
        return;
    }
    if(commit)utf16_to_utf8(s_text16,(uint8_t*)s_text8);
    s_close_result=commit?1:-1;
}
int inlinekbd_pump(void)
{
    if(!s_open)return -1;
    if(s_close_result&&s_inline_live)return finish_inline();
    if(s_pending_dialog){
        if(--s_pending_dialog>0)return 0;
        vita2d_wait_rendering_done();
        s_open=false;
        return dialog_open()?0:-1;
    }
    if(s_dialog){
        int status=sceImeDialogGetStatus();
        if(status==SCE_COMMON_DIALOG_STATUS_NONE){
            utf16_to_utf8(s_text16,(uint8_t *)s_text8);
            s_open=s_dialog=false;return -1;
        }
        if(status!=SCE_COMMON_DIALOG_STATUS_FINISHED){
            if(s_abort&&++s_dialog_abort_ticks%30==0)sceImeDialogAbort();
            return 0;
        }
        SceImeDialogResult result={0};
        int r=sceImeDialogGetResult(&result);
        bool ok=!s_abort&&r>=0&&result.button==SCE_IME_DIALOG_BUTTON_ENTER;
        utf16_to_utf8(s_text16,(uint8_t*)s_text8);
        vita2d_wait_rendering_done();
        int tr=sceImeDialogTerm();
        if(tr<0&&sceImeDialogGetStatus()!=SCE_COMMON_DIALOG_STATUS_NONE){
            if((++s_dialog_abort_ticks%30)==1)LOGI("[ime] dialog term retry 0x%08X",(unsigned)tr);
            return 0;
        }
        LOGI("[ime] dialog finished result=%d term=0x%08X",ok,(unsigned)tr);
        s_open=s_dialog=false;return ok?1:-1;
    }
    int update=sceImeUpdate();
    if(s_done){
        inlinekbd_request_finish(s_committed);return finish_inline();
    }
    if(update<0){
        LOGI("[ime] update failed 0x%08X",(unsigned)update);
        if((uint32_t)update==(uint32_t)SCE_IME_ERROR_NOT_OPENED){
            utf16_to_utf8(s_text16,(uint8_t *)s_text8);
            s_inline_live=false;s_open=false;return -1;
        }
        memcpy(s_initial,s_text16,sizeof s_initial);
        s_close_result=-2;return finish_inline();
    }
    return 0;
}

const char *inlinekbd_text(void){return s_text8;}
int inlinekbd_copy(char *out,size_t cap){if(!out||!cap)return 0;size_t n=strlen(s_text8);if(n>=cap){out[0]=0;return 0;}memcpy(out,s_text8,n+1);return 1;}
bool inlinekbd_active(void){return s_open;}
void inlinekbd_draw(const char *title){
    if(!s_open||s_dialog||s_pending_dialog||s_close_result)return;
    s_caret_tick++;
    int top=(s_kbd_top>120&&s_kbd_top<SCREEN_H)?s_kbd_top:300;
    int y=top>200?top-172:16;
    vita2d_draw_rectangle(0,0,SCREEN_W,top,RGBA8(0,0,0,110));
    ui_round_rect(24,y,912,144,10,C_PANEL);
    ui_text_fit(40,y+29,760,C_WHITE,1.0f,title?title:"Twitch");
    int count=0;while(count<s_limit&&s_text16[count])count++;
    char n[24];snprintf(n,sizeof(n),"%d/%d",count,s_limit);
    ui_text_fit(820,y+29,100,C_GREY,.8f,n);
    const char *t=s_text8;
    /* Follow the caret; never begin in a UTF-8 continuation byte. */
    int start=s_caret_byte>100?s_caret_byte-100:0;
    int len=(int)strlen(t);if(start>len)start=len;
    while(start<len&&((unsigned char)t[start]&0xc0)==0x80)start++;
    ui_text_fit(40,y+65,876,C_WHITE,.95f,t[0]?t+start:"...");
    if((s_caret_tick/28)%2==0)ui_text(40,y+86,C_PURPLE,.8f,"|");
    ui_text_fit(40,y+124,876,C_GREY,.8f,vt_lang_current()==2?"START: cancelar | SELECT: confirmar":vt_lang_current()==1?"START: cancelar | SELECT: confirmar":"START: cancel | SELECT: confirm");
}
