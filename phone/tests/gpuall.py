"""Wide GPU check (OpenGL ES 3.1, headless). usage: EGL_PLATFORM=surfaceless gpuall.py SECONDS REF [test,test]
Each test uses another part of the chip; every picture is compared with the reference (made if REF does not exist, at a safe voltage)."""
import ctypes as C, time, sys, os, hashlib, json
egl=C.CDLL('libEGL.so.1'); gl=C.CDLL('libGLESv2.so.2'); v=C.c_void_p; F=C.c_float
for n in ('eglGetDisplay','eglCreateContext'): getattr(egl,n).restype=v
gl.glGetString.restype=C.c_char_p; gl.glMapBufferRange.restype=v
gl.glClearColor.argtypes=[F]*4; gl.glUniform1f.argtypes=[C.c_int,F]; gl.glClearDepthf.argtypes=[F]
d=v(egl.eglGetDisplay(v(0))); assert egl.eglInitialize(d,None,None); egl.eglBindAPI(0x30A0); cfg=v(); n=C.c_int()
egl.eglChooseConfig(d,(C.c_int*3)(0x3040,0x40,0x3038),C.byref(cfg),1,C.byref(n))
c=v(egl.eglCreateContext(d,cfg,v(0),(C.c_int*5)(0x3098,3,0x30FB,1,0x3038))); assert c.value,'no ES 3.1'
assert egl.eglMakeCurrent(d,v(0),v(0),c); W=H=1024
def gen(f): x=C.c_uint(); f(1,C.byref(x)); return x.value
def prog(*parts):
    p=gl.glCreateProgram()
    for k,s in parts:
        x=gl.glCreateShader(k); b=C.c_char_p(('#version 310 es\nprecision highp float;precision highp int;precision highp sampler2D;precision highp sampler3D;precision highp samplerCube;\n'+s).encode()); gl.glShaderSource(x,1,C.byref(b),None); gl.glCompileShader(x)
        ok=C.c_int(); gl.glGetShaderiv(x,0x8B81,C.byref(ok))
        if not ok.value: l=C.create_string_buffer(3000); gl.glGetShaderInfoLog(x,3000,None,l); raise SystemExit('shader: '+l.value.decode()+s)
        gl.glAttachShader(p,x)
    gl.glLinkProgram(p); ok=C.c_int(); gl.glGetProgramiv(p,0x8B82,C.byref(ok))
    if not ok.value: l=C.create_string_buffer(3000); gl.glGetProgramInfoLog(p,3000,None,l); raise SystemExit('link: '+l.value.decode())
    return p
VS=(0x8B31,'void main(){vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1)*2.-1.;gl_Position=vec4(p,0.,1.);}')
def frag(body,head=''): return prog(VS,(0x8B30,head+'out vec4 o;uint H(uint x){x^=x>>16;x*=0x45d9f3bu;x^=x>>15;x*=0x2c1b3c6du;return x^x>>14;}\nvec4 U(uint x){return vec4(x&255u,x>>8&255u,x>>16&255u,x>>24)/255.;}\nvoid main(){vec2 q=gl_FragCoord.xy/1024.;uvec2 z=uvec2(gl_FragCoord.xy);'+body+'}'))
vao=gen(gl.glGenVertexArrays); gl.glBindVertexArray(vao)
def tex(ifmt,w,h,levels=1,target=0xDE1):
    t=gen(gl.glGenTextures); gl.glBindTexture(target,t); gl.glTexStorage2D(target,levels,ifmt,w,h); return t
def fbo(t,depth=False,samples=0):
    f=gen(gl.glGenFramebuffers); gl.glBindFramebuffer(0x8D40,f)
    if samples:
        r=gen(gl.glGenRenderbuffers); gl.glBindRenderbuffer(0x8D41,r); gl.glRenderbufferStorageMultisample(0x8D41,samples,0x8058,W,H); gl.glFramebufferRenderbuffer(0x8D40,0x8CE0,0x8D41,r)
    else: gl.glFramebufferTexture2D(0x8D40,0x8CE0,0xDE1,t,0)
    if depth:
        r=gen(gl.glGenRenderbuffers); gl.glBindRenderbuffer(0x8D41,r); gl.glRenderbufferStorageMultisample(0x8D41,samples,0x88F0,W,H); gl.glFramebufferRenderbuffer(0x8D40,0x821A,0x8D41,r)
    assert gl.glCheckFramebufferStatus(0x8D40)==0x8CD5; return f
main=fbo(tex(0x8058,W,H),True); ms=fbo(0,True,4); buf=(C.c_ubyte*(W*H*4))()
# textures filled from the CPU with fixed noise, with all smaller levels made by the GPU
noise=b''.join(hashlib.sha512(b'%d'%i).digest() for i in range(16384))
def ntex(ifmt,fmt,typ,wrap=0x2901):
    t=tex(ifmt,512,512,10); gl.glTexSubImage2D(0xDE1,0,0,0,512,512,fmt,typ,noise); gl.glGenerateMipmap(0xDE1)
    gl.glTexParameteri(0xDE1,0x2801,0x2703); gl.glTexParameteri(0xDE1,0x2800,0x2601); gl.glTexParameteri(0xDE1,0x2802,wrap); gl.glTexParameteri(0xDE1,0x2803,0x8370); return t
T8=ntex(0x8058,0x1908,0x1401); T5=ntex(0x8D62,0x1907,0x8363); TS=ntex(0x8C43,0x1908,0x1401)
TA=ntex(0x8058,0x1908,0x1401); gl.glTexParameterf.argtypes=[C.c_uint,C.c_uint,F]; gl.glTexParameterf(0xDE1,0x84FE,8.)
cube=gen(gl.glGenTextures); gl.glBindTexture(0x8513,cube); gl.glTexStorage2D(0x8513,1,0x8058,128,128)
for i in range(6): gl.glTexSubImage2D(0x8515+i,0,0,0,128,128,0x1908,0x1401,noise[i*65536:(i+1)*65536])
vol=gen(gl.glGenTextures); gl.glBindTexture(0x806F,vol); gl.glTexStorage3D(0x806F,1,0x8058,64,64,64); gl.glTexSubImage3D(0x806F,0,0,0,0,64,64,64,0x1908,0x1401,noise)
for u,t,k in ((0,T8,0xDE1),(1,T5,0xDE1),(2,TS,0xDE1),(3,TA,0xDE1),(4,cube,0x8513),(5,vol,0x806F)): gl.glActiveTexture(0x84C0+u); gl.glBindTexture(k,t)
gl.glActiveTexture(0x84C8)
def read(f): gl.glBindFramebuffer(0x8D40,f); gl.glReadPixels(0,0,W,H,0x1908,0x1401,buf); return bytes(buf)
def quad(p,f=None): gl.glBindFramebuffer(0x8D40,main if f is None else f); gl.glViewport(0,0,W,H); gl.glUseProgram(p); gl.glDrawArrays(5,0,4)
def full(p): return lambda:(quad(p),read(main))[1]
tests={}
tests['float']=full(frag('vec4 a=vec4(q,q.yx+.3);for(int i=0;i<300;i++){a=fract(a*1.37+a.yzwx*.61+vec4(.11,.23,.31,.07));a=a*(1.-.2*a.wxyz)+.05*sqrt(a.zwxy+.01);}o=a;'))
tests['trig-exp']=full(frag('vec4 a=vec4(q+.1,q.yx+.4);for(int i=0;i<60;i++){a=sin(a*3.1)*.5+cos(a.yzwx*2.3)*.5;a=abs(a)+.01;a=exp2(-a)+log2(a+1.)*.4;a=pow(a,vec4(1.3))+inversesqrt(a+1.)+atan(a.zwxy,a+.5)*.1;a=fract(a*3.7+q.xyyx+1./(a+2.))+asin(clamp(a.wzyx-1.,-1.,1.))*.01;a=abs(a);}o=fract(a);'))
tests['integer']=full(frag('uint a=H(z.x*1031u+z.y);ivec2 s=ivec2(z);for(uint i=0u;i<60u;i++){a=H(a+i);a^=bitfieldReverse(a*3u);a+=uint(bitCount(a))*77u+uint(findMSB(a|1u));a=a<<(a&15u)|a>>(17u);a+=(a^0x5bd1e995u)/((a&1023u)|1u)+a%((i+7u));s=s*int(a|1u)-(s.yx>>3);a^=bitfieldInsert(uint(s.x),uint(s.y),5,11)+bitfieldExtract(a,9,13);uint hi,lo;umulExtended(a,a+9u,hi,lo);a^=hi+lo;a=a>0x80000000u?~a:a+uint(min(s.x,s.y))+uint(abs(s.x));}o=U(a);'))
tests['half']=full(frag('mediump vec4 a=vec4(q,q.yx+.2);mediump vec4 b=a.wzyx;for(int i=0;i<300;i++){a=fract(a*b+b.yzwx*.73+.13);b=clamp(b*.6+a.zxwy*.5,.05,1.);a=mix(a,b,.3)+max(a.yxwz,b)*.1;}o=fract(a);uint p=packHalf2x16(vec2(a.xy));o=fract(o+vec4(unpackHalf2x16(p),unpackUnorm2x16(H(p)))*.5);'))
TX='layout(binding=0)uniform sampler2D a;layout(binding=1)uniform sampler2D b;layout(binding=2)uniform sampler2D c;layout(binding=3)uniform sampler2D d;layout(binding=4)uniform samplerCube e;layout(binding=5)uniform sampler3D g;\n'
tests['textures']=full(frag('vec4 r=vec4(0.);vec2 p=q;for(int i=0;i<12;i++){r+=texture(a,p*3.1);r+=textureLod(b,p*1.7+r.xy*.1,float(i&7)*.6);r+=textureGrad(d,p*2.,vec2(.02,.001),vec2(.0,.004));r+=texture(c,p.yx*.9+float(i)*.07);r+=textureLod(e,vec3(p-.5,.3-float(i)*.05),0.);r+=textureLod(g,vec3(p,float(i)*.08),0.);r+=texelFetch(a,ivec2(r.xy*97.)&255,1);r+=textureGather(a,p+r.zw*.01);p=fract(p*1.3+r.xy*.21);}o=fract(r*.37);',TX))
GV=(0x8B31,'''flat out uint k;out vec4 c;uint H(uint x){x^=x>>16;x*=0x45d9f3bu;x^=x>>15;x*=0x2c1b3c6du;return x^x>>14;}
void main(){uint t=uint(gl_VertexID/3),m=uint(gl_VertexID%3);uint h=H(t+uint(gl_InstanceID)*65537u),g=H(h+m);vec2 p=vec2(h&1023u,h>>10&1023u)/512.-1.;vec2 e=vec2(g&255u,g>>8&255u)/255.-.5;float s=(h>>28)==0u?.5:.06;k=h;c=vec4(e+.5,float(m)*.5,.5);
mat4 M=mat4(1.);M[0][1]=.1;M[1][0]=-.1;gl_Position=M*vec4(p+e*s,float(h>>20&255u)/128.-1.,1.);gl_Position.w=1.+float(g>>20&15u)*.02;}''')
tri=prog(GV,(0x8B30,'flat in uint k;in vec4 c;out vec4 o;void main(){vec2 g=fwidth(c.xy);o=vec4(fract(c.xyz+vec3(k&255u,k>>8&255u,k>>16&255u)/255.),.4+.3*c.x+g.x*.1);}'))
def triangles(f,blend):
    def r():
        gl.glBindFramebuffer(0x8D40,f); gl.glViewport(0,0,W,H); gl.glClearColor(.1,.2,.3,1.); gl.glClearDepthf(1.); gl.glClearStencil(0); gl.glClear(0x4500); gl.glUseProgram(tri)
        gl.glEnable(0xB71); gl.glDepthFunc(0x203); gl.glEnable(0xB90); gl.glStencilFunc(0x207,1,255); gl.glStencilOp(0x1E00,0x1E02,0x1E02)
        gl.glDrawArraysInstanced(4,0,30000,4)
        gl.glStencilFunc(0x201,3,255)
        if blend: gl.glDepthFunc(0x207); gl.glEnable(0xBE2); gl.glBlendFuncSeparate(0x302,0x303,1,0x303); gl.glDrawArraysInstanced(4,0,30000,2); gl.glBlendEquation(0x8008); gl.glDrawArrays(4,3000,9000); gl.glBlendEquation(0x8006); gl.glDisable(0xBE2)
        gl.glDisable(0xB90); gl.glDisable(0xB71)
        if f!=main: gl.glBindFramebuffer(0x8CA8,f); gl.glBindFramebuffer(0x8CA9,main); gl.glBlitFramebuffer(0,0,W,H,0,0,W,H,0x4000,0x2600)
        return read(main)
    return r
tests['triangles-blend']=triangles(main,True); tests['antialias']=triangles(ms,True)
ssbo=gen(gl.glGenBuffers); gl.glBindBuffer(0x90D2,ssbo); N=1<<18
cs=prog((0x91B9,'''layout(local_size_x=64)in;layout(std430,binding=0)buffer B{uint s;uint pad[3];uint x[];};shared uint t[64];uint H(uint x){x^=x>>16;x*=0x45d9f3bu;x^=x>>15;x*=0x2c1b3c6du;return x^x>>14;}
void main(){uint i=gl_GlobalInvocationID.x,l=gl_LocalInvocationIndex;uint a=H(i);t[l]=a;memoryBarrierShared();barrier();for(int r=0;r<24;r++){uint q=t[(l+uint(r)*7u+1u)&63u];barrier();a=H(a^q)+uint(r);t[l]=a;memoryBarrierShared();barrier();float f=float(a&65535u)*.001;a+=uint(f*f*3.);}x[i]=a;atomicAdd(s,a&65535u);}'''))
def compute():
    gl.glBindBuffer(0x90D2,ssbo); z=(C.c_ubyte*(N*4+16))(); gl.glBufferData(0x90D2,C.c_ssize_t(N*4+16),z,0x88E9); gl.glBindBufferBase(0x90D2,0,ssbo); gl.glUseProgram(cs); gl.glDispatchCompute(N//64,1,1); gl.glMemoryBarrier(0xffffffff-(1<<32) if 0 else -1)
    p=gl.glMapBufferRange(0x90D2,C.c_ssize_t(0),C.c_ssize_t(N*4+16),1); r=C.string_at(p,N*4+16); gl.glUnmapBuffer(0x90D2); return r
tests['compute']=compute
tests['branches']=full(frag('uint a=H(z.x/3u*977u+z.y/5u);float f=q.x;for(int i=0;i<200;i++){uint k=a&7u;if(k==0u){a=H(a);f+=.1;}else if(k<3u){a=a*7u+uint(i);if((a&64u)!=0u)continue;f=sqrt(f+1.);}else if(k==5u){for(int j=0;j<int(a>>4&7u);j++)a^=H(a+uint(j));}else{a=a/3u+0x12345u*k;f=fract(f*1.7);}if(a==0x1234567u)break;if((a>>28)==15u&&i>150)discard;}o=U(a^floatBitsToUint(f));'))
T2=tex(0x8058,W,H); f2=fbo(T2); T3=tex(0x881A,W,H); f3=None
cp=frag('o=texelFetch(a,ivec2(z)^3,0).wxyz*.5+textureLod(a,q.yx,0.)*.5;','layout(binding=6)uniform sampler2D a;')
def copies():
    quad(gradient)
    for i in range(6):
        gl.glBindFramebuffer(0x8CA8,main); gl.glBindFramebuffer(0x8CA9,f2); gl.glBlitFramebuffer(0,0,W,H,(0,W)[i&1],0,(W,0)[i&1],H,0x4000,(0x2600,0x2601)[i&1])
        gl.glActiveTexture(0x84C6); gl.glBindTexture(0xDE1,T2); quad(cp)
        gl.glEnable(0xC11); gl.glScissor(i*100,i*70,50,90); gl.glClearColor(i*.1,.5,.7,1.); gl.glClear(0x4000); gl.glDisable(0xC11)
        gl.glBindFramebuffer(0x8D40,main); gl.glCopyTexSubImage2D(0xDE1,0,17,33,100,200,700,500)
    gl.glActiveTexture(0x84C8); return read(main)
gradient=frag('o=U(H(z.x/4u+z.y*512u));'); tests['copies']=copies
if __name__=='__main__':
    T,ref=float(sys.argv[1]),sys.argv[2]; use=sys.argv[3].split(',') if len(sys.argv)>3 else list(tests)
    good=json.load(open(ref)) if os.path.exists(ref) else {}; new=not good
    print('renderer:',gl.glGetString(0x1F01).decode(),flush=True); s=time.monotonic(); cnt={t:0 for t in use}; bad={}; dt={t:0. for t in use}; gl.glGetError()
    for t in use:
        r=tests[t](); e=gl.glGetError(); assert not e,(t,hex(e)); assert len(set(r[::997]))>8,t+': empty picture'
        if new: 
            good[t]=hashlib.sha1(r).hexdigest()
            for _ in range(4): assert hashlib.sha1(tests[t]()).hexdigest()==good[t],t+' not repeatable'
    if new: json.dump(good,open(ref,'w'))
    while time.monotonic()-s<T:
        for t in use:
            a=time.monotonic(); h=hashlib.sha1(tests[t]()).hexdigest(); dt[t]+=time.monotonic()-a; cnt[t]+=1
            if h!=good[t]: bad[t]=bad.get(t,0)+1
    print('pictures',sum(cnt.values()),'wrong',sum(bad.values()),bad or '','glerror',gl.glGetError(),'| ms:',' '.join(f'{t} {dt[t]/max(cnt[t],1)*1000:.0f}' for t in use),flush=True); sys.exit(bool(bad))
