from test_mission import *
from mxu_row import row_code,simulate,rgb
_,code=row_code(payload(next(Path('dist').glob('*.bua'))))
for k in range(0,65536,800):
 p=[(i*40503)&65535 for i in range(k,k+800)]
 assert simulate(code,struct.pack('<800H',*p),1)==struct.pack('<800I',*map(rgb,p))
print('PASS MXU 65536 colors, 800-pixel rows')
