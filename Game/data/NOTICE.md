## Star catalogue

hyg41.bin and hyg41.txt are a filtered and repacked version of the [HYG Database v4.1 by David Nash / Astronomy Nexus](https://github.com/astronexus/HYG-Database/tree/c7f7f883fe678cc7680169a50ccd7dcc49b060ce/hyg/CURRENT).
The original catalogue and these two data files are licensed separately under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
Includes the Hipparcos, Yale Bright Star and Gliese / Jahreiss data compiled by HYG. No endorsement implied.

Rebuild offline with `python Game/tools/catalog.py path/to/hygdata_v41.csv` using the original bytes from the linked revision.
Each 24-byte little-endian row holds heliocentric X,Y,Z in pc, absolute magnitude and B−V as 32-bit floats, then HYG ID as uint32. Name index starts at zero.
Omit placeholder distances. Include measured distances with apparent magnitude ≤ 8, or distance ≤ 40 pc, or a proper name. Default missing B−V to 0.65. Sol is recentered at the origin.
The Echo system, its planet, the wormhole, nebulae and rendering choices are fictional.

## Interface type

The interface bitmap atlas is rasterized from [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc) (Google Fonts blob fb0637bafbcd804fe32152370a1225990745b4bc). Copyright 2014–2021 Adobe. See OFL.txt. Use Pillow and Game/tools/font.py to rebuild it.

## Earth and planetary references

earth.spans is derived from [Natural Earth 1:110m land](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/), [public domain](https://www.naturalearthdata.com/about/terms-of-use/). Source GeoJSON blob [04811d72](https://api.github.com/repos/nvkelso/natural-earth-vector/git/blobs/04811d72fff2701ec67587e30ad8942675b511e3). Rebuild with `python Game/tools/coast.py ne_110m_land.geojson`. Each little-endian record has three uint16 values (latitude row, inclusive start, exclusive end), raster dimensions 2048 × 1024, south first. Colours, cloud patterns and the local terrain are procedural.

Proxima Centauri uses HYG ID 70666. [NASA's Proxima Centauri b overview](https://science.nasa.gov/exoplanet-catalog/proxima-centauri-b/) gives an orbital period of about 11.2 Earth days. The local terrain, apparent sky, surface probes, landing and wormhole connections are fictional. No NASA imagery is bundled.

## Build inputs

Original repository graphics modules © Christian Alfons and contributors. The new game uses the repository’s vector math and vendored GLFW and GLEW. The generated GLEW files missing from the checkout came from the official [GLEW 2.3.1 release](https://github.com/nigels-com/glew/releases/tag/glew-2.3.1), archive `glew-2.3.1.tgz` with SHA-256 `b64790f94b926acd7e8f84c5d6000a86cb43967bd1e688b03089079799c9e889`.
