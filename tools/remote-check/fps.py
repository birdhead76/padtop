#!/usr/bin/env python3
# 화면 캡처로 영상 칸(C1)과 점군 칸이 1초에 몇 번 바뀌는지 잰다. fps.py 초
import sys, time, gi, zlib
gi.require_version('Gst','1.0')
from gi.repository import Gst, Gio, GLib
import numpy as np
Gst.init(None); sec=float(sys.argv[1]); b=Gio.bus_get_sync(Gio.BusType.SESSION)
def call(path,iface,m,args=None): return b.call_sync('org.gnome.Mutter.ScreenCast',path,iface,m,args,None,0,5000,None)
S='org.gnome.Mutter.ScreenCast'
s=call('/org/gnome/Mutter/ScreenCast',S,'CreateSession',GLib.Variant('(a{sv})',({},))).unpack()[0]
st=call(s,S+'.Session','RecordMonitor',GLib.Variant('(sa{sv})',('',{'cursor-mode':GLib.Variant('u',0)}))).unpack()[0]
node=[]; loop=GLib.MainLoop()
b.signal_subscribe(S,S+'.Stream','PipeWireStreamAdded',st,None,0,lambda *a:(node.append(a[5].unpack()[0]),loop.quit()))
call(s,S+'.Session','Start'); GLib.timeout_add_seconds(5,loop.quit); loop.run()
p=Gst.parse_launch(f"pipewiresrc path={node[0]} do-timestamp=true always-copy=true ! video/x-raw ! appsink name=a sync=false max-buffers=2 drop=true"); a=p.get_by_name('a'); p.set_state(Gst.State.PLAYING); a.emit('try-pull-sample',5*Gst.SECOND)
R={'영상C1':(480,900,520,900),'점군':(480,900,2300,2700),'시계':(1620,1680,360,540)}; last={}; t={k:[] for k in R}; n=0; t0=time.monotonic()
while time.monotonic()-t0<sec:
    x=a.emit('try-pull-sample',Gst.SECOND)
    if not x: continue
    n+=1; ok,m=x.get_buffer().map(Gst.MapFlags.READ); im=np.frombuffer(m.data,np.uint8).reshape(1840,-1,4)
    for k,(y0,y1,x0,x1) in R.items():
        h=zlib.crc32(im[y0:y1:4,x0:x1:4].tobytes())
        if last.get(k)!=h: last[k]=h; t[k].append(time.monotonic())
    x.get_buffer().unmap(m)
p.set_state(Gst.State.NULL); call(s,S+'.Session','Stop')
print('화면 전체 %.1f/s'%(n/sec), *['| %s %.1f/s 최대간격 %dms'%(k,len(v)/sec,1000*max(np.diff(v)) if len(v)>1 else -1) for k,v in t.items()])
