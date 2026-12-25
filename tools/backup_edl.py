#!/usr/bin/env python3
# TB371FC EDL 읽기 전용 백업. userdata는 제외한다. 쓰기/지우기 명령은 쓰지 않는다.
import sys,os,re,subprocess,time,hashlib,json
EDL,LOADER,OUT=sys.argv[1:4]
CRIT=set('ssd persist misc keystore frp metadata cdt ddr mdmddr devinfo dip apdp msadp limits limits-cdsp storsec uefivarstore secdata vm-keystore modemst1 modemst2 fsg fsc mdm1m9kefs1 mdm1m9kefs2 mdm1m9kefs3 mdm1m9kefsc'.split())
os.umask(0o077);os.makedirs(OUT,exist_ok=True)
L=open(os.path.join(OUT,'backup.log'),'a')
def log(*a):
    s=time.strftime('%H:%M:%S ')+' '.join(map(str,a));print(s,flush=True);L.write(s+'\n');L.flush()
def edl(args,to):
    try:
        p=subprocess.run([EDL,*args,'--memory=ufs','--loader='+LOADER],cwd=OUT,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=to)
        return p.returncode,p.stdout.decode(errors='replace')
    except subprocess.TimeoutExpired as e: return 'timeout',(e.stdout or b'').decode(errors='replace')
def sha(f):
    h=hashlib.sha256()
    with open(f,'rb') as x:
        while b:=x.read(1<<22):h.update(b)
    return h.hexdigest()
rc,t=edl(['printgpt'],120)
open(os.path.join(OUT,'printgpt.txt'),'w').write(t)
parts=[];lun=None
for l in t.splitlines():
    if m:=re.match(r'Parsing Lun (\d+)',l):lun=int(m[1])
    elif m:=re.match(r'(\S+):\s+Offset 0x\w+, Length 0x(\w+)',l):parts.append((lun,m[1],int(m[2],16)))
log('GPT',rc,'partitions',len(parts))
if len(parts)!=91: log('ABORT: unexpected GPT');sys.exit(2)
# edl의 gpt 명령은 성공으로 끝나도 파일을 만들지 않아서 rs로 섹터를 직접 읽는다.
SECT=[int(x,16) for x in re.findall(r'Total disk size:0x\w+, sectors:0x(\w+)',t)]
os.makedirs(os.path.join(OUT,'gpt'),exist_ok=True)
for n,tot in enumerate(SECT):
    for k,s,c in (('main',0,6),('backup',tot-5,5)):
        f=os.path.join(OUT,'gpt','gpt_%s%d.bin'%(k,n));rc,_=edl(['rs',str(s),str(c),f,'--lun=%d'%n],60)
        ok=rc==0 and os.path.exists(f) and os.path.getsize(f)==c*4096;log('gpt',k,n,'OK' if ok else 'FAIL')
        if not ok:sys.exit(4)
todo=sorted([p for p in parts if p[1]!='userdata'],key=lambda p:(p[1] not in CRIT,p[2]))
res={};bad=[];streak=0
def read(lun,name,size,f):
    global streak
    for a in range(1,4):
        if os.path.exists(f):os.remove(f)
        s=time.time();rc,t=edl(['r',name,f,'--lun=%d'%lun],90+size//(8*10**6));dt=time.time()-s
        got=os.path.getsize(f) if os.path.exists(f) else -1
        if rc==0 and got==size:
            streak=0;return dt
        log('FAIL',name,'try',a,'rc',rc,'size',got,'/',size,'|',t[-300:].replace('\n',' / '));streak+=1
        if streak>=3:log('ABORT: repeated failures');sys.exit(3)
        time.sleep(3)
for i,(lun,name,size) in enumerate(todo,1):
    d=os.path.join(OUT,'lun%d'%lun);os.makedirs(d,exist_ok=True);f=os.path.join(d,name+'.bin')
    dt=read(lun,name,size,f)
    if dt is None:bad.append(name);continue
    h=sha(f);tw=None
    if name in CRIT:
        g=f+'.verify'
        if read(lun,name,size,g) is not None:tw=(sha(g)==h);os.remove(g)
        if not tw:bad.append(name)
    res['lun%d/%s.bin'%(lun,name)]={'size':size,'sha256':h,'reread_match':tw}
    log('%d/%d'%(i,len(todo)),'lun%d'%lun,name,size,'%.1fMB/s'%(size/1e6/max(dt,.01)),'reread',tw)
json.dump(res,open(os.path.join(OUT,'manifest.json'),'w'),indent=1)
open(os.path.join(OUT,'SHA256SUMS'),'w').write(''.join('%s  %s\n'%(v['sha256'],k) for k,v in res.items()))
log('DONE ok',len(res),'bad',bad)
