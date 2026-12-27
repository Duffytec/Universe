"""Build a tiny monochrome glyph atlas using a local Noto Sans SC variable font."""
from pathlib import Path
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parents[1]
file = Path(sys.argv[1])
font = ImageFont.truetype(str(file), 32)
font.set_variation_by_axes([520])
text = "".join(chr(n) for n in range(32,127))
for path in [*root.glob("*.cpp"),*root.glob("*.h"),root/"data/hyg41.txt"]:
    text += path.read_text(encoding="utf8")
chars = sorted(set(c for c in text if ord(c)>=32 and c.isprintable()))
size = 40
cols = 25
atlas = Image.new("L",(size*cols,size*((len(chars)+cols-1)//cols)))
pen = ImageDraw.Draw(atlas)
data = bytearray(struct.pack("<3I",*atlas.size,len(chars)))
for i,c in enumerate(chars):
    x, y = (i%cols)*size, (i//cols)*size
    pen.text((x+3,y+30),c,font=font,fill=255,anchor="ls")
    data += struct.pack("<If",ord(c),font.getlength(c))
data += atlas.tobytes()
(root/"data/glyphs.bin").write_bytes(data)
print(len(chars), "glyphs", atlas.size)
