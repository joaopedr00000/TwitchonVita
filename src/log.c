#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
static SceKernelLwMutexWork g_mtx;
static int g_mtx_ok;
#define LOCK()   do { if (g_mtx_ok) sceKernelLockLwMutex(&g_mtx, 1, NULL); } while (0)
#define UNLOCK() do { if (g_mtx_ok) sceKernelUnlockLwMutex(&g_mtx, 1); } while (0)
static unsigned long long now_ms(void) { return sceKernelGetProcessTimeWide() / 1000ULL; }
#else
#include <time.h>
#define LOCK()   do { } while (0)
#define UNLOCK() do { } while (0)
static unsigned long long now_ms(void) { return (unsigned long long)clock() * 1000ULL / CLOCKS_PER_SEC; }
#endif

#define LOG_MAX_BYTES (1024 * 1024)

static FILE *g_f;
static long g_written;
static int g_full;
static unsigned long long g_last_flush;
static char current_path[512],previous_path[512];
static int diagnostic,private_mode;
void log_set_diagnostic(int on){__atomic_store_n(&diagnostic,!!on,__ATOMIC_RELAXED);}
void log_set_private(int on){__atomic_store_n(&private_mode,!!on,__ATOMIC_RELAXED);}

void log_open(const char *path, const char *prev_path)
{
#ifdef __vita__
    if (!g_mtx_ok && sceKernelCreateLwMutex(&g_mtx, "vt_log", 0, 0, NULL) >= 0)
        g_mtx_ok = 1;
    sceIoRemove(prev_path);
    sceIoRename(path, prev_path);
#else
    remove(prev_path);
    rename(path, prev_path);
#endif
    snprintf(current_path,sizeof(current_path),"%s",path);snprintf(previous_path,sizeof(previous_path),"%s",prev_path);
    g_f = fopen(path, "w");
    g_written = 0;
    g_full = 0;
    g_last_flush=0;
}

int log_is_open(void){LOCK();int ok=g_f!=NULL&&!ferror(g_f);UNLOCK();return ok;}

void log_close(void)
{
    LOCK();
    if (g_f) {
        fclose(g_f);
        g_f = NULL;
    }
    UNLOCK();
}

/* Never serialize untrusted string arguments. Numeric diagnostics remain.
 * Call sites use constant format strings; unknown conversions fail closed. */
static int numeric_format(const char *fmt)
{
    for(const char *p=fmt;*p;p++){
        if(*p!='%')continue;
        p++;if(!*p)return 0;if(*p=='%')continue;
        p+=strspn(p,"-+ #0.123456789*");
        p+=strspn(p,"hljztL");
        if(!*p||!strchr("diouxXfFeEgGaA",*p))return 0;
    }
    return 1;
}
void log_write(char level, const char *fmt, ...)
{
    if(__atomic_load_n(&private_mode,__ATOMIC_RELAXED)||(level=='I'&&!__atomic_load_n(&diagnostic,__ATOMIC_RELAXED)))return;
    char line[512];
    unsigned long long ms = now_ms();
    int n = snprintf(line, sizeof(line), "[%5llu.%03llu] %c ", ms / 1000ULL, ms % 1000ULL, level);
    va_list ap;
    va_start(ap, fmt);
    if(numeric_format(fmt))vsnprintf(line + n, sizeof(line) - (size_t)n - 1, fmt, ap);
    else snprintf(line+n,sizeof(line)-(size_t)n-1,"[redacted] %s",fmt);
    va_end(ap);
    /* one entry per line: flatten embedded newlines */
    for (char *p = line + n; *p; p++)
        if (*p == '\n' || *p == '\r')
            *p = ' ';
    strcat(line, "\n");

    LOCK();
    if (g_f && !g_full) {
        if (g_written + (long)strlen(line) > LOG_MAX_BYTES) {
            fputs("--- log lleno (1 MB), no se escribe mas ---\n", g_f);
            g_full = 1;
        } else {
            fputs(line, g_f);
            g_written += (long)strlen(line);
        }
        /* flushing every line blocked whichever thread logged (the video thread
         * too) on memory-card writes: errors go out at once, the rest at most
         * once per second */
        if (level == 'E' || strncmp(fmt, "startup:", 8) == 0 || ms - g_last_flush >= 1000ULL || g_full) {
            fflush(g_f);
            g_last_flush = ms;
        }
    }
#ifndef __vita__
    if (!g_f)
        fputs(line, stderr);
#endif
    UNLOCK();
}

const char *log_url(const char *url, char *out, int cap)
{
    (void)url;
    if(cap>0)snprintf(out,(size_t)cap,"[URL redacted]");
    return out;
}

int log_clear(void){
    LOCK();
    if(g_f)fclose(g_f);
    g_f=NULL;
    remove(previous_path);remove(current_path);
    g_f=fopen(current_path,"w");g_written=0;g_full=0;
    int ok=g_f!=NULL;UNLOCK();return ok?0:-1;
}
int log_tail(char *out,size_t cap){
    if(!out||cap<2)return -1;
    out[0]=0;LOCK();if(g_f)fflush(g_f);
    FILE *f=fopen(current_path,"rb");int rc=-1;
    if(f){
        if(fseek(f,0,SEEK_END)==0){
            long size=ftell(f);if(size>=0){
                long start=size>(long)(cap-1)?size-(long)(cap-1):0;
                if(fseek(f,start,SEEK_SET)==0){size_t n=fread(out,1,cap-1,f);out[n]=0;rc=0;}
            }
        }fclose(f);
    }UNLOCK();return rc;
}
int log_export(const char *path){
    if(!path||!strcmp(path,current_path)||!strcmp(path,previous_path))return -1;
    char temp[512],buf[4096];int n=snprintf(temp,sizeof(temp),"%s.tmp",path);
    if(n<0||n>=(int)sizeof(temp))return -1;
    LOCK();if(g_f)fflush(g_f);FILE *out=fopen(temp,"wb");int ok=out!=NULL;
    const char *sources[]={previous_path,current_path};
    for(int i=0;i<2&&ok;i++){
        FILE *in=fopen(sources[i],"rb");if(!in)continue;
        size_t remaining=LOG_MAX_BYTES;while(remaining){
            size_t k=fread(buf,1,remaining<sizeof(buf)?remaining:sizeof(buf),in);
            if(!k){if(ferror(in))ok=0;break;}if(fwrite(buf,1,k,out)!=k){ok=0;break;}remaining-=k;
        }fclose(in);
    }
    if(out&&fclose(out)!=0)ok=0;
    if(ok&&rename(temp,path)!=0)ok=0;
    if(!ok)remove(temp);
    UNLOCK();return ok?0:-1;
}
