from test_mission import *
from unicorn.mips_const import UC_MIPS_REG_A1,UC_MIPS_REG_A2,UC_MIPS_REG_A3
from collections import Counter
from pathlib import Path
class Grass(Mission):
 def __init__(self):
  super().__init__()
  self.steps=self.steps[:3];self.phase='city';self.reads=[]
 io_ms=0
 gaps=[]
 def file(self,i,a,b,c,d):
  if self.phase=='load' and i==2 and self.handles[d][0]==self.name:
   rate=512 if "--slow" in sys.argv else 1024
   dt=1+(b*c+rate-1)//rate
   self.io_ms+=dt
   if self.wave and max(self.wave.values())<self.ticks+dt:
    self.gaps.append(self.ticks+dt-max(self.wave.values()))
   for h,deadline in list(self.wave.items()):
    if deadline<=self.ticks+dt:
     self.m.mem_write(h+16,words(3))
     del self.wave[h]
    else:self.wave[h]-=dt
  if i==2 and self.handles[d][0]==self.name:self.reads.append((self.phase,self.ticks,self.handles[d][1],b*c))
  return super().file(i,a,b,c,d)
 def call(self,g,i,a,b,c,d):
  if (g,i)==(6,19):
   self.frames+=1
   if self.phase=='field' and self.frames in (1,60,68,118):
    label=struct.unpack('<I',self.m.mem_read(0x104793b0,4))[0]
    assert label==(self.frames<=67),(self.frames,label)
   if self.phase=='field' and self.frames in (1,20,85,118):
    img=Image.frombytes('RGB',(800,480),bytes(self.m.mem_read(self.ptr,800*480*4)),'raw','BGRX')
    img.save('build/grass%d.png'%self.frames)
   return System.call(self,g,i,a,b,c,d)
  if self.phase=='field' and self.ticks>=5100:self.m.emu_stop()
  return super().call(g,i,a,b,c,d)
 def invoke(self,name,*args):
  m=self.m;sp=0x11ff0000
  m.reg_write(UC_MIPS_REG_SP,sp);m.reg_write(UC_MIPS_REG_RA,STOP)
  for reg,value in zip((UC_MIPS_REG_A0,UC_MIPS_REG_A1,UC_MIPS_REG_A2,UC_MIPS_REG_A3),args):m.reg_write(reg,value)
  if len(args)>4:m.mem_write(sp+16,words(*args[4:]))
  m.emu_start(syms[name],STOP,timeout=45000000)
  print(name,hex(m.reg_read(UC_MIPS_REG_PC)),m.reg_read(UC_MIPS_REG_V0),self.ticks,flush=True)
s=Grass();m=s.m
if '--device' in sys.argv:
 m.mem_map(0x12000000,0x400000)
 m.mem_write(ENV,words(0x11000000,0x11000000+18010352,0x12300000,0x12400000))
 m.reg_write(UC_MIPS_REG_SP,0x123fff00)
m.emu_start(BASE,syms['world_session_run'],timeout=30000000)
assert m.reg_read(UC_MIPS_REG_PC)==syms['world_session_run']
def status():
 print([(key,int.from_bytes(m.mem_read(syms[key],4),'little')) for key in ('running','ready','volume') if key in syms], [struct.unpack('<5I',m.mem_read(syms['voices']+8220*i,20)) for i in range(8) if any(m.mem_read(syms['voices']+8220*i+8,4))])
m.mem_write(0x11fe0000,words(0,0x11fe0010,0,1,syms['directory']+10101*12))
s.invoke('sound_api',0x5c,0x11fe0000)
status()
s.phase='load'
initial_city=struct.unpack('<H',m.mem_read(0x104793da,2))[0]
m.mem_write(0x104793da,struct.pack('<H',408))
m.mem_write(0x1047e7b0,'城外草原'.encode('gbk')+b'\0')
city=initial_city
s.invoke('map_enter',408,15,42)
for i,(kind,x,y) in enumerate([(3208,13,42),(3216,17,42),(3224,15,48)][:int(sys.argv[1])]):
 s.invoke('enemy_spawn',kind,x,y,2,6,10,0,0,0,1,20,80)
status()
print('load ms',s.io_ms,'underruns',len(s.gaps),'packets',len(s.pcm_packets),'remaining',len(s.wave))
assert not s.gaps and s.io_ms>10000 and len(s.wave)>=3 and len(s.pcm_packets)>s.io_ms//46
