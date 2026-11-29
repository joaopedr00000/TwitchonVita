#include "buf.h"
#include <assert.h>
int main(void){
    buf_t b={0};
    assert(buf_append(&b,"a",1)==0);
    assert(buf_append(&b,"x",SIZE_MAX)==-1);
    assert(buf_append(&b,NULL,1)==-1);
    assert(b.size==1&&b.data[0]=='a'&&b.data[1]==0);
    buf_free(&b);
    return 0;
}
