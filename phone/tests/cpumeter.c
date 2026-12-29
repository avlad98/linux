/* Self-checking CPU stress: integer, NEON FP and cache traffic. Freestanding aarch64.
 * Also reports real MHz from the cycle counter.
 * argv[1] = tenths of a second. Prints passes, reference hash and number of wrong results. */
typedef unsigned long u;typedef long l;
static l sc(l n,l a,l b,l c,l d,l e,l f){register l x8 asm("x8")=n,x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c,x3 asm("x3")=d,x4 asm("x4")=e,x5 asm("x5")=f;asm volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory","cc");return x0;}
static u now(void){u t[2];sc(113,1,(l)t,0,0,0,0);return t[0]*1000000000ul+t[1];}
static char out[400];static int on;
static void ps(const char*s){while(*s)out[on++]=*s++;}
static void pn(u v,int b){char t[24];int k=0;do{t[k++]="0123456789abcdef"[v%b];v/=b;}while(v);while(k)out[on++]=t[--k];}
#define W (1<<16) /* 512 KiB: spills L1, exercises L2 */
static u buf[W];static float A[96][96],B[96][96],C[96][96];
static u pass(void){
 u h=0x9e3779b97f4a7c15ul,x=88172645463325252ul;
 for(int i=0;i<W;i++){x^=x<<13;x^=x>>7;x^=x<<17;buf[i]=x*h;}
 for(int r=0;r<4;r++)for(int i=0;i<W;i++){u j=(i*40503u+r)&(W-1);h=(h^buf[j])*0x100000001b3ul;h^=h>>29;h+=h/((buf[i]&0xffff)|1);buf[i]+=h;}
 for(int i=0;i<96;i++)for(int j=0;j<96;j++){A[i][j]=(float)((i*7+j*13)%97)*0.37f;B[i][j]=(float)((i*5+j*3)%89)*0.21f;C[i][j]=0;}
 for(int r=0;r<6;r++)for(int i=0;i<96;i++)for(int k=0;k<96;k++){float a=A[i][k];for(int j=0;j<96;j++)C[i][j]+=a*B[k][j];}
 for(int i=0;i<96;i++)for(int j=0;j<96;j++){union{float f;unsigned v;}q;q.f=C[i][j];h=(h^q.v)*0x100000001b3ul;}
 return h;}
static unsigned pe[32];/* struct perf_event_attr, 128 bytes: hardware cycles */
static u rd(int fd){u v=0;sc(63,fd,(l)&v,8,0,0,0);return v;}
void cmain(l*sp){char*a=(char*)sp[2];u s=0;while(*a)s=s*10+*a++-'0';
 pe[0]=0;pe[1]=128;int fd=sc(241,(l)pe,0,-1,-1,0,0);u ref=pass(),n=0,bad=0,t0=now(),t=t0+s*100000000ul,c0=rd(fd);while(now()<t){n++;if(pass()!=ref)bad++;}
 u c1=rd(fd),t1=now();ps("passes ");pn(n,10);ps(" ref ");pn(ref,16);ps(" wrong ");pn(bad,10);ps(" mhz ");pn((c1-c0)*1000/(t1-t0),10);ps(" pps ");pn(n*10000000000ul/(t1-t0),10);ps("\n");sc(64,1,(l)out,on,0,0,0);sc(94,bad!=0,0,0,0,0,0);}
asm(".globl _start\n_start: mov x0,sp\n and sp,x0,#-16\n b cmain\n");
