from pack_hd import *
def frame17(b,m,o):
 # This narrow UI strip has no PC override.
 off,end=struct.unpack_from('<II',m,o+12)
 f=b[off:end];rows=struct.unpack_from('<241I',f)
 im=Image.new('RGBA',(8,240))
 for y,(p,stop) in enumerate(zip(rows,rows[1:])):
  while p<stop:
   x,tag=struct.unpack_from('<HH',f,p);p+=4
   for j in range(tag&32767):
    v=struct.unpack_from('<H',f,p)[0];p+=2
    a=255
    if tag>32767:a=f[p];p+=2
    im.putpixel((x+j,y),((v>>11)*255//31,((v>>5)&63)*255//63,(v&31)*255//31,a))
 return encode(im.resize((14,400),Image.Resampling.LANCZOS))
b,d,m=readbase()
largest=(0,0);frames=0
with open('dist/Mission/MISSION.HD','wb') as out:
 out.seek(32+len(d))
 for i in range(15001):
  _,k,o,n=struct.unpack_from('<HHII',d,12*i)
  if not n:continue
  if k!=1:
   struct.pack_into('<I',d,12*i+4,out.tell())
   out.write(b[o:o+n]);continue
  w,h,_,_,count,sw,sh=struct.unpack_from('<HHBBHHH',m,o)
  if i!=17:src=io.BytesIO((OUT/str(i)).read_bytes())
  if out.tell()%2:out.write(b'\0')
  for j in range(count):
   if i==17:data=frame17(b,m,o)
   else:
    length,=struct.unpack('<I',src.read(4));data=src.read(length)
    assert len(data)==length
   struct.pack_into('<I',m,o+12+j*4,out.tell())
   rows=(h*453+271)//272
   assert struct.unpack_from('<I',data,4*rows)[0]==len(data)
   largest=max(largest,(len(data),i));frames+=1
   out.write(data)
  struct.pack_into('<I',m,o+12+count*4,out.tell())
  if i!=17:assert not src.read()
 fonts=[]
 for h in (20,27,40):
  fonts.append(out.tell());out.write(Path(f'build/font{h}').read_bytes())
 base=out.tell();out.write(m);size=out.tell()
 out.seek(0);out.write(struct.pack('<8s6I',b'SMH3HD02',size,base,len(m),*fonts));out.write(d)
print(size,frames,largest)
