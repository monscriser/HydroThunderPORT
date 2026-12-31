# pad.py <vendor> <product> <name>: a controller made with uinput; reads "down N"/"up N" lines from stdin.
import fcntl,struct,sys,os,time
f=os.open("/dev/uinput",os.O_WRONLY|os.O_NONBLOCK)
UI=lambda n:0x40045500|n
for e in (1,3): fcntl.ioctl(f,UI(100),e)
for k in (0x130,0x131,0x133,0x134,0x136,0x137,0x138,0x139,0x13a,0x13b,0x13c,0x13d,0x13e): fcntl.ioctl(f,UI(101),k)
lim={0:(0,255),1:(0,255),2:(0,255),3:(0,255),4:(0,255),5:(0,255),16:(-1,1),17:(-1,1)}
for a in lim: fcntl.ioctl(f,UI(103),a)
mx=[0]*64; mn=[0]*64
for a,(l,h) in lim.items(): mn[a]=l; mx[a]=h
os.write(f,struct.pack("80sHHHHi",sys.argv[3].encode(),3,int(sys.argv[1],16),int(sys.argv[2],16),0x111,0)+struct.pack("64i",*mx)+struct.pack("64i",*mn)+bytes(512))
fcntl.ioctl(f,0x5501)
def ev(t,c,v): os.write(f,struct.pack("qqHHi",0,0,t,c,v)+struct.pack("qqHHi",0,0,0,0,0))
for a in (0,1,3,4): ev(3,a,128)
print("ready",flush=True)
for line in sys.stdin:
    t,c,v=map(int,line.split()); ev(t,c,v); time.sleep(.12); ev(t,c,0)
