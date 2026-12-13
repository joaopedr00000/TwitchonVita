#ifndef VT_LAB_POLICY_H
#define VT_LAB_POLICY_H
#define VT_LAB_ROUNDS 6
#define VT_LAB_SECONDS 60
static inline int vt_lab_profile(int i){static const int profiles[]={0,1,2,3,1,1};return i>=0&&i<VT_LAB_ROUNDS?profiles[i]:1;}
static inline int vt_lab_chat(int i){return i==5?1:0;}
/* Start measuring at first picture; timeout separately if no decoded output. */
static inline int vt_lab_end(unsigned long long elapsed,unsigned long long shown){
    if(!shown)return elapsed>=30000000ULL?-1:0;
    return shown>=VT_LAB_SECONDS*1000000ULL?1:0;
}
#endif
