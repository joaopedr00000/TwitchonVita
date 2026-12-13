#include "lab_policy.h"
#include <assert.h>
int main(void){assert(VT_LAB_ROUNDS==6);assert(vt_lab_profile(0)==0&&vt_lab_profile(3)==3);assert(vt_lab_profile(4)==vt_lab_profile(5));assert(!vt_lab_chat(4)&&vt_lab_chat(5));assert(!vt_lab_end(29999999,0));assert(vt_lab_end(30000000,0)==-1);assert(!vt_lab_end(80000000,59999999));assert(vt_lab_end(90000000,60000000)==1);return 0;}
