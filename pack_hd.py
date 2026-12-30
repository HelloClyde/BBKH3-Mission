"""Build the H3 package from the user's 2K beta6 texture library and R1 game data."""
import io,struct,sys,zipfile,zlib,os,re,json
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor

import numpy as np,zstandard
from PIL import Image
OUT=Path('build/hdframes')
def init(path):
 global z,dec
 z=zipfile.ZipFile(path)
 dec=zstandard.ZstdDecompressor()
def decode(a,j):
 _,_,p,n,c,w,h,ac,pc=struct.unpack_from('<QQQ6I',a,32+48*j)
 raw=dec.decompress(a[p:p+n])
 if j==0:return struct.unpack('<4s7I',raw)
 sig,l,m,b=struct.unpack_from('<4sIII',raw)
 assert sig==b'WPI1' and c==2 and len(raw)==16+l+m+b
 im=Image.open(io.BytesIO(raw[16:16+l])).convert('RGBA')
 assert im.size==(w,h)
 if m:
  indices=np.unpackbits(np.frombuffer(raw,np.uint8,m,16+l),bitorder='little')[:w*h].astype(bool)
  pixels=np.array(im)
  pixels.reshape(-1,4)[indices,:3]=np.frombuffer(raw,np.uint8,b,16+l+m).reshape(-1,3)[:,::-1]
  im=Image.fromarray(pixels)
 assert zlib.crc32(im.getchannel('A').tobytes())==ac
 return im
def encode(im):
 a=np.asarray(im).astype(np.uint16)
 h,w=a.shape[:2]
 rgb=((a[:,:,0]>>3)<<11)|((a[:,:,1]>>2)<<5)|(a[:,:,2]>>3)
 alpha=a[:,:,3]
 if alpha.min()>=253:
  t=np.empty((h,w+2),'<u2');t[:,0]=0;t[:,1]=w;t[:,2:]=rgb
  return (np.arange(h+1,dtype='<u4')*(2*w+4)+4*(h+1)).tobytes()+t.tobytes()
 # Split solid spans from translucent edges. Keep the device's fast copy path.
 kinds=((alpha>=4).astype(np.uint8)+(alpha>=252)).tobytes()
 pairs=np.stack([rgb,alpha],axis=-1).tobytes()
 colors=rgb.tobytes()
 buf=bytearray(4*(h+1))
 for y in range(h):
  struct.pack_into('<I',buf,4*y,len(buf))
  for match in re.finditer(b'\1+|\2+',kinds[y*w:(y+1)*w]):
   i,j=match.span();p=y*w+i;q=y*w+j
   if kinds[p]==2:buf.extend(struct.pack('<HH',i,j-i)+colors[2*p:2*q])
   else:buf.extend(struct.pack('<HH',i,32768+j-i)+pairs[4*p:4*q])
 struct.pack_into('<I',buf,4*h,len(buf))
 return buf
def convert(item):
 i,w,h,n,sw,sh=item
 path=OUT/str(i)
 if path.exists():return
 a=z.read(f'data/textures/{i:05d}.h1tx')
 _,_,cw,ch,tw,th,nx,ny=decode(a,0)
 assert (cw,ch,nx*w,ny*h)==(w,h,sw,sh),(i,cw,ch,nx,ny,w,h,sw,sh)
 with path.with_suffix('.tmp').open('wb') as f:
  for j in range(n):
   im=decode(a,j+1).resize(((w*5+2)//3,(h*453+271)//272),Image.Resampling.LANCZOS)
   data=encode(im)
   f.write(struct.pack('<I',len(data)));f.write(data)
 path.with_suffix('.tmp').replace(path)
def readbase():
 b=Path('inputs/MISSION.PAK').read_bytes()
 _,length,base,size,*_=struct.unpack_from('<8s6I',b)
 assert length==len(b)==151229829
 return b,bytearray(b[32:32+15001*12]),bytearray(b[base:base+size])
def jobs(d,m):
 for i in range(15001):
  _,k,o,_=struct.unpack_from('<HHII',d,12*i)
  if k==1 and i!=17:yield (i,*struct.unpack_from('<HHxxHHH',m,o))
if __name__=='__main__':
 OUT.mkdir(exist_ok=True,parents=True)
 _,d,m=readbase()
 items=sorted(jobs(d,m),key=lambda r:-r[3]*r[1]*r[2])
 with ProcessPoolExecutor(6,initializer=init,initargs=(sys.argv[1],)) as pool:
  for i,v in enumerate(pool.map(convert,items)):
   if i%100==0:print(i,flush=True)
 print('Done',len(items))
