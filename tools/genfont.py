#!/usr/bin/env python3
# Bitmap yazi tipi uretici: JetBrains Mono (OFL) -> 1-bit, sabit hucre 9x18
from PIL import Image, ImageDraw, ImageFont
import sys
FONT = sys.argv[1] if len(sys.argv) > 1 else 'JetBrainsMono-Regular.ttf'
SIZE=16; CW=9; CH=18; BASE=14   # hucre genisligi/yuksekligi, taban cizgisi
TR="ÇĞİÖŞÜçğıöşüÂâÎîÛû"
chars=[chr(c) for c in range(32,127)]+list(TR)
font=ImageFont.truetype(FONT,SIZE)
glyphs=[]
for ch in chars:
    im=Image.new('1',(CW,CH),0)
    d=ImageDraw.Draw(im); d.fontmode='1'
    d.text((0,BASE),ch,font=font,fill=1,anchor='ls')
    glyphs.append(im)
out=['/* otomatik uretildi: JetBrains Mono (SIL OFL 1.1) -> 9x18 bitmap */',
     '#include <stdint.h>',
     '#define FONT_W 9','#define FONT_H 18',
     '#define FONT_NGLYPH %d'%len(chars),
     'static const uint16_t font_cp[FONT_NGLYPH]={']
out.append(','.join(str(ord(c)) for c in chars)+'};')
out.append('static const uint16_t font_bits[FONT_NGLYPH][FONT_H]={')
for im in glyphs:
    rows=[]
    for y in range(CH):
        v=0
        for x in range(CW):
            if im.getpixel((x,y)): v|=1<<x
        rows.append('0x%03x'%v)
    out.append('{'+','.join(rows)+'},')
out.append('};')
open(sys.argv[1],'w').write('\n'.join(out)+'\n')
# onizleme
pv=Image.new('L',(CW*40,CH*4),0)
for i,im in enumerate(glyphs):
    pv.paste(im.point(lambda p:255*p),((i%40)*CW,(i//40)*CH))
pv.resize((pv.width*3,pv.height*3),Image.NEAREST).save('/tmp/fontprev.png')
print(len(chars),'glyph')
