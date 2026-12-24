"""Испорченные файлы: программа должна ответить словами, а не упасть. fuzz.py сборка рабочая_папка [сколько]"""
import sys, os, shutil, random, subprocess, collections
from concurrent.futures import ThreadPoolExecutor
exe=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','dist','carviewVI-cli.exe'); src,tmp=sys.argv[1:3]; N=int(sys.argv[3]) if len(sys.argv)>3 else 120
def job(i):
    r=random.Random(i); d=os.path.join(tmp,'f%d'%i); shutil.rmtree(d,1); shutil.copytree(src,d); fs=[f for f in os.listdir(d) if f.endswith(('.zft','.zmt','.ctex'))]; body=[f for f in fs if f.count('_')<2 or f.endswith(('.zmt','.ctex'))]; what=[]
    for _ in range(r.choice([1,1,3])):
        f=r.choice(body if r.random()<.7 else fs); p=os.path.join(d,f); b=bytearray(open(p,'rb').read()); k=r.choice(['cut','bytes','head','big','zero','empty'])
        if k=='cut': b=b[:r.randrange(len(b)+1)]
        elif k=='empty': b=b''
        elif k=='zero' and b: a=r.randrange(len(b)); b[a:a+4096]=bytes(len(b[a:a+4096]))
        elif b:
            for _ in range(r.choice([1,8,64,400])):
                a=r.randrange(min(len(b),4096) if k=='head' else len(b)); 
                if k=='big': b[a&~3:(a&~3)+4]=r.choice([b'\xff\xff\xff\xff',b'\xff\xff\xff\x7f',b'\0\0\0\x80'])
                else: b[a]=r.randrange(256)
        open(p,'wb').write(b); what.append(f+':'+k)
    res=[]
    for a in (['check',d],['shot',d,'--out',d+'.png','--view','9','--size','320x200','--lights','head','--mode','panel']):
        try: c=subprocess.run([exe]+a,capture_output=True,timeout=40).returncode&0xffffffff
        except subprocess.TimeoutExpired: c='завис'
        res.append(c)
        if c not in(0,1,2): print('СБОЙ',i,a[0],c if isinstance(c,str) else hex(c),what,flush=True)
    if all(c in(0,1,2) for c in res): shutil.rmtree(d,1)
    try: os.remove(d+'.png')
    except OSError: pass
    return tuple(res)
os.makedirs(tmp,exist_ok=True)
with ThreadPoolExecutor(5) as e: print('итог',collections.Counter(e.map(job,range(N))))
