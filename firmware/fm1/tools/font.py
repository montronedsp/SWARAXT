# SPDX-License-Identifier: GPL-3.0-or-later
# Build-only bitmaps from the distribution's DejaVu Sans Condensed Bold.
from PIL import Image,ImageDraw,ImageFont
print("static const unsigned char glyph_width[4][95]={")
rows=[]
for size in [13,15,19,26]:
    font=ImageFont.truetype('/usr/share/fonts/TTF/DejaVuSansCondensed-Bold.ttf',size)
    widths=[]
    for c in map(chr,range(32,127)):
        w=round(font.getlength(c))
        widths.append(w)
        im=Image.new("L",(32,30))
        ImageDraw.Draw(im).text((0,round(size*.82)),c,255,font=font,anchor='ls')
        rows.extend(sum((im.getpixel((x,y))>=100)<<x for x in range(w)) for y in range(30))
    print('{'+','.join(map(str,widths))+'},')
print("};\nstatic const unsigned glyph_row[]={"+','.join(map(str,rows))+"};")
