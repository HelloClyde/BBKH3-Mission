from pathlib import Path
exec(Path('bench_grass.py').read_text(encoding='utf8').split("s.phase='load'")[0])
s.phase='spawn'
for i,k in enumerate([3208,3216,3224,3208]):
 s.reads=[]
 s.invoke('enemy_spawn',k,13+i,42,2,6,10,0,0,0,1,20,80)
 size=sum(z for _,_,_,z in s.reads)
 print('spawn',k,size)
 assert size<1024
def word(key,i=0):
 return int.from_bytes(m.mem_read(syms[key]+i,4),'little')
assert word('pending_count')>0
def tick():
 m.reg_write(UC_MIPS_REG_SP,0x11ff0000)
 m.reg_write(UC_MIPS_REG_RA,STOP)
 m.emu_start(syms['world_prefetch'],STOP,count=100000)
 assert m.reg_read(UC_MIPS_REG_PC)==STOP
for t in range(900):
 if not word('pending_count'):break
 s.reads=[]
 tick()
 assert sum(z for _,_,_,z in s.reads)<=8192
assert not word('pending_count')
d=s.files[s.name]
for i in range(word('enemy_count')):
 k=word('pending',40*i)
 o=struct.unpack_from('<I',d,12)[0]+struct.unpack_from('<I',d,36+12*k)[0]
 n=struct.unpack_from('<H',d,o+6)[0]
 a=struct.unpack_from('<%dI'%(n+1),d,o+12)
 assert m.mem_read(word('enemy_data',4*i),a[-1]-a[0])==d[a[0]:a[-1]]
print('PASS',t,'ticks, all sheets match')
s.invoke('map_enter',int.from_bytes(m.mem_read(0x104793da,2),'little'),15,42)
assert word('enemy_count') and not word('pending_count')
print('PASS revisit')
