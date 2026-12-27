"""Pack the 2016 3 km grayscale NASA Black Marble into an RGTC1 mip chain."""
from pathlib import Path
import hashlib
import sys
from PIL import Image
from planets import chain


def main():
    file=Path(sys.argv[1])
    if hashlib.sha256(file.read_bytes()).hexdigest()!="3fbc8aae3529dc1ebfcf3aa9361bd3dfc11d19950a6af6d8ed2df61bd8b0134d":
        raise ValueError("Expected NASA BlackMarble_2016_3km_gray.jpg")
    Image.MAX_IMAGE_PIXELS=13500*6750
    with Image.open(file) as image:
        assert image.size==(13500,6750) and image.mode=="L"
        with (Path(__file__).resolve().parents[1]/"data"/"night.bin").open("wb") as f:
            chain(f, [image.resize((4096,2048),Image.Resampling.LANCZOS)],4096,2048,True)
            print(f.tell(), "bytes")

if __name__=="__main__":
    main()
