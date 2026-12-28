"""Fetch only the publicly licensed inputs listed in inputs.json, never run downloaded code."""
from hashlib import sha256
import json
from pathlib import Path
from urllib.request import urlopen
from urllib.parse import quote


def verify(base, download=False, sources_only=False):
    paths=json.loads(Path(__file__).with_name("inputs.json").read_text(encoding="utf-8"))
    for key, repo, rev, size, digest in paths:
        p=base/key
        if rev=='generated' and sources_only:
            continue
        if p.is_file():
            if sha256(p.read_bytes()).hexdigest()!=digest:
                if rev=='generated':
                    # Blender and GLB extension metadata vary by export environment.
                    print(f"Local Blender output differs from reference: {p}")
                    continue
                raise ValueError(f"Input changed: {p}")
        elif rev=='generated':
            raise FileNotFoundError(f"{p}: export the CC0 models first (see README.md)")
        elif download:
            path=quote(key.split('/',1)[1])
            url=(f"https://tevy.dev/models/{path}" if repo=='tevy.dev'
                 else f"https://raw.githubusercontent.com/{repo}/{rev}/"+path)
            with urlopen(url, timeout=120) as response:
                data=response.read(size+1)
            if len(data)!=size or sha256(data).hexdigest()!=digest:
                raise ValueError(f"Mismatch downloading {url}")
            p.parent.mkdir(parents=True,exist_ok=True)
            p.write_bytes(data)
        else:
            raise FileNotFoundError(p)
    print("Vehicle sources checked")


if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets",type=Path)
    parser.add_argument("--check",action="store_true",help="offline including generated models")
    options=parser.parse_args()
    verify(options.assets,not options.check,not options.check)
