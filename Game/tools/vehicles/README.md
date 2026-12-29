# Vehicle asset build

Gameplay only reads the shipped `Game/data/vehicles.bin` and generated `Game/Vehicles.inc`, `Game/Roofs.inc`, `Game/Mooring.inc` and `Game/RobotJoints.inc`. Run these steps only to rebuild them. See [vehicle credits](../../data/NOTICE.md#imported-vehicles) and each upstream licence before redistributing anything. The raw artwork and build tools are separate from the game.

After any rebuild, [pack the regenerated intermediate artwork](../../data/NOTICE.md#streaming-artwork) for distribution. All of the tools below can be used independently.

## Rebuild

From the repository root with Python 3.12, a C++17 compiler, Blender 4.5.18 and the listed Python dependencies available, choose scratch directories for the third-party sources (`assets`) and object cache (`obj`).

1. `python -m pip install -r Game/tools/vehicles/requirements.txt`
2. `python Game/tools/vehicles/fetch.py assets` fetches the pinned raw files and verifies the SHA-256 digests. It never runs upstream code. Existing mismatched files cause an error and remain untouched.
3. Use the separate [Blender generator](https://github.com/mcfletch/blender-vehicles/tree/729850699941bc641c798d1437df8554d34609e1) at revision `729850699941bc641c798d1437df8554d34609e1` in `assets/blender-vehicles-729850699941bc641c798d1437df8554d34609e1`. With Blender 4.5, guard the assignment to `b.inputs['Thin Wall']` in `vehicles/scene.py` with `if 'Thin Wall' in b.inputs`. In that checkout run `blender -b --factory-startup -Y --python-exit-code 1 -P tools/run.py -- evsedan24 --export --blend` and repeat for `wagon79 suv90 cargovan75 fullvan75 coupe72 compact84`. Only generated CC0 models are packed. Different Blender builds can vary the GLB metadata. The converter checks the copyright declaration.
4. Install the pinned offline GLB codecs with Node 22+ and `npm ci --ignore-scripts --prefix Game/tools/vehicles`. These are used by `decode.cjs` for the meshoptimizer buffers and KTX2 base colour in the tevy assets. To use a separate tools directory, copy the two `package*.json` files there, run `npm ci --ignore-scripts` there and set `NODE_PATH` to its `node_modules`. Only the converter uses Node or Python. The game requires neither.
5. Use [meshoptimizer](https://github.com/zeux/meshoptimizer/tree/9e1f07b159d3cb777f1c67ed31fc11fd117986f4) v1.3 under `meshoptimizer/`. The reducer and the GLB importer run offline. The player uses only the vertex and index codec sources, vendored from the same revision.

```sh
m=meshoptimizer/src
c++ -std=c++17 -O3 -ffp-contract=off -DNDEBUG -I "$m" Game/tools/vehicles/reduce.cpp \
  "$m"/allocator.cpp "$m"/quantization.cpp "$m"/simplifier.cpp "$m"/vcacheoptimizer.cpp "$m"/vfetchoptimizer.cpp -o reduce
python Game/tools/vehicles/fetch.py assets --check
cmake --build build --target stock_pack
python Game/tools/vehicles/assemble.py assets obj ./reduce Game --pack build/Game/stock_pack
```

On Windows pass the full path of `reduce.exe`. Run from a trusted working directory. `readers.py` supports only the layouts in this manifest. User uploads use the game's separate printer pipeline. Cached meshes in `obj` are keyed by their source attributes, material parameters, build settings and reducer bytes. `obj/report.json` includes each resulting triangle count, local pivot, size, byte count and pack digest.

## Residential windows

After the asset fetch and codec setup, run `python Game/tools/facades.py build/wall-sources --assets assets --work obj --preview` to rebuild `Game/data/walls.bin` and inspect `build/wall-sources/wall.png`. The vehicle pack and the walls are a matched pair. Both tools use the same four six-metre modules in `fittings.py`. The colour and glass arrays are in mip-major order. Layers 8 and 9 contain the near projections without the projecting parts. Layer 12 combines the four more distant views, with hardware. The stone and timber elevations are in layers 10 and 11. Five original office and apartment elevations from `Game/tools/towers.py` fill slots 13–17. Keep this order in sync with `Game/shaders/facade.glsl` and run the stores test after repacking the arrays.

Run `python Game/tools/interiors.py assets obj` with the same codecs to build `Game/data/arcades.bin`. The script looks under `assets/tevy` and downloads only missing entries listed in `Game/tools/interiors.json`. Use `--offline` with an existing cache or `--draft` to inspect the eight uncompressed projections under `obj` without modifying the game. These are paired BC1 and BC4 surfaces in slots 18–25 of the same arrays as the wall kit. Their order matches the retail titles in `Game/tools/signs.py`. Eight single-channel trade pages and four shorter name pages follow them. `Signs.h` and `lettering.glsl` pack both halves of the sign into one instance. The two sides of a projecting board read in the same direction. The next four pages at the end of the array remain reserved for roofs.

In the stock pack effect 18 uses the existing colour bytes instead of allocating model textures. When changing source meshes, check projecting dimensions in `FittingContact.h` and run `ctest --test-dir build -R 'buffered_city|stock_geometry'`. The city test derives its contact probes from the transforms that feed the renderer.

## Town kit

`streets.py` keeps whole connected architectural parts, labels glazing before texture filtering, and replaces narrow balcony spindles with two-sided strips at their original positions. Fourteen building types share four close-view atlases. Tiling textures have independent wrapped borders. Thirteen street and roof accessories share a fifth atlas. The shelter frame and glass are separate for transparency. Each roof projection uses a 24 × 24 grid with nine downward samples per cell. `silhouette.py` samples five orthographic views of the original meshes. Two more BC1 pages hold distant walls, roofs, and a folded mask of the original window lights in their unused strip. The lower detail meshes keep closed walls even when the original walls consist of independent slats. All views use the same metre-space parcel and support grid. Regenerate `overflight.bin` with the `overflight` target and [the BC7 packer](../../data/NOTICE.md) after updating the building footprints or roof profiles.

## Working waterfront

`quay.py` shares one 1,024² BC1 layer across six CC0 models. It orients the watertight hull through welded edge adjacency while retaining the UV seams and original positions. Baked support planes from the two waterline sections let small watercraft collide with the sides and bow without a triangle query. Medium and distant stack meshes use five offline projections in the same atlas.

For port placement use the same elevation, land cover, coastal, city and terrace data as the release. Start in the repository root. Rebuild the placement file after changing any of the street or plot generators. Raw files stay in the build tree.

```sh
python Game/tools/ports.py build/ne_10m_ports.zip build/ports.tsv
cmake --build build --target lane_pack berth_pack harbour_test frontage_test
mkdir -p build/placement
cp Game/data/{relief,landcover,tidal,uplands,places,heights,built,terraces}.bin build/placement/
build/Game/lane_pack build/placement build/placement/lanes.bin
build/Game/berth_pack build/placement build/ports.tsv build/placement/ports.bin
build/Game/harbour_test build/placement --all
build/Game/frontage_test build/placement --all
```

The first pass joins isolated street components across vacant, dry sites. It reads only the terrain and initial street generator. Each page of `FTROAD01` has signed 16-bit coordinates and a 16-bit count. Each record contains a 10-bit cell index in its low bits and a four-bit street mask in its high bits. The first twelve bytes are the eight-byte magic and a little-endian unsigned page count. `--sample` limits the generator to a few cities for development.

The second pass uses the first pass output. Compare both logs and both binary tables before replacing `Game/data/lanes.bin` and `Game/data/ports.bin` together. The placement tool deliberately skips the packaged berths when it loads the world. Each 24-byte record stores two int32 ground coordinates, the angle in 1/65536 turns, port and settlement indices, a gate offset in metres, a street join in quarter metres from the quay, its elevation in centimetres and a reserved field. `FTDOCK02` and the little-endian uint32 count precede the records.

## Runtime format

The offline converter writes an intermediate FVR1 stream and compares it byte for byte with the decoded FVM2 output. Use `stock_pack --decode source destination` to inspect the raw representation. FVM2 compresses one mesh at a time. Two bits per triangle preserve its original first and last vertex after decoding, including flat material and light attributes. The texture section is unchanged. FVR1 has a 16-byte little-endian header, named meshes in enum order, and a mip-major BC1 texture array. Each vertex uses 20 bytes. Positions are signed 16-bit local coordinates in the mesh bounds. Normals use three signed bytes. Surface colour includes offline ambient occlusion. Two half-float UVs and four bytes for material layer, roughness, metalness and lighting effect complete the layout. Each mesh shares one vertex buffer across 16-bit close, medium and far index ranges. Zero counts reuse a more detailed range. Instance transforms restore metre dimensions from the generated header. The game never parses a GLB, OBJ or DAE to spawn a road user.
