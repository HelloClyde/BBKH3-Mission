from test_mission import *
from unicorn.mips_const import UC_MIPS_REG_A1,UC_MIPS_REG_A2,UC_MIPS_REG_A3
from collections import Counter
from pathlib import Path
class Grass(Mission):
 def __init__(self):
  super().__init__()
  self.steps=self.steps[:3];self.phase='city';self.reads=[]
 def file(self,i,a,b,c,d):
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
s.phase='load'
initial_city=struct.unpack('<H',m.mem_read(0x104793da,2))[0]
m.mem_write(0x104793da,struct.pack('<H',408))
m.mem_write(0x1047e7b0,'城外草原'.encode('gbk')+b'\0')
city=initial_city
s.invoke('map_enter',408,15,42)
for i,(kind,x,y) in enumerate([(3208,13,42),(3216,17,42),(3224,15,48)][:int(sys.argv[1])]):
 s.invoke('enemy_spawn',kind,x,y,2,6,10,0,0,0,1,20,80)
s.phase='field';s.frames=0;s.steps=[(69,305,144),(92,162,128),(124,340,162),(146,233,112)]
s.invoke('world_session_run')
print({key:struct.unpack('<I',m.mem_read(syms[key],4))[0] for key in ('enemy_peak','enemy_hits','enemy_misses','logic_steps')})
print('AI',[(m.mem_read(0x104aa9b0+j*424+44,6).hex()) for j in range(3)]);print('frames',s.frames,'label',struct.unpack('<I',m.mem_read(0x104793b0,4))[0])
data=s.files[s.name];_,_,p,n,*_=struct.unpack_from('<8s6I',data);groups=Counter();reads=Counter()
for i,(_,k,o,z) in enumerate(struct.iter_unpack('<HHII',data[32:32+12*15001])):
 if k==1:
  count=struct.unpack_from('<H',data,p+o+6)[0];a=struct.unpack_from('<%dI'%(count+1),data,p+o+12);o=a[0];z=a[-1]-o
  if i in (3205,3206,3217,3218,3221,3222,3225,3229):print('sheet',i,z,count)
 if z:
  for phase,ms,pos,size in s.reads:
   if phase=='field' and o<=pos<o+z:groups[i]+=size;reads[i]+=1
print('field',sum(reads.values()),sum(groups.values()),reads.most_common(18),groups.most_common(12))
assert s.frames==120
if '--device' in sys.argv:assert not any(3200<=k<3700 for k in reads)
s.phase='return'
m.mem_write(0x104793da,struct.pack('<H',city))
s.invoke('map_enter',city,15,42)
assert m.reg_read(UC_MIPS_REG_V0)==1
assert not any(m.mem_read(syms['enemy_bytes'],4))
print('PASS city return, enemy memory released')
