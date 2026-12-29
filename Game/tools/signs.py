"""Bake local shop lettering into spare slices of the BC4 window mask array.

Run with Linux Pillow (libraqm for connected Arabic, Devanagari and Thai)
and NumPy. The game never loads a font or requests an address database.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import urllib.request
import zipfile

import numpy as np
from PIL import Image, ImageDraw, ImageFont, features

import places

ROOT = Path(__file__).resolve().parents[1] / "data"
FONTS = {
    "sc": ("SC[wght]", "a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da"),
    "kr": ("KR[wght]", "194018e6b2b293a7964f037b25c0249ce1418bc9ab3c971060a03aa57861e252"),
    "jp": ("JP[wght]", "c2f3b4d463500a2ddcd3849cded1fceeb9fd6d1c32e6cbecd568453ba50fc68f"),
    "arabic": ("Arabic[wdth,wght]", "63111b5b2e074dd48cc67692e0a2726d86ee94c1c37fe8598257b7b4e87e869e"),
    "devanagari": ("Devanagari[wdth,wght]", "14ec4af41f27482216d1c2229f417ff9b1425e1babb014e57d1d40d03229853e"),
    "thai": ("Thai[wdth,wght]", "5a1c559bb539583c8a1fd99d1c5b9491e5e14478c9cd2bd0970d5c3096cc9ef8"),
}
# These describe ordinary businesses in our fictional city. The nearest
# population centre chooses a visual preset only, not a language boundary.
STOCK = [
    ("sc", "", "BAKERY|COFFEE|Market|LAUNDRY|Bike Works|BOOKS|Hardware|Flowers"),
    ("sc", "CHN", "面包房|咖啡馆|生鲜超市|洗衣店|单车行|书店|五金建材|花坊"),
    ("jp", "JPN", "パン屋|喫茶店|青果店|クリーニング|自転車店|書店|金物店|生花店"),
    ("kr", "KOR", "제과점|커피|식품점|세탁소|자전거|서점|철물점|꽃집"),
    ("devanagari", "IND", "बेकरी|चाय घर|किराना|धुलाई|साइकिल|किताबें|हार्डवेयर|फूल घर"),
    ("thai", "THA", "ขนมปัง|กาแฟ|ร้านค้า|ซักรีด|จักรยาน|หนังสือ|เครื่องมือ|ร้านดอกไม้"),
    ("sc", "VNM", "BÁNH MÌ|CÀ PHÊ|TẠP HÓA|GIẶT ỦI|XE ĐẠP|NHÀ SÁCH|DỤNG CỤ|HOA TƯƠI"),
    ("sc", "IDN MYS BRN", "ROTI|KOPI|MARKET|LAUNDRY|BIKE SHOP|BUKU|PERKAKAS|BUNGA"),
    ("arabic", "EGY SAU KWT ARE LBN SYR IRQ JOR OMN YEM LBY DZA MAR TUN QAT SDN BHR",
     "مخبز|مقهى|بقالة|مغسلة|دراجات|مكتبة|أدوات|زهور"),
    ("sc", "DEU AUT", "Bäckerei|Kaffee|MARKT|Reinigung|Fahrräder|Bücher|Werkzeug|Blumen"),
    ("sc", "FRA MCO", "PAIN|CAFÉ|Marché|Laverie|Vélos|Librairie|Outils|Fleurs"),
    ("sc", "ESP MEX VEN PER PRY ARG GTM COL URY ECU SLV DOM HND BOL CHL CUB PAN CRI NIC",
     "Panadería|CAFÉ|MERCADO|Lavandería|Bicicletas|Libros|Ferretería|Flores"),
    ("sc", "PRT BRA AGO MOZ", "PADARIA|CAFÉ|MERCADO|Lavandaria|Bicicletas|Livraria|Ferragens|Flores"),
    ("sc", "ITA SMR", "PANE|CAFFÈ|Alimentari|Lavanderia|Bici|Libreria|Ferramenta|Fiori"),
    ("sc", "RUS", "ХЛЕБ|КОФЕ|Продукты|Прачечная|Велосервис|КНИГИ|Мастерская|ЦВЕТЫ"),
    ("sc", "NLD", "Bakkerij|Koffie|MARKT|Wasserij|Fietsen|Boeken|IJzerwaren|Bloemen"),
]

# Short, fictional names form a second mask shared by all eight businesses.
# Two Han characters fit the same cell as a connected Arabic word. Never
# mirror a shaped glyph run. The shader swaps whole runs for Arabic signs.
NAMES = [
    "Ash|Cove|Moss|Vale|Pine|Loft|Fern|Orla",
    "青禾|云栖|永安|东门|春和|山海|松鹤|锦里",
    "青空|みや|桜木|山川|月見|花野|みどり|港町",
    "별빛|봄날|푸른|미소|하늘|소담|나무|다온",
    "तारा|दीप|नील|चाँद|नदी|किरण|सुबह|कमल",
    "พิม|ดาว|จันทร์|บ้าน|สุข|เมฆ|ฟ้า|ขวัญ",
    "Sen|Mai|An|Sơn|Mây|Hạ|Nắng|Bến",
    "Pagi|Raya|Awan|Biru|Sari|Ayu|Jati|Nusa",
    "نور|دار|ندى|ورد|موج|صفا|بدر|نهر",
    "Eck|West|Blau|Hof|Berg|Heim|Ost|Wald",
    "Lune|Joli|Rêve|Lys|Azur|Port|Bois|Rose",
    "Sol|Cielo|Luz|Río|Oro|Nube|Mar|Flor",
    "Lua|Flor|Sul|Sol|Azul|Boa|Mar|Serra",
    "Luna|Faro|Alba|Oro|Mare|Sole|Riva|Vela",
    "Мир|Юг|Лес|Сад|Дом|Маяк|Снег|Луч",
    "Eik|Zon|Plein|Dijk|Ster|Linde|West|Duin",
]


def tables(source):
    raw = source.read_bytes()
    if b"".join(places.records(raw)) != (ROOT / "places.bin").read_bytes()[12:]:
        raise ValueError("Earth town order mismatch")
    with zipfile.ZipFile(source) as archive:
        db = archive.read("ne_10m_populated_places_simple.dbf")
    count, start, stride = struct.unpack_from("<IHH", db, 4)
    offset = 1
    for i in range(32, start - 1, 32):
        if db[i:i+11].strip(b"\0") == b"adm0_a3":
            break
        offset += db[i+16]
    else:
        raise ValueError("No three-letter place field")
    regions = {name: i for i, (_, tags, _) in enumerate(STOCK) for name in tags.split()}
    return bytes(regions.get(db[i+offset:i+offset+3].decode(), 0)
                 for i in range(start, start + count * stride, stride) if db[i] == 32)


def lettering(cache):
    fonts = {}
    for style, (suffix, digest) in FONTS.items():
        path = cache / ("notosans" + style + ".ttf")
        if not path.is_file():
            url = ("https://raw.githubusercontent.com/google/fonts/main/ofl/notosans"
                   + style + "/NotoSans" + suffix.replace("[", "%5B").replace("]", "%5D") + ".ttf")
            path.write_bytes(urllib.request.urlopen(url, timeout=60).read())
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError("Unexpected font version " + path.name)
        # Rasterise glyphs large, without stretching stems to fill a panel.
        face = ImageFont.truetype(str(path), 96)
        face.set_variation_by_axes([685 if axis["name"] == b"Weight" else axis["default"]
                                    for axis in face.get_variation_axes()])
        fonts[style] = face
    assert len(NAMES) == len(STOCK) == 16
    for layer in range(12):
        page = Image.new("L", (256, 256))
        mark = layer >= 8
        width = 64 if mark else 128
        for col in range(256 // width):
            index = (layer - 8) * 4 + col if mark else layer * 2 + col
            face, _, titles = STOCK[index]
            if mark:
                titles = NAMES[index]
            font = fonts[face]
            assert len(titles.split("|")) == 8
            for i, title in enumerate(titles.split("|")):
                x, y, r, b = font.getbbox(title)
                label = Image.new("L", (r - x + 4, b - y + 4))
                ImageDraw.Draw(label).text((2 - x, 2 - y), title, font=font, fill=255)
                label = label.crop(label.getbbox())
                label.thumbnail((width - 10, 22), Image.Resampling.LANCZOS)
                page.paste(label, (col * width + width // 2 - label.width // 2, i * 32 + 16 - label.height // 2))
        yield page


def blocks(page):
    # BC4 with zero and seven interpolated coverage levels. Skip wholly
    # transparent tiles. Every remaining block is already in GPU order.
    side = max(4, page.width)
    t = np.zeros((side, side), dtype=np.uint64)
    t[:page.height, :page.width] = np.asarray(page)[::-1]
    samples = t.reshape(side // 4, 4, side // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    top = samples.max(axis=1)
    live = top > 0
    scale = np.maximum(top[:, None], 1)
    level = (7 * samples + scale // 2) // scale
    code = np.array([1, 7, 6, 5, 4, 3, 2, 0], dtype=np.uint64)[level]
    stream = top | (code << (16 + np.arange(16, dtype=np.uint64) * 3)).sum(axis=1)
    stream[~live] = 0
    return stream


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("places", type=Path)
    parser.add_argument("font_cache", type=Path)
    parser.add_argument("--proof", type=Path)
    args = parser.parse_args()
    if not features.check("raqm"):
        raise RuntimeError("Pillow needs libraqm")
    args.font_cache.mkdir(exist_ok=True, parents=True)
    tags = tables(args.places)
    data = bytearray(struct.pack("<8sI", b"FTSHOP02", len(tags))) + tags
    sheets = list(lettering(args.font_cache))
    if args.proof:
        sheet = Image.new("L", (1024, 768))
        for i, page in enumerate(sheets):
            sheet.paste(page, ((i % 4) * 256, (i // 4) * 256))
        sheet.save(args.proof)
    for i in range(9):
        s = np.concatenate([blocks(p) for p in sheets])
        live = s != 0
        data.extend(np.packbits(live, bitorder="little").tobytes())
        data.extend(s[live].astype("<u8").tobytes())
        if i != 8:
            side = 128 >> i
            sheets = [p.resize((side, side), Image.Resampling.BOX) for p in sheets]
    (ROOT / "shops.bin").write_bytes(data)
    print(len(tags), "places", len(set(tags)), "languages", len(data), "bytes",
          hashlib.sha256(data).hexdigest())


if __name__ == "__main__":
    main()
