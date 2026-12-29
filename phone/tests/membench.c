typedef unsigned long u;typedef long l;
static l sc(l n,l a,l b,l c,l d,l e,l f){register l x8 asm("x8")=n,x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c,x3 asm("x3")=d,x4 asm("x4")=e,x5 asm("x5")=f;asm volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory","cc");return x0;}
static u now(void){u t[2];sc(113,1,(l)t,0,0,0,0);return t[0]*1000000000ul+t[1];}
static void pr(const char*s,u v){char b[80];int n=0;while(s[n]){b[n]=s[n];n++;}char t[24];int k=0;do{t[k++]='0'+v%10;v/=10;}while(v);while(k)b[n++]=t[--k];b[n++]='\n';sc(64,1,(l)b,n,0,0,0);}
void _start(void){u N=128ul<<20;char*p=(char*)sc(222,0,N,3,0x22,-1,0);
for(u i=0;i<N;i+=8)*(u*)(p+i)=i;
u t0=now(),by=0,e;do{for(char*q=p;q<p+N;q+=128)asm volatile("ldp q0,q1,[%0]\n ldp q2,q3,[%0,#32]\n ldp q4,q5,[%0,#64]\n ldp q6,q7,[%0,#96]"::"r"(q):"v0","v1","v2","v3","v4","v5","v6","v7");by+=N;e=now()-t0;}while(e<3000000000ul);
pr("read MB/s: ",by*1000/e);
/* pointer chase, 128B stride permuted by LCG */
u n=N/128,x=0;for(u i=0;i<n;i++){u y=(x*1664525+1013904223)&(n-1);*(u**)(p+x*128)=(u*)(p+y*128);x=y;}
u*q=(u*)p;t0=now();for(u i=0;i<8000000;i++)q=(u*)*q;e=now()-t0;asm volatile(""::"r"(q));pr("latency ns: ",e/8000000);sc(94,0,0,0,0,0,0);}
