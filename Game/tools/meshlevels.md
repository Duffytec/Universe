# Vehicle mesh pipeline

The checked-in `Game/data/fleet.bin` is ready for the game. The offline tools below rebuild it from source. No modelling application, network service or build tool runs during normal gameplay. Only explicit import of a STEP or BLEND file uses the local converter.

The source archives listed in [NOTICE.md](../data/NOTICE.md) are checked against SHA-256 and a CC0 notice in each ZIP. Keep the original filenames specified in `fleet.py` under a directory called `refs`. Blender 4.5 LTS can regenerate the editable project on Windows or Linux. The packer requires Python 3, NumPy and Pillow.

Run from the repository root, using an empty working directory for the generated project.

```sh
blender -b --factory-startup -Y -t 3 --python-exit-code 1 --python Game/tools/build_models.py -- studio
```

For the optimised build, compile the offline tool against [meshoptimizer v1.3](https://github.com/zeux/meshoptimizer/releases/tag/v1.3), commit `9e1f07b159d3cb777f1c67ed31fc11fd117986f4`. The vehicle LOD generator runs only at build time. For player designs the game also includes the MIT-licensed simplifier and mesh codecs from that release (see `Game/vendor/meshoptimizer`). Import workers keep volume and dimensions separate from the display mesh. Repeated components are verified against a prototype before sharing a vertex buffer. Three index lists share its vertex data, and mirrored copies use a sign mask and a small translation record. This path is local, cancellable and independent of the built-in vehicle pack.

```sh
git clone -b v1.3 --depth 1 https://github.com/zeux/meshoptimizer.git
src=meshoptimizer/src
c++ -std=c++17 -O3 -DNDEBUG -ffp-contract=off -I "$src" Game/tools/meshlevels.cpp \
    "$src/allocator.cpp" "$src/simplifier.cpp" "$src/vfetchoptimizer.cpp" \
    "$src/vcacheoptimizer.cpp" "$src/indexanalyzer.cpp" -o meshlevels
python Game/tools/fleet.py refs studio ./meshlevels
python Game/tools/check_levels.py studio/fleet.raw Game/data/fleet.bin
```

Use the equivalent compiler paths and an `.exe` suffix on Windows. Omitting the last argument to `fleet.py` produces a full-detail FTM1 file and overwrites the working copy of `fleet.bin`. Keep the FTM2 file for shipping.

## File layout

A little-endian magic and 32-bit shape count precede the meshes in the order used by `Scene.h`. Each FTM2 record stores four unsigned 32-bit counts for the vertex buffer and the three index lists. A zero count means that the next finer level is used. Each vertex stores three signed 16-bit normalized positions, three signed 8-bit normal components and three 8-bit colour components. Triangles contain three 16-bit indices.

The packer bakes hard edges, vertex colours and ambient occlusion. [Attribute-aware simplification](https://meshoptimizer.org/#simplification) keeps the existing vertex positions and favours normal and colour continuity. Error limits apply in normalized object space. Vertex fetch order favours the coarsest visible detail. The loader validates all three index ranges and uploads one vertex and one index buffer per mesh. The geometry pass chooses a range per instance from the projected bounding diameter and each pass's own resolution. First-person instruments and the interactive workbench always use the full index list.

To compare the same scene, run the following sequence in a separate output directory. Add `--full-mesh` to the second command. The two triangle columns on each scene row are for the final measured frame, counting indexed model instances over the geometry passes. They exclude height fields, vegetation, post-processing and UI. The wall and GPU quantiles come from the complete measured interval.

```sh
./universe --benchmark --timings --offscreen --width 1920 --height 1080 --quality 2 --frames 480 --bench-scene 497
```

Add `--passes` to this command to save `gpu_passes.csv`. Each row gives the measured GPU time of successive rendering stages in milliseconds. The program uses [OpenGL timestamp queries](https://wikis.khronos.org/opengl/Query_Object) in a ring. A skipped stage has zero cost. A value for a stage includes any setup since the previous marker. This optional diagnostic can affect timings. Use a separate run without it to compare overall frame times.

Use `--full-mirrors` to compare the same harbour camera without the opaque-depth visibility query. A triangle above the highest possible Earth wave tests if any sample could see water. A discarded, stale or unfinished result defaults to refreshing the reflection. If the projection changes or the view moves beyond tolerance, the regular pass runs immediately. The local wave surface remains active even if the reflection pass was culled.
