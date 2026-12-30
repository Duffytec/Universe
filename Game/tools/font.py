"""Build a tiny monochrome glyph atlas using a local Noto Sans SC variable font."""
from pathlib import Path
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parents[1]
file = Path(sys.argv[1])
font = ImageFont.truetype(str(file), 32)
font.set_variation_by_axes([506])
text = "".join(chr(n) for n in range(32,127))
for path in [*root.glob("*.cpp"),*root.glob("*.h"),root/"data/hyg41.txt"]:
    text += path.read_text(encoding="utf8")
chars = sorted(set(c for c in text if ord(c)>=32 and c.isprintable()))
size = 40
cols = 25
# Reserve one strip for the title, rendered once at native high-DPI size.
atlas = Image.new("L",(size*cols,size*((len(chars)+cols-1)//cols)+144))
pen = ImageDraw.Draw(atlas)
data = bytearray(struct.pack("<3I",*atlas.size,len(chars)))
for i,c in enumerate(chars):
    x, y = (i%cols)*size, (i//cols)*size
    pen.text((x+3,y+30),c,font=font,fill=255,anchor="ls")
    data += struct.pack("<If",ord(c),font.getlength(c))
# Wordmark at the foot of the atlas. The dot of the i is live HUD geometry.
title = ImageFont.truetype(str(file), 72)
title.set_variation_by_axes([610])
pen.text((3,atlas.height-43),"universe",font=title,fill=255,anchor="ls")
pen.rectangle((93,atlas.height-107,114,atlas.height-88),fill=0)
# Instrument figures occupy unused texels beside the wordmark. Their
# 64 x 96 cells and common baseline are shared by every digital dial.
figures = ImageFont.truetype(str(file), 96)
figures.set_variation_by_axes([732])
for i in range(10):
    x = 320 + i * 64
    y = atlas.height - 120
    digit = str(i)
    l,t,r,b = figures.getbbox(digit,anchor="ms")
    assert l >= -31 and r <= 31 and t >= -81 and b < 12
    pen.text((x + 32, y + 83),digit,font=figures,fill=255,anchor="ms")
data += atlas.tobytes()
(root/"data/glyphs.bin").write_bytes(data)
print(len(chars), "glyphs", atlas.size)
