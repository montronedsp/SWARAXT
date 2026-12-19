# SPDX-License-Identifier: GPL-3.0-or-later
import base64,ctypes as ct,sys
from pathlib import Path
from PIL import Image
import numpy as np
out=Path(sys.argv[1])
s=ct.CDLL(str(out/'panel.so'))
s.render.restype=ct.POINTER(ct.c_uint16)
def grab():
    a=[]
    for y in range(0,240,16):
        a.append(np.ctypeslib.as_array(s.render(y),shape=(16,240)).copy())
        assert not s.overflows(),(style,name)
    v=np.concatenate(a).astype('uint32')
    return Image.fromarray(np.stack([(v>>11)*255//31,((v>>5)&63)*255//63,(v&31)*255//31],axis=-1).astype('uint8'))
s.reset(0)
(out/'native.rgb565').write_bytes(b''.join(ct.string_at(s.render(y),7680) for y in range(0,240,16)))
for style in range(2):
    folder=out/('Amber' if style else 'Mint')
    folder.mkdir(exist_ok=True)
    sheet=Image.new("RGB",(4*248+8,3*248+8),"#343638")
    for i,(name,buttons) in enumerate(dict(Home=[],Osc1=[1],Filter=[1,1,1,1],Env=[2],Lfo=[3],Matrix=[1]*6,Steps=[5,7,12],Browser=[-1],Save=[9],Midi=[6],Clock=[5,5],Edit=[-2]).items()):
        s.reset(style)
        for b in buttons:
            if b<0:s.wheel(1 if b==-1 else 3,1)
            else:s.button(b)
        if name=='Steps':
            for j in range(6):s.advance()
            s.wheel(0,9)
        if name=='Home':s.key(7,1)
        if name=='Midi':s.wheel(4,1);s.tick(800)
        im=grab()
        im.save(folder/(name+'.png'))
        sheet.paste(im,(8+i%4*248,8+i//4*248))
    sheet.save(out/(folder.name+'.png'))
if Path('ui/panel.html').exists():
    (out/'SWARA-FM1.html').write_text(Path('ui/panel.html').read_text().replace('FONT_LICENSE',__import__('html').escape(Path('/usr/share/licenses/ttf-dejavu/LICENSE').read_text())).replace('WASM_BYTES',base64.b64encode((out/'panel.wasm').read_bytes()).decode()))
print("24 native 240 x 240 RGB565 snapshots")
