/* OpenSSL 1.1.1 creates a lock for many X509 and SSL objects. On Vita,
 * allocating a kernel synchronization object per lock can exhaust UID
 * resources before malloc itself is exhausted. Use in-process locks.
 * Exclusive locks also implement read locking (conservative but correct).
 * No cryptographic operations, verification policies or keys change.
 */
#include <openssl/crypto.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
static uint32_t owner_id(void){return (uint32_t)sceKernelGetThreadId();}
static void yield_lock(void){sceKernelDelayThread(1000);}
#else
#include <sched.h>
#include <stdatomic.h>
static _Atomic uint32_t next_id=1;
static _Thread_local uint32_t thread_id;
static uint32_t owner_id(void){if(!thread_id)thread_id=atomic_fetch_add(&next_id,1);return thread_id;}
static void yield_lock(void){sched_yield();}
#endif
typedef struct {uint32_t owner;unsigned depth;} vt_crypto_lock;
CRYPTO_RWLOCK *__wrap_CRYPTO_THREAD_lock_new(void){
    return (CRYPTO_RWLOCK*)calloc(1,sizeof(vt_crypto_lock));
}
int __wrap_CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK *opaque){
    if(!opaque)return 0;
    vt_crypto_lock *l=(vt_crypto_lock*)opaque;
    uint32_t me=owner_id();
    if(!me)return 0;
    if(__atomic_load_n(&l->owner,__ATOMIC_ACQUIRE)==me){
        if(l->depth==UINT32_MAX)return 0;
        l->depth++;return 1;
    }
    for(;;){
        uint32_t expected=0;
        if(__atomic_compare_exchange_n(&l->owner,&expected,me,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
            l->depth=1;return 1;
        }
        yield_lock();
    }
}
int __wrap_CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK *l){return __wrap_CRYPTO_THREAD_write_lock(l);}
int __wrap_CRYPTO_THREAD_unlock(CRYPTO_RWLOCK *opaque){
    if(!opaque)return 0;
    vt_crypto_lock *l=(vt_crypto_lock*)opaque;
    if(__atomic_load_n(&l->owner,__ATOMIC_RELAXED)!=owner_id()||!l->depth)return 0;
    if(--l->depth==0)__atomic_store_n(&l->owner,0,__ATOMIC_RELEASE);
    return 1;
}
void __wrap_CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK *opaque){free(opaque);}
int __wrap_CRYPTO_atomic_add(int *val,int amount,int *ret,CRYPTO_RWLOCK *lock){
    (void)lock;
    if(!val||!ret)return 0;
    *ret=__atomic_add_fetch(val,amount,__ATOMIC_SEQ_CST);return 1;
}
