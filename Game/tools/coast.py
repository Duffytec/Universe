"""Convert Natural Earth 1:110M polygons to horizontal land spans, in lon/lat."""
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

raw = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(raw).hexdigest() != "9e0729ee253ca7d7a5c4ae9395fb1902264c5377c52e224d13dd85010e2835d9":
    sys.exit("Wrong ne_110m_land.geojson revision")
out = bytearray()
w, h = 2048, 1024
for feature in json.loads(raw)["features"]:
    crossings = [[] for _ in range(h)]
    for ring in feature["geometry"]["coordinates"]:
        pts = [((lon+180)*w/360-.5,(lat+90)*h/180-.5) for lon,lat in ring]
        for (x,y),(a,b) in zip(pts,pts[1:]):
            for row in range(math.ceil(min(y,b)),math.ceil(max(y,b))):
                crossings[row].append(math.ceil(x+(row-y)*(a-x)/(b-y)))
    for row, spans in enumerate(crossings):
        spans.sort()
        assert len(spans)%2 == 0
        for left, right in zip(spans[::2],spans[1::2]):
            if right>left:
                out += struct.pack("<HHH",row,left,right)
target = Path(__file__).resolve().parents[1]/"data"/"earth.spans"
target.write_bytes(out)
print(len(out)//6, "land spans")
