#include "../src/virtual_cursor.h"
#include <cstdio>
static int fails; 
#define EQ(a,b) do{ long long A=(a),B=(b); if(A!=B){printf("FAIL line %d: %lld != %lld\n",__LINE__,A,B);fails++;} }while(0)
// Same call order as the client's AccumulateMouse: get, clamp-set, get, delta, recentre
static int Frame(VirtualCursor& c, uint32_t r1, uint32_t r2, int w=1920,int h=1080){
    int x,y; c.Get(r1,0,x,y); c.Set(VirtualCursor::Clamp(x,w),VirtualCursor::Clamp(y,h),w,h);
    c.Get(r2,0,x,y); int d=x-w/2; c.Set(w/2,h/2,w,h); return d; }
int main(){
    VirtualCursor c; c.Sync(960,540,100,0);
    EQ(Frame(c,100,100),0); EQ(Frame(c,110,110),10); EQ(Frame(c,110,110),0);
    EQ(Frame(c,115,118),8);                       // motion between the two reads kept
    EQ(Frame(c,118+5000,118+5000),5000);          // flick beyond the window not cut
    EQ(Frame(c,118,118),-5000);
    EQ(Frame(c,118,118),0);
    // motion arriving between read and recentre is delivered next frame
    { int x,y; c.Get(128,0,x,y); EQ(x-960,10); c.Set(960,540,1920,1080); c.Get(133,0,x,y); EQ(x-960,5); c.Set(960,540,1920,1080);}    
    // wrap-around of the counter, long random run: total in == total out
    VirtualCursor w; uint32_t r=0xFFFFFF00u; w.Sync(960,540,r,0); long long in=0,out=0; unsigned s=1;
    for(int i=0;i<200000;i++){ s=s*1103515245+12345; int a=(int)((s>>16)%4001)-1990; s=s*1103515245+12345; int b=(int)((s>>16)%41)-20;
        uint32_t r1=r+a, r2=r1+b; in+=a+b; out+=Frame(w,r1,r2); r=r2; }
    EQ(out,in);
    puts(fails?"LOGIC FAILED":"LOGIC OK"); return fails; }
