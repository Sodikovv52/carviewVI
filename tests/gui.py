"""Проверка окна без захвата мыши и клавиатуры: сообщения уходят только окну, запущенному этим сценарием.
gui.py out_dir команда...   команды: open=путь  click=x,y  rclick=x,y  drag=x0,y0,x1,y1  wheel=x,y,n  key=код  text=строка  wait=с  shot=имя  mem  cpu=с  size=w,h"""
import sys, os, time, ctypes as C, subprocess
from ctypes import wintypes as T
from PIL import Image
U=C.windll.user32; G=C.windll.gdi32; K=C.windll.kernel32; P=C.windll.psapi; U.SetProcessDpiAwarenessContext(C.c_void_p(-4))
for f in ('GetWindowDC','CreateWindowExW'): getattr(U,f).restype=C.c_void_p
G.CreateCompatibleDC.restype=G.CreateCompatibleBitmap.restype=G.SelectObject.restype=C.c_void_p
U.PostMessageW.argtypes=[C.c_void_p,C.c_uint,C.c_size_t,C.c_ssize_t]; K.OpenProcess.restype=C.c_void_p
class PMC(C.Structure): _fields_=[('cb',T.DWORD),('pf',T.DWORD)]+[(n,C.c_size_t) for n in 'peakws ws qpp qp qnpp qnp pagefile peakpage private'.split()]
out=sys.argv[1]; cmds=sys.argv[2:]; exe=os.environ.get('EXE',os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','dist','carviewVI.exe'))
first=[c[5:] for c in cmds[:1] if c.startswith('open=')]; si=subprocess.STARTUPINFO(); si.dwFlags=1; si.wShowWindow=4; t0=time.time(); p=subprocess.Popen([exe]+first,startupinfo=si); wnd=None
def find():
    r=[]
    @C.WINFUNCTYPE(C.c_bool,C.c_void_p,C.c_void_p)
    def cb(h,_):
        q=T.DWORD(); U.GetWindowThreadProcessId(C.c_void_p(h),C.byref(q)); b=C.create_unicode_buffer(64); U.GetClassNameW(C.c_void_p(h),b,64)
        if q.value==p.pid and b.value=='carviewVI': r.append(h)
        return True
    U.EnumWindows(cb,0); return r and r[0]
while not wnd and p.poll() is None and time.time()-t0<15: wnd=find(); time.sleep(.02)
if not wnd: print('окна нет, код',p.poll()); sys.exit(1)
W=C.c_void_p(wnd); U.SetWindowPos(W,C.c_void_p(1),0,0,0,0,0x13)
def title(): b=C.create_unicode_buffer(300); U.GetWindowTextW(W,b,300); return b.value
def post(m,a=0,b=0): U.PostMessageW(W,m,a,b)
def pt(s): x,y=s; return (int(y)&0xffff)<<16|(int(x)&0xffff)
def mem():
    h=C.c_void_p(K.OpenProcess(0x410,0,p.pid)); m=PMC(); m.cb=C.sizeof(m); P.GetProcessMemoryInfo(h,C.byref(m),m.cb); K.CloseHandle(h); return 'память: своя %.0f МБ, рабочая %.0f МБ, пик %.0f МБ'%(m.private/2**20,m.ws/2**20,m.peakws/2**20)
def cpu():
    h=C.c_void_p(K.OpenProcess(0x400,0,p.pid)); a=[C.c_ulonglong() for _ in range(4)]; K.GetProcessTimes(h,*[C.byref(x) for x in a]); K.CloseHandle(h); return (a[2].value+a[3].value)/1e7
def shot(n):
    r=T.RECT(); U.GetClientRect(W,C.byref(r)); w,h=r.right,r.bottom; d=C.c_void_p(U.GetWindowDC(W)); m=C.c_void_p(G.CreateCompatibleDC(d)); b=C.c_void_p(G.CreateCompatibleBitmap(d,w,h)); G.SelectObject(m,b); U.PrintWindow(W,m,3); hd=(C.c_uint32*10)(40,w,(-h)&0xffffffff,1|32<<16,0,0,0,0,0,0); buf=C.create_string_buffer(w*h*4); G.GetDIBits(m,b,0,h,buf,hd,0); Image.frombuffer('RGBA',(w,h),buf,'raw','BGRA',0,1).convert('RGB').save(os.path.join(out,n+'.png')); G.DeleteObject(b); G.DeleteDC(m); U.ReleaseDC(W,d)
if first:
    want=os.path.basename(first[0].rstrip('/\\'))
    while want not in title() and time.time()-t0<20 and p.poll() is None: time.sleep(.01)
    print('открылась за %.2f с: %s'%(time.time()-t0,title())); cmds=cmds[1:]
time.sleep(1.2)
for c in cmds:
    if p.poll() is not None: print('ПРОГРАММА УПАЛА, код %#x, перед %s'%(p.returncode&0xffffffff,c)); sys.exit(2)
    n,_,a=c.partition('=')
    if n in('click','rclick'): q=pt(a.split(',')); d,u=(0x201,0x202) if n=='click' else (0x204,0x205); post(d,1,q); time.sleep(.08); post(u,0,q)
    elif n=='drag':
        x0,y0,x1,y1=map(float,a.split(',')); post(0x201,1,pt((x0,y0))); time.sleep(.05)
        for i in range(1,11): post(0x200,1,pt((x0+(x1-x0)*i/10,y0+(y1-y0)*i/10))); time.sleep(.02)
        post(0x202,0,pt((x1,y1)))
    elif n=='wheel': x,y,k=map(int,a.split(',')); q=T.POINT(x,y); U.ClientToScreen(W,C.byref(q)); [post(0x20a,((120 if k>0 else -120)&0xffff)<<16,pt((q.x,q.y))) or time.sleep(.03) for _ in range(abs(k))]
    elif n=='key': post(0x100,int(a,0),1); post(0x101,int(a,0),1)
    elif n=='text': [post(0x102,ord(k),1) for k in a]
    elif n=='wait': time.sleep(float(a))
    elif n=='shot': time.sleep(.25); shot(a)
    elif n=='mem': print(mem())
    elif n=='cpu': q=cpu(); time.sleep(float(a)); print('процессор в покое: %.3f с за %s с'%(cpu()-q,a))
    elif n=='size': w,h=map(int,a.split(',')); U.SetWindowPos(W,C.c_void_p(1),0,0,w,h,0x12)
    elif n=='title': print(title())
    time.sleep(.15)
if p.poll() is None: post(0x10); 
try: print('закрылась, код',p.wait(5))
except Exception: print('НЕ ЗАКРЫЛАСЬ'); p.kill()
