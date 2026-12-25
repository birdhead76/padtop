#!/usr/bin/python3 -I
"""Toggle the GNOME overview and time the frames (KMS thread wakeups), CPU wait and page faults."""
import glob,os,sys,time
from gi.repository import Gio,GLib
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
def call(d,o,i,m,a): return bus.call_sync(d,o,i,m,a,None,0,5000,None)
def view(v): call('org.gnome.Shell','/org/gnome/Shell','org.freedesktop.DBus.Properties','Set',GLib.Variant('(ssv)',('org.gnome.Shell','OverviewActive',GLib.Variant('b',v))))
if call('org.gnome.ScreenSaver','/org/gnome/ScreenSaver','org.gnome.ScreenSaver','GetActive',None).unpack()[0]: sys.exit('locked')
pid=next(p.split('/')[2] for p in glob.glob('/proc/[0-9]*/comm') if open(p).read()=='gnome-shell\n' and os.stat(p).st_uid==os.getuid())
kms=next(t for t in glob.glob('/proc/%s/task/*'%pid) if open(t+'/comm').read().startswith('KMS'))
main='/proc/%s/task/%s'%(pid,pid)
def ctx(): return int(open(kms+'/schedstat').read().split()[2])
def sched(): return [int(x)/1e6 for x in open(main+'/schedstat').read().split()[:2]]
def flt(): return int(open(main+'/stat').read().rsplit(')',1)[1].split()[9])
gaps=[];n=0;W=[];R=[];f0=flt()
for k in range(int(sys.argv[1]) if len(sys.argv)>1 else 8):
    for v in (True,False):
        r0,w0=sched(); view(v); end=time.time()+.45; last=ctx(); t=None
        while time.time()<end:
            c=ctx()
            if c!=last:
                x=time.time()
                if t and x-t>.004: gaps.append((x-t)*1e3); n+=1; t=x
                elif not t: t=x
                last=c
            time.sleep(.001)
        r,w=sched(); R.append(r-r0); W.append(w-w0); time.sleep(.5)
gaps.sort(); q=lambda p:gaps[int(p*(len(gaps)-1))]
print('frames/toggle %.1f gap median %.0f p90 %.0f max %.0f ms, >25ms %d%% | main cpu %.0f wait %.0f ms/toggle (max wait %.0f) majflt %d'%(n/len(R),q(.5),q(.9),gaps[-1],100*sum(g>25 for g in gaps)/len(gaps),sum(R)/len(R),sum(W)/len(W),max(W),flt()-f0))
