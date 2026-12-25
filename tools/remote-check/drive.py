#!/usr/bin/env python3
# Mutter RemoteDesktop으로 앱을 조작한다. drive.py seek 횟수 | click x y | drag
import sys, time, random, gi
from gi.repository import Gio, GLib
b=Gio.bus_get_sync(Gio.BusType.SESSION)
R='org.gnome.Mutter.RemoteDesktop'; S='org.gnome.Mutter.ScreenCast'
def call(n,path,iface,m,a=None): return b.call_sync(n,path,iface,m,a,None,0,5000,None)
rs=call(R,'/org/gnome/Mutter/RemoteDesktop',R,'CreateSession').unpack()[0]
sid=call(R,rs,'org.freedesktop.DBus.Properties','Get',GLib.Variant('(ss)',(R+'.Session','SessionId'))).unpack()[0]
ss=call(S,'/org/gnome/Mutter/ScreenCast',S,'CreateSession',GLib.Variant('(a{sv})',({'remote-desktop-session-id':GLib.Variant('s',sid)},))).unpack()[0]
st=call(S,ss,S+'.Session','RecordMonitor',GLib.Variant('(sa{sv})',('',{}))).unpack()[0]
call(R,rs,R+'.Session','Start'); time.sleep(.5)
def move(x,y): call(R,rs,R+'.Session','NotifyPointerMotionAbsolute',GLib.Variant('(sdd)',(st,x*2.0,y*2.0)))
def btn(d): call(R,rs,R+'.Session','NotifyPointerButton',GLib.Variant('(ib)',(0x110,d)))
K=float(sys.argv[2]) if sys.argv[1]=='x' else 1
def click(x,y): move(x-3,y); time.sleep(.3); move(x,y); time.sleep(.3); btn(True); time.sleep(.12); btn(False)
m=sys.argv[1]
if m=='click': click(float(sys.argv[2]),float(sys.argv[3]))
if m=='seek':
    for i in range(int(sys.argv[2])): click(random.randint(300,1160),832); time.sleep(random.choice([.15,.3,.6,1]))
if m=='mix':
    end=time.time()+float(sys.argv[2]); n=0
    while time.time()<end:
        for _ in range(random.randint(1,4)): click(random.randint(300,1160),832); n+=1; time.sleep(random.choice([.1,.3]))
        click(106,832); time.sleep(random.choice([1,3,6]))
    print('seeks',n)
if m=='drag':
    move(300,832); btn(True)
    for r in range(3):
        for x in list(range(300,1160,12))+list(range(1160,300,-12)): move(x,832); time.sleep(.02)
    btn(False)
time.sleep(.3); call(R,rs,R+'.Session','Stop'); print('ok',m)
