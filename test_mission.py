import sys
sys.path.insert(0,'vendor/gba/tests')
from smoke_bua import *
from PIL import Image
from elftools.elf.elffile import ELFFile
with open('build/mission.elf','rb') as f:
 syms={s.name:s['st_value'] for s in ELFFile(f).get_section_by_name('.symtab').iter_symbols()}
class Mission(System):
 def __init__(self):
  self.m=m=Uc(UC_ARCH_MIPS,UC_MODE_MIPS32)
  m.mem_map(BASE,0x2000000)
  m.mem_write(BASE,payload(Path("dist/使命.bua")))
  m.mem_write(ENV,words(0x11000000,0x11f00000,0x11f00000,0x12000000))
  m.reg_write(UC_MIPS_REG_RA,STOP)
  m.reg_write(UC_MIPS_REG_SP,0x11ffff00)
  m.hook_add(UC_HOOK_INTR,self.interrupt)
  self.name=r'D:\Mission\MISSION.HD'
  self.files={self.name:Path('dist/Mission/MISSION.HD').read_bytes()}
  self.files[r'D:\Mission\NO_MXU.TXT']=b''
  self.handles={}
  self.events=[]
  self.ticks=self.frames=self.polls=self.sleeps=self.lcd_updates=self.draws=self.volume_updates=self.tick_step=0
  self.route='media'
  self.foreground=True
  self.clipped=self.pending_frame=self.audio_open=False
  self.xy=None
  self.pcm_packets=[]
  self.steps=[(8,399,97),(23,365,245),(50,247,125),(130,336,120),(160,437,263),(169,238,97),(187,400,143),(196,84,74),(203,370,245),(290,330,141),(320,437,263),(332,238,97),(351,400,143),(360,84,74),(367,370,245),(485,437,263),(496,230,138),(516,410,223)]
  self.seen=[]; self.wave={}
  for name in ('game_entry','title_menu_run','mission_keyboard','world_session_run','system_menu_run','savegame_load','savegame_save'):
   if name in syms:m.hook_add(UC_HOOK_BLOCK,self.hit,name,begin=syms[name],end=syms[name])
 def hit(self,m,pc,size,name):
  self.seen.append(name);print(self.ticks,name,flush=True)
 def call(self,g,i,a,b,c,d):
  if (g,i)==(3,34):
   result=super().call(g,i,a,b,c,d)
   self.wave[b]=max([self.ticks,*self.wave.values()])+46
   self.m.mem_write(b+16,words(18))
   return result
  if (g,i)==(3,25):self.wave.clear()
  if (g,i)==(2,18):
   assert a==3
   self.m.mem_write(b,words(500000,300000,16,512));return 0
  if (g,i)==(2,9):
   return 0 if self.files.pop(self.string(a),None)!=None else -1
  if (g,i)==(2,10):
   src,dst=self.string(a),self.string(b)
   if dst in self.files or src not in self.files:return -1
   self.files[dst]=self.files.pop(src);return 0
  if (g,i)==(6,320):
   self.ticks+=d
   for header,deadline in list(self.wave.items()):
    if self.ticks>=deadline:
     self.m.mem_write(header+16,words(3))
     del self.wave[header]
   if self.steps and self.ticks>=self.steps[0][0]*30:
    _,x,y=self.steps.pop(0)
    self.tap((x*5+2)//3,13+(y*453+271)//272)
   if self.ticks>16500:self.m.emu_stop()
  if (g,i)==(6,313):self.polls=0
  if (g,i)==(6,19):
   self.frames+=1
   if self.frames<6 or self.frames%10==0:
    img=Image.frombytes('RGB',(800,480),bytes(self.m.mem_read(self.ptr,800*480*4)),'raw','BGRX')
    img.save('build/f%d.png'%self.frames)
  return super().call(g,i,a,b,c,d)
if __name__=='__main__':
 s=Mission()
 try:s.m.emu_start(BASE,STOP,timeout=120000000)
 finally:print(hex(s.m.reg_read(UC_MIPS_REG_PC)),s.ticks,s.frames,len(s.pcm_packets),s.files.keys(),s.handles)


 assert s.m.reg_read(UC_MIPS_REG_PC)==STOP and not s.handles and not s.audio_open
 assert s.seen.count("savegame_load")==2 and s.seen.count("world_session_run")==3
 assert s.seen.count("system_menu_run")==3 and s.files[r"D:\Mission\SMH201.SAV"]
 assert any(any(packet) for packet in s.pcm_packets)
 print("PASS save and reload, map, audio, exit")
