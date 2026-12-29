/* True core clock from a chain of dependent adds (1 cycle each), light or with a heavy NEON load.
 * argv[1] = tenths of a second, argv[2] = h for heavy. Prints MHz. */
typedef unsigned long u;typedef long l;
static l sc(l n,l a,l b,l c){register l x8 asm("x8")=n,x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c;asm volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2):"memory","cc");return x0;}
static u now(void){u t[2];sc(113,1,(l)t,0);return t[0]*1000000000ul+t[1];}
#define A4 "add %0,%0,%1\n add %0,%0,%1\n add %0,%0,%1\n add %0,%0,%1\n"
#define H4 "add %0,%0,%1\n fmla v0.4s,v16.4s,v17.4s\n add %0,%0,%1\n fmla v1.4s,v16.4s,v17.4s\n add %0,%0,%1\n fmla v2.4s,v16.4s,v17.4s\n add %0,%0,%1\n fmla v3.4s,v16.4s,v17.4s\n"
#define R8(x) x x x x x x x x
static void light(u n){u x=1,y=3;while(n--)asm volatile(R8(A4)R8(A4):"+r"(x):"r"(y));}
static void heavy(u n){u x=1,y=3;while(n--)asm volatile(R8(H4)R8(H4):"+r"(x):"r"(y):"v0","v1","v2","v3","v16","v17");}
void cmain(l*sp){char*a=(char*)sp[2];int h=sp[0]>2;u s=0,n=0;while(*a)s=s*10+*a++-'0';
 u t0=now(),t;do{if(h)heavy(20000);else light(20000);n+=20000;t=now();}while(t<t0+s*100000000ul);
 u m=n*64*1000/(t-t0);char b[12];int k=11;b[k]='\n';do{b[--k]='0'+m%10;m/=10;}while(m);sc(64,1,(l)(b+k),12-k);sc(94,0,0,0);}
asm(".globl _start\n_start: mov x0,sp\n and sp,x0,#-16\n b cmain\n");
