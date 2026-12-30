from pathlib import Path
import os,sys,subprocess,hashlib
from concurrent.futures import ThreadPoolExecutor
os.chdir(Path(__file__).resolve().parent)
sdk=Path('sdk').resolve()
sys.path.insert(0,str(sdk))
from h3_bua import pack_elf
gcc=Path(os.getenv('H3_TOOLCHAIN','sdk/.toolchain/bin'))/'mipsel-none-elf-gcc.exe'
flags=['-EL','-mips32','-mabi=32','-msoft-float','-G0','-mno-abicalls','-fno-pic','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-ffunction-sections','-fdata-sections','-fno-strict-aliasing','-fno-delete-null-pointer-checks','-fwrapv','-fsigned-char','-ftrivial-auto-var-init=zero','-fexec-charset=GBK','-Isrc','-Inative','-I'+str(sdk/'include')]
Path('dist/Mission').mkdir(parents=True,exist_ok=True)
Path('build').mkdir(exist_ok=True)
sources=[p for d in [Path('src'),Path('native'),sdk/'runtime'] for p in sorted(d.rglob('*')) if p.suffix in ['.c','.S']]
newest=max(p.stat().st_mtime_ns for p in [Path(__file__),Path('data/minimap.bin'),*Path('src').glob('*.h'),*Path('native').rglob('*.h'),sdk/'include/h3.h'])
def compile(src):
 obj=Path('build')/(src.parent.name+'_'+src.name+'.o')
 if not obj.exists() or obj.stat().st_mtime_ns<max(newest,src.stat().st_mtime_ns):
  extra=['-Wno-address-of-packed-member','-Wno-stringop-overflow','-Wno-incompatible-pointer-types','-Wno-int-conversion'] if src.parts[0]=='native' else ['-Wall','-Wextra','-Werror']
  subprocess.run([gcc,*flags,*extra,'-c',src,'-o',obj],check=True)
 return obj
with ThreadPoolExecutor(6) as pool:objs=list(pool.map(compile,sources))
assert len(set(objs))==len(objs)
elf=Path('build/mission.elf')
subprocess.run([gcc,*flags,'-nostdlib','-Wl,--gc-sections,--build-id=none,-T,src/mission.ld,-Map,build/mission.map','-o',elf,*objs,'-lgcc'],check=True)
data=pack_elf(elf,'使命',276,Path('inputs/icon.png') if Path('inputs/icon.png').exists() else None)
Path('dist/使命.bua').write_bytes(data)
print(len(data),hashlib.sha256(data).hexdigest())
if not __debug__:raise SystemExit('Run Python without -O')
sys.path.insert(0,str(sdk/'tests'))
from check import verify
verify(Path('dist/使命.bua'),elf,'使命',276)
