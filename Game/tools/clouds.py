"""Compile NASA Blue Marble cloud coverage. See data/NOTICE.md for the input."""
import hashlib
from pathlib import Path
import sys
from PIL import Image
from planets import chain

EXPECTED = "d137775d8966ab8d443fd5126dc6e7ad72072bc1ed50555c5818d221735daf0f"


def main():
    path = Path(sys.argv[1])
    with path.open("rb") as source:
        if hashlib.file_digest(source, "sha256").hexdigest() != EXPECTED:
            raise ValueError("Expected NASA cloud_combined_8192.tif")
    with Image.open(path) as image:
        if image.size != (8192, 4096) or image.mode != "RGB":
            raise ValueError("Expected 8192 by 4096 RGB")
        field = image.convert("L").resize((4096, 2048), Image.Resampling.LANCZOS)
    target = Path(__file__).resolve().parents[1] / "data" / "clouds.bin"
    with target.open("wb") as output:
        chain(output, [field], 4096, 2048, True)
        print(target.name, output.tell(), "bytes")


if __name__ == "__main__":
    main()
