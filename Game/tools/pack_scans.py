"""Embed selected universe captures in an offline, portable copy of scan.html.

    python pack_scans.py survey.html "Drive=captures/scan-123" captures/scan-124

The raw files are stored losslessly. No build step is needed to open scan.html
and inspect captures dropped into the viewer.
"""
import argparse
import base64
import gzip
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent



def collect(arg):
    label, sep, path = arg.partition("=")
    folder = Path(path if sep else label)
    record = {"name": label if sep else folder.name}
    for key, filename, limit in (("xyz", "cloud.ply", 16 << 20),
                                 ("params", "calibration.txt", 65536),
                                 ("photo", "camera.bmp", 64 << 20)):
        file = folder / filename
        if key == "photo" and not file.is_file():
            continue
        if file.stat().st_size > limit:
            raise ValueError(f"{file} exceeds viewer limits")
        raw = file.read_bytes()
        if key == "params":
            record[key] = raw.decode("utf-8")
        else:
            packed = gzip.compress(raw, compresslevel=5, mtime=0)
            record[key] = base64.b64encode(packed).decode("ascii")
    return record


def safe_json(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")


def embed(html, key, value):
    mark = f'<script id="{key}" type="application/json">'
    before, start, tail = html.partition(mark)
    body, end, after = tail.partition("</script>")
    if not start or not end or mark in after or body.strip() not in ("[]", '""'):
        raise ValueError(f"Invalid {key} placeholder in scan.html")
    return before + start + safe_json(value) + end + after


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("folder", nargs="+", help="capture path or label=path")
    args = parser.parse_args()
    template = HERE.joinpath("scan.html").read_text(encoding="utf-8")
    data = [collect(item) for item in args.folder]
    notice = HERE.parent.joinpath("data", "NOTICE.md").read_text(encoding="utf-8")
    page = embed(embed(template, "sources", notice), "examples", data)
    with args.output.open("x", encoding="utf-8", newline="\n") as file:
        file.write(page)


if __name__ == "__main__":
    main()
