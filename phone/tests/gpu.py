import ctypes as C,time,sys
egl=C.CDLL('libEGL.so.1');gl=C.CDLL('libGLESv2.so.2');v=C.c_void_p
for n in('eglGetDisplay','eglCreateContext'): getattr(egl,n).restype=v
gl.glGetString.restype=C.c_char_p
d=v(egl.eglGetDisplay(v(0)));assert egl.eglInitialize(d,None,None)
egl.eglBindAPI(0x30A0);cfg=v();n=C.c_int()
egl.eglChooseConfig(d,(C.c_int*3)(0x3040,4,0x3038),C.byref(cfg),1,C.byref(n))
c=v(egl.eglCreateContext(d,cfg,v(0),(C.c_int*3)(0x3098,2,0x3038)));assert c.value
assert egl.eglMakeCurrent(d,v(0),v(0),c)
print('renderer:',gl.glGetString(0x1F01).decode(),'|',gl.glGetString(0x1F02).decode(),flush=True)
W=H=1024;t=C.c_uint();f=C.c_uint()
gl.glGenTextures(1,C.byref(t));gl.glBindTexture(0xDE1,t);gl.glTexImage2D(0xDE1,0,0x1908,W,H,0,0x1908,0x1401,v(0))
gl.glTexParameteri(0xDE1,0x2801,0x2600)
gl.glGenFramebuffers(1,C.byref(f));gl.glBindFramebuffer(0x8D40,f);gl.glFramebufferTexture2D(0x8D40,0x8CE0,0xDE1,t,0)
assert gl.glCheckFramebufferStatus(0x8D40)==0x8CD5
def sh(k,s):
    x=gl.glCreateShader(k);p=C.c_char_p(s);gl.glShaderSource(x,1,C.byref(p),None);gl.glCompileShader(x);return x
p=gl.glCreateProgram()
gl.glAttachShader(p,sh(0x8B31,b'attribute vec2 a;void main(){gl_Position=vec4(a,0.,1.);}'))
gl.glAttachShader(p,sh(0x8B30,b'precision highp float;void main(){vec2 q=gl_FragCoord.xy/1024.;float s=0.;for(int i=0;i<40;i++)s+=sin(q.x*float(i))*0.001;gl_FragColor=vec4(q.x,q.y,0.25,1.+s*0.);}'))
gl.glBindAttribLocation(p,0,b'a');gl.glLinkProgram(p);gl.glUseProgram(p)
q=(C.c_float*8)(-1,-1,1,-1,-1,1,1,1);gl.glVertexAttribPointer(0,2,0x1406,0,0,q);gl.glEnableVertexAttribArray(0);gl.glViewport(0,0,W,H)
buf=(C.c_ubyte*(W*H*4))();T=float(sys.argv[1]);s=time.time();fr=bad=0
while time.time()-s<T:
    gl.glDrawArrays(5,0,4);gl.glReadPixels(0,0,W,H,0x1908,0x1401,buf);fr+=1
    for x,y in((10,10),(500,900),(1000,300)):
        o=(y*W+x)*4
        if abs(buf[o]-x/1024*255)>2 or abs(buf[o+1]-y/1024*255)>2 or abs(buf[o+2]-64)>2: bad+=1
print('frames',fr,'fps %.1f'%(fr/(time.time()-s)),'bad samples',bad,'glerror',gl.glGetError())
