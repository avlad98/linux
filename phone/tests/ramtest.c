/* RAM test, no libc: ramtest <seconds> <MB> <seed>. Fills with address+seed noise, copies, verifies. */
typedef unsigned long u;typedef long l;
static l sc(l n,l a,l b,l c,l d,l e,l f){register l x8 asm("x8")=n,x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c,x3 asm("x3")=d,x4 asm("x4")=e,x5 asm("x5")=f;asm volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory","cc");return x0;}
static u now(void){u t[2];sc(113,1,(l)t,0,0,0,0);return t[0];}
static void ps(const char*s){int n=0;while(s[n])n++;sc(64,1,(l)s,n,0,0,0);}
static void pn(u v){char t[24];int k=24;do{t[--k]='0'+v%10;v/=10;}while(v);sc(64,1,(l)(t+k),24-k,0,0,0);}
static u at(const char*a){u s=0;while(*a)s=s*10+*a++-'0';return s;}
static inline u mix(u x){x*=0x9e3779b97f4a7c15ul;x^=x>>29;return x*0xbf58476d1ce4e5b9ul;}
void cmain(l*sp){u T=at((char*)sp[2]),n=(at((char*)sp[3])<<20)/16,seed=at((char*)sp[4]),r=0,bad=0;
 u*p=(u*)sc(222,0,n*16,3,0x22,-1,0);if((l)p<0&&(l)p>-4096){ps("mmap failed\n");sc(94,2,0,0,0,0,0);}u*q=p+n;T+=now();
 while(now()<T){u k=seed+r*7919,inv=(r&1)?~0ul:0;
  for(u i=0;i<n;i++)p[i]=mix(i+k)^inv;
  for(u i=0;i<n;i+=8){asm volatile("ldp q0,q1,[%0]\nldp q2,q3,[%0,#32]\nstp q0,q1,[%1]\nstp q2,q3,[%1,#32]"::"r"(p+i),"r"(q+i):"v0","v1","v2","v3","memory");}
  for(u i=0;i<n;i++)if(q[i]!=(mix(i+k)^inv))bad++;
  for(u i=n;i--;)if(p[i]!=(mix(i+k)^inv))bad++;
  r++;}
 ps("rounds ");pn(r);ps(" GB_checked ");pn(r*n*16>>30);ps(" bad ");pn(bad);ps("\n");sc(94,bad!=0,0,0,0,0,0);}
asm(".globl _start\n_start: mov x0,sp\n and sp,x0,#-16\n b cmain\n");
