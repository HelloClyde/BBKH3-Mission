import sys,zipfile,io
from pathlib import Path
from PIL import ImageFont,Image
from concurrent.futures import ProcessPoolExecutor

import numpy as np
def generate(h):
 f=ImageFont.truetype('build/cjk.otf',h-1,layout_engine=ImageFont.Layout.BASIC)
 data=np.zeros((128+126*190,h,h),np.uint8)
 for i,a in enumerate(data):
  if i<32:continue
  if i<128:ch=chr(i)
  else:
   l,r=divmod(i-128,190)
   try:ch=bytes([l+129,r+64+(r>=63)]).decode('gbk')
   except UnicodeError:continue
  mask,(x,y)=f.getmask2(ch,'L',anchor='ls')
  w,m=mask.size
  if not w or not m:continue
  im=Image.frombytes('L',(w,m),bytes(mask))
  width=h if i>=128 else h//2
  if w>width or m>h:
   w,m=min(width,w),min(h,m)
   im=im.resize((w,m),Image.Resampling.LANCZOS)
  x=min(width-w,max(0,x));y=max(0,min(h-m,y+round(.87*h)))
  a[y:y+m,x:x+w]=im
 data=(data.reshape(len(data),-1)>>6)
 data=np.pad(data,((0,0),(0,-data.shape[1]%4)))
 a=data[:,0::4]|(data[:,1::4]<<2)|(data[:,2::4]<<4)|(data[:,3::4]<<6)
 Path(f'build/font{h}').write_bytes(a.tobytes())
 print(h,a.shape)
if __name__=='__main__':
 z=zipfile.ZipFile(sys.argv[1])
 Path('build/cjk.otf').write_bytes(z.read('data/fonts/NotoSansCJKsc-Regular.otf'))
 Path('dist/OFL.txt').write_bytes(z.read('data/fonts/OFL.txt'))
 with ProcessPoolExecutor(3) as pool:list(pool.map(generate,[20,27,40]))
