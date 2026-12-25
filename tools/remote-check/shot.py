#!/usr/bin/env python3
# Mutter ScreenCast로 화면을 PNG로 저장. shot.py 폴더 장수 간격초
import sys, time, gi
gi.require_version('Gst','1.0')
from gi.repository import Gst, Gio, GLib
Gst.init(None); d,n,gap=sys.argv[1],int(sys.argv[2]),float(sys.argv[3])
b=Gio.bus_get_sync(Gio.BusType.SESSION)
def call(path,iface,m,args=None): return b.call_sync('org.gnome.Mutter.ScreenCast',path,iface,m,args,None,0,5000,None)
s=call('/org/gnome/Mutter/ScreenCast','org.gnome.Mutter.ScreenCast','CreateSession',GLib.Variant('(a{sv})',({},))).unpack()[0]
st=call(s,'org.gnome.Mutter.ScreenCast.Session','RecordMonitor',GLib.Variant('(sa{sv})',('',{'cursor-mode':GLib.Variant('u',0)}))).unpack()[0]
node=[]; loop=GLib.MainLoop()
b.signal_subscribe('org.gnome.Mutter.ScreenCast','org.gnome.Mutter.ScreenCast.Stream','PipeWireStreamAdded',st,None,0,lambda *a:(node.append(a[5].unpack()[0]),loop.quit()))
call(s,'org.gnome.Mutter.ScreenCast.Session','Start'); GLib.timeout_add_seconds(5,loop.quit); loop.run(); print('node',node)
p=Gst.parse_launch(f"pipewiresrc path={node[0]} do-timestamp=true always-copy=true ! videoconvert ! video/x-raw,format=RGB ! appsink name=a sync=false max-buffers=1 drop=true"); a=p.get_by_name('a'); p.set_state(Gst.State.PLAYING)
x0=a.emit('try-pull-sample',5*Gst.SECOND)
for i in range(n):
    x=a.emit('try-pull-sample',Gst.SECOND) or x0
    if not x: print('no frame',i); continue
    c=x.get_caps().get_structure(0); w,h=c.get_value('width'),c.get_value('height'); ok,m=x.get_buffer().map(Gst.MapFlags.READ)
    open(f'{d}/s{i}.ppm','wb').write(b'P6 %d %d 255\n'%(w,h)+bytes(m.data)); x.get_buffer().unmap(m); print(i,w,h,len(m.data) if False else ''); time.sleep(gap)
p.set_state(Gst.State.NULL); call(s,'org.gnome.Mutter.ScreenCast.Session','Stop')
