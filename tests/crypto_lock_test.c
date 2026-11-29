#include <openssl/crypto.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#define THREADS 4
#define LOOPS 20000
CRYPTO_RWLOCK *__wrap_CRYPTO_THREAD_lock_new(void);
int __wrap_CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK *);
int __wrap_CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK *);
int __wrap_CRYPTO_THREAD_unlock(CRYPTO_RWLOCK *);
void __wrap_CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK *);
int __wrap_CRYPTO_atomic_add(int *,int,int *,CRYPTO_RWLOCK *);
static CRYPTO_RWLOCK *lock;
static int counter,atomic_counter;
static void *worker(void *arg){
    (void)arg;
    for(int i=0;i<LOOPS;i++){
        assert(__wrap_CRYPTO_THREAD_write_lock(lock));
        int value=counter;
        assert(__wrap_CRYPTO_THREAD_read_lock(lock));
        counter=value+1;
        assert(__wrap_CRYPTO_THREAD_unlock(lock));
        assert(__wrap_CRYPTO_THREAD_unlock(lock));
        int result;assert(__wrap_CRYPTO_atomic_add(&atomic_counter,1,&result,NULL));
    }
    return NULL;
}
int main(void){
    CRYPTO_RWLOCK *many[2048];
    for(int i=0;i<2048;i++){many[i]=__wrap_CRYPTO_THREAD_lock_new();assert(many[i]);}
    for(int i=0;i<2048;i++)__wrap_CRYPTO_THREAD_lock_free(many[i]);
    lock=__wrap_CRYPTO_THREAD_lock_new();assert(lock);
    assert(!__wrap_CRYPTO_THREAD_unlock(lock));
    pthread_t threads[THREADS];
    for(int i=0;i<THREADS;i++)assert(!pthread_create(&threads[i],NULL,worker,NULL));
    for(int i=0;i<THREADS;i++)assert(!pthread_join(threads[i],NULL));
    assert(counter==THREADS*LOOPS&&atomic_counter==THREADS*LOOPS);
    __wrap_CRYPTO_THREAD_lock_free(lock);
    puts("PASS 2048 in-memory locks, 80000 synchronized increments, nested locking and atomic refcounts");
    return 0;
}
