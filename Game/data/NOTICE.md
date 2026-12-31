## Streaming artwork

The release stores `arcades`, `fleet`, `glyphs`, `grove`, `milky`, `night`, `planets`, `roofing`, `vehicles` and `walls` in independent lossless 64 KiB blocks. A block is empty, literal or compressed with [LZ4](https://github.com/lz4/lz4/tree/v1.10.0/lib). Original asset licences and credits below still apply. LZ4 for the player is from the upstream v1.10.0 release, distributed with [its BSD licence](https://github.com/lz4/lz4/blob/v1.10.0/lib/LICENSE) in `licenses/LZ4.txt`. The archive at `https://codeload.github.com/lz4/lz4/tar.gz/refs/tags/v1.10.0` has SHA-256 `537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b`.

The individual tools below export the original intermediate formats. Both compressed and intermediate files load in the player. To pack after regenerating the art, run `python Game/tools/compact.py` with `imagecodecs==2026.11.11`. To update just one file, e.g. after adding menu glyphs, run `python Game/tools/compact.py glyphs`. The packer compares the decoded bytes before replacing each output. Pass `--check` to inspect an existing distribution and `--compare original/data` to also compare with a directory of intermediate files. The C++ `art_test` takes the packed and optional reference directories as positional arguments. Decoding takes place at load time, before the existing mesh and GPU texture readers.

## Star catalogue

hyg41.bin and hyg41.txt are a filtered and repacked version of the [HYG Database v4.1 by David Nash / Astronomy Nexus](https://github.com/astronexus/HYG-Database/tree/c7f7f883fe678cc7680169a50ccd7dcc49b060ce/hyg/CURRENT).
The original catalogue and these two data files are licensed separately under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
Includes the Hipparcos, Yale Bright Star and Gliese / Jahreiss data compiled by HYG. No endorsement implied.

Rebuild offline with `python Game/tools/catalog.py path/to/hygdata_v41.csv` using the original bytes from the linked revision.
Each 24-byte little-endian row holds heliocentric X,Y,Z in pc, absolute magnitude and B−V as 32-bit floats, then HYG ID as uint32. Name index starts at zero.

The same HYG revision supplies the unmodified spectral class strings and B−V availability bits in `hyg41.spectra` (CC BY-SA 4.0, same attribution). This file is an 8-byte header with two little-endian uint32 counts, one uint16 per row with the high bit for missing B−V, and a dictionary of 16-byte NUL-padded ASCII strings. Missing colour indices use an illustrative neutral tint in the point renderer and no numerical temperature. The display uses the approximate colour temperature from [Ballesteros 2012, equation 14](https://arxiv.org/abs/1201.1809) only on −0.4 ≤ B−V ≤ 2.0. The stellar surface shown in the instrument is a rendering, not a photograph.
Omit placeholder distances. Include measured distances with apparent magnitude ≤ 8, or distance ≤ 40 pc, or a proper name. Default missing B−V to 0.65. Sol is recentered at the origin.
The Echo system, its planet, the wormhole, nebulae and rendering choices are fictional.

## Interface type

The interface bitmap atlas is rasterized from [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc) (Google Fonts blob fb0637bafbcd804fe32152370a1225990745b4bc). Copyright 2014–2021 Adobe. See OFL.txt. Use Pillow and Game/tools/font.py to rebuild it.

`shops.bin` contains 128 short fictional names and 128 business labels. The renderer combines them by street address and makes the projecting boards, enamel, lacquer, gold trim and colour of the neon tubes procedurally. Natural Earth populated place codes select from sixteen visual presets, with English as the fallback. The presets approximate regional lettering. They do not identify actual businesses or map language boundaries. The game distributes raster artwork. No font installation is required.

* [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc), [JP](https://github.com/google/fonts/tree/main/ofl/notosansjp) and [KR](https://github.com/google/fonts/tree/main/ofl/notosanskr) © 2014–2021 Adobe, with Reserved Font Name 'Source'.
* [Noto Sans Arabic](https://github.com/google/fonts/tree/main/ofl/notosansarabic), [Devanagari](https://github.com/google/fonts/tree/main/ofl/notosansdevanagari) and [Thai](https://github.com/google/fonts/tree/main/ofl/notosansthai) © 2022 The Noto Project Authors ([Arabic](https://github.com/notofonts/arabic), [Devanagari](https://github.com/notofonts/devanagari), [Thai](https://github.com/notofonts/thai)). The font sources use the SIL Open Font License 1.1, included in OFL.txt.

Rebuild with `python3 Game/tools/signs.py path/to/ne_10m_populated_places.zip path/to/font-cache` using NumPy and Pillow with libraqm. Use the same Natural Earth archive as `places.bin`. The tool verifies the city order and the font hashes before rasterizing. Repacking the nine mip levels keeps only occupied BC4 blocks.

## Earth and planetary references

earth.spans is derived from [Natural Earth 1:110m land](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/), [public domain](https://www.naturalearthdata.com/about/terms-of-use/). Source GeoJSON blob [04811d72](https://api.github.com/repos/nvkelso/natural-earth-vector/git/blobs/04811d72fff2701ec67587e30ad8942675b511e3). Rebuild with `python Game/tools/coast.py ne_110m_land.geojson`. Each little-endian record has three uint16 values (latitude row, inclusive start, exclusive end), raster dimensions 2048 × 1024, south first. The land mask is combined with a relief raster and procedural surface shading.

Proxima Centauri uses HYG ID 70666. [NASA's Proxima Centauri b overview](https://science.nasa.gov/exoplanet-catalog/proxima-centauri-b/) gives an orbital period of about 11.2 Earth days. The local terrain, apparent sky, landings and wormhole connections are fictional.

### Ports and shore facilities

The worldwide anchors in `ports.bin` are filtered and adapted from [Natural Earth 1:10m Ports](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/ports/) ([public domain](https://www.naturalearthdata.com/about/terms-of-use/)). The [source archive](https://naciscdn.org/naturalearth/10m/cultural/ne_10m_ports.zip) is pinned in `tools/ports.py`. Matching against the local terrain, water masks and roads moves each game berth to suitable ground. Quay orientation, access lanes, dredged depth, cargo and vessel placement are generated. The regional street links in `lanes.bin` are generated from game plots and the modified relief, built-up and coastal inputs credited in this document. They use the same source attributions. The small exception list in `bypass.bin` comes from the same game-generated streets, elevations and land cover. After generating the frontage and port data, run `courts_test Game/data --bake path/to/bypass.bin` with the same inputs. It records only candidate footpaths whose alternative route is obstructed, submerged or too steep for the game. Install the result in the data directory and run `courts_test Game/data --all` to confirm that the retained loops remain usable. The optional regional roads in `corridors.bin` use the same credited terrain, climate, water, built-up, land cover and Natural Earth data. The roads are fictional. The offline tool `corridor_pack Game/data Game/data/corridors.bin` proposes farmland junctions along passable approaches to nearby towns. Run the same command with `--prune` to remove dead branches. On that pruned dataset append `--extend` to the original command to revisit missing links and long detours, then run `--prune` again. The extension only changes the offline survey. It checks vehicle clearance at shared exits and adjusts junction orientation against the available climbing distance. Validate using `corridors_test Game/data --all`, then rebuild lanes, berths and bypasses in that order. A junction stores two signed cell positions and a four-bit approach orientation in four bytes. There is no route or building mesh in the pack. The starting harbour is fictional. Neither the positions nor the bathymetry are suitable for real navigation.

The optional `ways.bin` index uses the same inputs as `corridors.bin`. Rebuild it last using the `way_pack` target and `way_pack Game/data build/ways.bin 4`. Install the output into the data directory and check it with `wayfinding_test Game/data --all`. The index collapses unbranched runs of the generated game roads. Each small turn code identifies a neighbouring terrain cell. Weights rounded to ten metres are used to choose a corridor. The navigator fits each grade and bend again before displaying the route. Longer drives can take a detour or lack a road. The game uses the local ground projection for driving distances. Distortion grows with distance from the initial harbour. For the bidirectional search see [Goldberg and Harrelson, 2004](https://www.microsoft.com/en-us/research/wp-content/uploads/2004/07/tr-2004-24.pdf).

### Global relief

[NE1_50M_SR_W.zip](https://naturalearth.s3.amazonaws.com/50m_raster/NE1_50M_SR_W.zip) is [Natural Earth I with shaded relief and water](https://www.naturalearthdata.com/downloads/50m-raster-data/50m-natural-earth-1/), public domain. We resample the 10,800 × 5,400 TIFF to 2,048 × 1,024, reverse the rows and pack the colour mip chain into `earth.bc7`. No political boundaries are drawn. The port and the valley are imagined locations.

### Planetary maps

The textures in `planets.bin` and their use in the game and previews are adapted from [Solar System Scope, INOVE](https://www.solarsystemscope.com/textures/), available under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/). Credit Solar System Scope and indicate changes when reusing these textures. The original maps combine scientific imagery with illustration and gap filling. No endorsement is implied.

[2k_mercury.jpg](https://www.solarsystemscope.com/textures/download/2k_mercury.jpg), [2k_venus_atmosphere.jpg](https://www.solarsystemscope.com/textures/download/2k_venus_atmosphere.jpg), [2k_earth_daymap.jpg](https://www.solarsystemscope.com/textures/download/2k_earth_daymap.jpg), [2k_mars.jpg](https://www.solarsystemscope.com/textures/download/2k_mars.jpg), [2k_jupiter.jpg](https://www.solarsystemscope.com/textures/download/2k_jupiter.jpg), [2k_saturn.jpg](https://www.solarsystemscope.com/textures/download/2k_saturn.jpg), [2k_uranus.jpg](https://www.solarsystemscope.com/textures/download/2k_uranus.jpg), [2k_neptune.jpg](https://www.solarsystemscope.com/textures/download/2k_neptune.jpg), [2k_moon.jpg](https://www.solarsystemscope.com/textures/download/2k_moon.jpg), [2k_saturn_ring_alpha.png](https://www.solarsystemscope.com/textures/download/2k_saturn_ring_alpha.png).

For distribution we reverse the vertical orientation, convert to YCbCr, resample the luminance to 1,536 × 768 and the chroma to 384 × 192, compress the luminance in 4 × 4 blocks and pack the mip levels. The Saturn ring is reduced to a 2,048-texel radial colour and opacity profile. Lighting, relief, atmospheric tint, cloud motion and spectral shifts are added in the renderer. `python Game/tools/planets.py --fetch path/to/input-directory` verifies each original SHA-256 before packing.

### Lunar and planetary positions

Planetary elements follow [JPL's approximate positions, table 1](https://ssd.jpl.nasa.gov/planets/approx_pos.html). Radii and mass ratios refer to [planetary parameters](https://ssd.jpl.nasa.gov/planets/phys_par.html), [satellite parameters](https://ssd.jpl.nasa.gov/sats/phys_par/) and [astronomical constants](https://ssd.jpl.nasa.gov/astro_par.html).

The geocentric state samples in `luna.bin` are derived from the [NASA/JPL Horizons system](https://ssd.jpl.nasa.gov/horizons/), DE441. Target 301, centre 500@399, J2000 ecliptic, geometric vectors at noon TDB from 2040-01-01 to 2051-01-01, inclusive. We express velocities per day, estimate accelerations, quantize to metres and interpolate with a fifth-degree polynomial. `python Game/tools/luna.py --fetch path/to/input-directory` contains the full queries and checks the half-day positions independently. See the [Horizons API](https://ssd-api.jpl.nasa.gov/doc/horizons.html). No suggestion of review or endorsement by NASA or JPL.

### Rock and snow

[Snow010A](https://ambientcg.com/view?id=Snow010A) by ambientCG, [CC0](https://docs.ambientcg.com/license/). The [original 1K JPG package](https://ambientcg.com/get?file=Snow010A_1K-JPG.zip) is filtered to a single 1,024 × 1,024 texture `snow.bc7`. R and G store the X and Y components of the OpenGL normal, B combines brightness with ambient occlusion and A stores roughness. Use `python Game/tools/surfaces.py Snow010A_1K-JPG.zip NE1_50M_SR_W.zip` to verify and pack both inputs.

`range.bc7` is a cylindrical horizon generated by the original offline code in `Game/tools/range.cpp`. Run the compiled `range` tool with a scratch output file, then `python Game/tools/bptc.py <scratch-file>` to encode it. [Powderline's terrain notes](https://powderlinegame.com/mountain.html) and [distant mountain description](https://powderlinegame.com/blog/new-mountains.html) were used as design references. The game includes no Powderline code, meshes or screenshots.

All the above processing happens offline. The playable build does not need network access. The data retain their own licences independently of the source code.

## Build inputs

Original repository graphics modules © Christian Alfons and contributors. The new game uses the repository’s vector math and vendored GLFW and GLEW. The generated GLEW files missing from the checkout came from the official [GLEW 2.3.1 release](https://github.com/nigels-com/glew/releases/tag/glew-2.3.1), archive `glew-2.3.1.tgz` with SHA-256 `b64790f94b926acd7e8f84c5d6000a86cb43967bd1e688b03089079799c9e889`.

## Vehicles and structures

### Imported vehicles

The player includes the [meshoptimizer vertex and index codecs](https://github.com/zeux/meshoptimizer/tree/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/src) by Arseny Kapoulkine under the [MIT license](https://github.com/zeux/meshoptimizer/blob/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/LICENSE.md), included in the binary distribution as `licenses/meshoptimizer.md`. The corresponding unmodified code and license are in `Game/vendor/meshoptimizer`. The original vertex order within each triangle is restored after decoding.

The `vehicles.bin` meshes are offline conversions of the individual works below. Each work retains the indicated terms. The changes include coordinate conversion, attachment points, wheel or motor separation, material conversion, surface occlusion, mesh simplification, quantization and texture compression. Names identify reference models. The driving characteristics and dimensions in the game are adaptations. No affiliation with or endorsement by any manufacturer, agency or upstream author is implied.

- **Patrol robots**. G1 humanoid visual meshes and measured stand pivots from [Unitree via MuJoCo Menagerie](https://github.com/google-deepmind/mujoco_menagerie/tree/0b8773ab17a2472e819ac366cd9f73d4df352435/unitree_g1), [Unitree BSD license](licenses/Unitree-G1.txt). Omitted the logo. Converted and simplified limbs with game-specific walking, balance and obstacle response. No manufacturer walking controller is included.
- **Working waterfront**. [Harbour crane](https://tevy.dev/models/harbour-crane), [container ship](https://tevy.dev/models/container-ship), [tugboat](https://tevy.dev/models/tugboat), [three-high container stack](https://tevy.dev/models/container-stack-20-ft-three-high), [floodlight mast](https://tevy.dev/models/container-yard-floodlight-mast) and [low-floor city bus](https://tevy.dev/models/city-bus) by [tevy](https://github.com/iruizsalinas/tevy), [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). Shared atlas, waterline sections, hull winding repair, selected component removal, simplified distant views and adapted lighting.

- **Delivery robot**. [Stanford TidyBot base](https://github.com/google-deepmind/mujoco_menagerie/tree/0b8773ab17a2472e819ac366cd9f73d4df352435/stanford_tidybot) from the Stanford Interactive Perception and Robot Learning Lab under the [MIT license](licenses/TidyBot-base-MIT.txt). Only the five base meshes are used. The game adds a short-range sensor, drive wheels, a [tevy insulated box](https://tevy.dev/models/cooler-box) (CC0), and its own local grid policy.
- **Crazyflie 2**. © 2024 whoenig, [MIT license](licenses/Crazyflie-MIT.txt), via [MuJoCo Menagerie](https://github.com/google-deepmind/mujoco_menagerie/tree/0b8773ab17a2472e819ac366cd9f73d4df352435/bitcraze_crazyflie_2). Seven OBJ meshes adapted to a body and reusable propeller. Mass (27 g) and inertia from the MJCF, axes from the visual assembly. The motor map uses linear interpolation through [Bitcraze's static thrust data](https://www.bitcraze.io/documentation/repository/crazyflie-firmware/master/functional-areas/pwm-to-thrust/), limited to the last measurement. The field of view is a virtual camera. Response delays, aerodynamic drag, ground effect, maximum commanded velocity and battery draw are approximations.
- **Inspection quad**. Converted [tevy quad-rotor recon drone](https://tevy.dev/models/quad-rotor-recon-drone) (CC0) with separate camera and spinning blades. Dimensions measured from the source. The 4.86 kg powertrain and controller are fictional.
- **X2**. Aircraft geometry and texture provided by Skydio via [Google DeepMind MuJoCo Menagerie](https://github.com/google-deepmind/mujoco_menagerie/tree/0b8773ab17a2472e819ac366cd9f73d4df352435/skydio_x2), [Apache 2.0](licenses/X2-Apache-2.0.txt). Replaced the baked rotor discs with four independently phased, shutter-integrated rotors. The rigid body uses the model's mass breakdown and thrust limits. Dimensions and speed were compared with the [X2E product sheet](https://pages.skydio.com/rs/784-TUF-591/images/skydio-x2e-color-datasheet.pdf#page=2). Controllers, battery, inertia, propeller RPM and contact response are approximations.
- **Concept GT**. [Car Concept](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/CarConcept) © 2024 Darmstadt Graphics Group GmbH, model and textures by Eric Chadwick, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Original plate, rear logo and steering emblem omitted. Different body colour, common game chassis, new fleet plate, diffuser and LED clusters projected onto the rear bodywork offline.
- **Prius**. [Open Source Robotics Foundation car_demo, prius_description](https://github.com/osrf/car_demo/tree/38a4686dd573739dcd237187030efba3ce4913b0/prius_description), [Apache 2.0](licenses/Apache-2.0.txt) per its package.xml. Imported the body, steering wheel, wheel and three texture sheets. Replaced the window material.
- **E24, Estate 79, Scout 90, Cargo 75, Bus 75, GT 72 and City 84**. Blender exports from [mcfletch/blender-vehicles](https://github.com/mcfletch/blender-vehicles/tree/729850699941bc641c798d1437df8554d34609e1), [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) for the generated models. The upstream Blender generators are GPL-3.0-or-later and are not distributed in this game.
- **Lunar truck and printable rover**. [NASA 3D Resources](https://github.com/nasa/NASA-3D-Resources/tree/11ebb4ee043715aefbba6aeec8a61746fad67fa7), Space Exploration Vehicle and Mars 2020 Perseverance Rover, courtesy NASA, NASA/JPL-Caltech. See the [agency's usage guidelines](https://www.nasa.gov/nasa-brand-center/images-and-media/). Adapted to the game mounting space, including an unmarked survey variant at 80% scale. Six suspension trucks with paired wheels on the lunar vehicle, six single wheels on the survey vehicle.

- **Boosters, upper stages and engine bells**. NASA, [Saturn V](https://github.com/nasa/NASA-3D-Resources/tree/11ebb4ee043715aefbba6aeec8a61746fad67fa7/3D%20Models/Saturn%20V). The stages were split, resized, repainted without identification markings, paired with new couplers and fitted with separate F-1 mesh instances. The selectable clusters, propellants and thrust curves are fictional, with no claim to reproduce a Saturn V mission.

- **Winged orbiter and return capsules**. Courtesy NASA, [Space Shuttle (D), Gemini and Apollo Soyuz](https://github.com/nasa/NASA-3D-Resources/tree/11ebb4ee043715aefbba6aeec8a61746fad67fa7). Only the Apollo portion of the docking mission model is used. The orbiter is split into airframe, port and starboard doors and engines. Meshes have been simplified, resized, reoriented and retextured. Landing supports, door linkage, fittings, propulsion and performance are game adaptations. No affiliation or endorsement by NASA.

- **Photographic survey payloads**. Derived from [Mars Global Surveyor](https://science.nasa.gov/3d-resources/mars-global-surveyor/) and [Lunar Reconnaissance Orbiter (B)](https://science.nasa.gov/3d-resources/lunar-reconnaissance-orbiter-b/), NASA 3D Resources. The game versions use rescaled buses, articulated arrays and simplified material maps. Deployment hardware, flight timing and planetary assignments are fictional.
- **Ferry**. Two floats extracted from the [WAM-V base in Virtual RobotX](https://github.com/osrf/vrx/tree/41f2df50fbf75b30264eb4c7a2222d4235f6a70b/vrx_urdf/wamv_description/models/WAM-V-Base), by the VRX contributors, [Apache 2.0](licenses/Apache-2.0.txt). The floats are spaced, scaled, retextured at lower resolution and fitted to a fictional ten-metre passenger deck. Clamps, outboards and propellers are separate adaptations of the [tevy rigid inflatable boat](https://tevy.dev/models/rigid-inflatable-boat) under CC0.
- **Personal watercraft, high-speed train, carving skis, bulldozer, pickup truck, wrecked sedan and launch tower**. From [tevy](https://github.com/iruizsalinas/tevy), released as [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). Links, revisions and digests for individual models are in `Game/tools/vehicles/inputs.json` in the source tree. Source GLBs were checked against the [published model catalogue](https://tevy.dev/models.json). Converted for the game, including shortening the watercraft, adapting its single nozzle to a twin pump drive and mirroring the power car to form a three-car island shuttle.

### Legacy mesh library

The original road vehicles and drone remain in the library for older previews. The present road and flight scenes use the vehicle pack above.

`fleet.bin` combines original Blender geometry with modified, indexed and quantized meshes from these Kenney kits. Each upstream archive includes a Creative Commons Zero declaration. The Kenney parts remain [CC0](https://creativecommons.org/publicdomain/zero/1.0/).

- [Car Kit 3.1](https://kenney.nl/assets/car-kit) supplies the sedan, SUV, delivery van, flatbed, scrap axle and front loader.
- [City Kit Industrial 2.0](https://kenney.nl/assets/city-kit-industrial) supplies the photovoltaic module and an industrial building.
- [City Kit Commercial 2.1](https://kenney.nl/assets/city-kit-commercial) supplies a high rise.
- [Space Kit 2.0](https://kenney.nl/assets/space-kit) supplies two retired spacecraft, an antenna, a generator and two train modules.
- [Space Station Kit 1.0](https://kenney.nl/assets/space-station-kit) supplies the workstation and seat.

`Game/tools/fleet.py` lists every mesh and verifies the input ZIP hashes. `Game/tools/build_models.py` builds the Pathfinder rover, cockpit instruments, three spacecraft, exposed frame and pressure vessel, two engine assemblies, landing struts, crossover, wheels, survey quadcopter and indexed rotor in Blender. The rotor mesh is instanced four times using the simulated motor angles. The original geometry generated by `Game/tools/port_models.py` includes a photovoltaic module, an electric drive unit, a coolant and power unit, a cargo container and two delivery vehicles and an electric catamaran. The delivery vehicles share steerable wheels with the electric crossover. The original twin waterjet, its nozzles, sponsons, step and handlebars are generated by `Game/tools/watercraft_model.py`. The 44 models in the shipping pack occupy 3,388,150 bytes. The [mesh packing notes](../tools/meshlevels.md) describe the three index ranges and the optional offline use of [meshoptimizer v1.3](https://github.com/zeux/meshoptimizer/releases/tag/v1.3). The four Saddle files are a single original printable part from `Game/tools/print_sample.py`. Neither Blender nor FreeCAD is redistributed in the game.

## Earth elevations

NOAA National Centers for Environmental Information. 2022. [ETOPO 2022 15 Arc-Second Global Relief Model](https://doi.org/10.25921/fd45-gt74). NOAA National Centers for Environmental Information. Accessed 2026-12-27, [60 arc-second surface elevation GeoTIFF](https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/60s/60s_surface_elev_gtif/ETOPO_2022_v1_60s_N90W180_surface.tif). The model description and metadata are available from [NCEI](https://www.ncei.noaa.gov/products/etopo-global-relief-model).

`Game/tools/relief.py` checks the source hash, averages each 5 × 5 block, then stores signed square-root encoded elevations in `relief.bin`. The FTREL006 file groups horizontal signed differences in blocks of eight. It decodes to the same bytes as FTREL005. Grid spacing is five arc minutes, about 9.3 km at the equator. Heights at game scale include procedural detail. The harbour, its hinterland, the valley and its transport links are fictional. The global map artwork is independent of the elevation samples. The two coastlines can differ, especially on small islands. The game world is unsuitable for navigation.

### Global land cover

We acknowledge the use of data from NASA's Global Imagery Browse Services (GIBS), part of the NASA Earth Science Data and Information System (ESDIS). [WMTS documentation](https://nasa-gibs.github.io/gibs-api-docs/access-basics/). MODIS combined Terra/Aqua, annual IGBP Land Cover Type, 2024, [MCD12Q1.061](https://doi.org/10.5067/MODIS/MCD12Q1.061), Friedl, M. and Sulla-Menashe, D. Accessed 2026-12-28 via the GIBS EPSG:4326 layer `MODIS_Combined_L3_IGBP_Land_Cover_Type_Annual`, 2024-01-01, 500m tile matrix set, overview level 3. [Class legend](https://gibs.earthdata.nasa.gov/colormaps/v1.3/MODIS_IGBP_Land_Cover_Type.xml). No affiliation or endorsement implied.

`Game/tools/landcover.py` checks the source bytes and converts 50 categorical tiles to runs in `landcover.bin`. The overview covers the world at 0.0703125° per cell, about 7.8 km at the equator. MODIS categories inform local canopy, settlement probability, fields and land colour. Their boundaries, individual plants, street plans, moisture, relief details and land use at player scale are generated. No satellite tiles are requested while playing.

### Climate and buildings

Beck, H. E., McVicar, T. R., Vergopolan, N. et al. (2023). [High-resolution (1 km) Köppen-Geiger maps for 1901–2099 based on constrained CMIP6 projections](https://doi.org/10.1038/s41597-023-02549-6), Scientific Data 10, 724. [Data, version 2](https://doi.org/10.6084/m9.figshare.21789074.v2) and [licence information](https://www.gloh2o.org/koppen/). The source maps and the repacked `climate.bin` are licensed separately under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

The game uses only the historical 1991–2020 classification at 0.1° resolution. `python Game/tools/climate.py path/to/koppen_geiger_tif.zip` checks the source raster hash and losslessly recodes its 30 land classes and its unclassified pixels into 240-sample row segments. For a coastal building district the game may consult a nearby classified cell. Roof pitches, materials, cloud effects and local vegetation are procedural interpretations. The maps identify climate regions, not individual buildings or street layouts.

## Terrain and vegetation

Urban ground reuses the same grass clumps and ground scans. A temporary one-metre paving mask keeps the roots clear of footpaths, courts, doors and roads. Only the innermost terrain tiles carry these clumps and the low preset skips drawing them. Ground materials use the same 4096 m origin shift as the terrain. City generation fixes the order of random draws for positions shared with the road index on each platform.

The following assets come from [Poly Haven](https://polyhaven.com/), distributed under its [CC0 license](https://polyhaven.com/license).

| Asset | Contributors | In-game use |
| --- | --- | --- |
| [Fir Sapling Medium](https://polyhaven.com/a/fir_sapling_medium) | Rico Cilliers, Rob Tuytel | Conifers |
| [Tree Small 02](https://polyhaven.com/a/tree_small_02) | Rico Cilliers | Deciduous crowns |
| [Searsia Lucida](https://polyhaven.com/a/searsia_lucida) | James Ray Cock, Jenelle van Heerden | Shrubs |
| [Grass Medium 01](https://polyhaven.com/a/grass_medium_01) | Rico Cilliers, Rob Tuytel | Blades near the player |
| [Leafy Grass](https://polyhaven.com/a/leafy_grass) | Charlotte Baglioni | Close ground detail |
| [Rocky Terrain 02](https://polyhaven.com/a/rocky_terrain_02) | Amal Kumar | Rolling hills |
| [Rock Face 04](https://polyhaven.com/a/rock_face_04) | Dimitrios Savva | Cliff faces |
| [Asphalt 03](https://polyhaven.com/a/asphalt_03) | Dario Barresi, Charlotte Baglioni | Road grain |
| [Leaves Forest Ground](https://polyhaven.com/a/leaves_forest_ground) | Dario Barresi, Dimitrios Savva | Leaf litter near tree roots |
| [Grass Ground](https://polyhaven.com/a/grass_ground) | Charlotte Baglioni | Grass and exposed soil |
| [Concrete Floor Worn 02](https://polyhaven.com/a/concrete_floor_worn_02) | Dimitrios Savva | Weathering on sidewalks and paved courts |

The offline tools pin the source URLs and SHA-256 checksums in `Game/tools/habitat.json`. They normalize scan colour and ambient occlusion, compress the normal slopes, reduce the woody skeleton, reconstruct leaf clusters, quantize the geometry and bake nine views per distant plant type. The game distributes `soil.bin` and `grove.bin`. The ground stores seven 512-pixel scans in BC1 with two-channel RGTC normal maps. The trunk shares its leaf sheet. The short grass uses crossed, bent strips baked from views of Grass Medium 01. The broadleaf mesh and the distant views share the same precomputed light through neighbouring branches. `forest.py` adds four stands of trees, each with nine views, and a periodic canopy height and colour field. Each image has its own bounds for tighter drawing. The vegetation uses BC3. Both BC1 and BC3 have software expansion for older GL drivers. Run from the repository root with Python, NumPy, Pillow, ispc_texcomp and Blender 4.5 to reproduce them.

```sh
python Game/tools/habitat.py --fetch build/inputs/forest
blender -b --factory-startup -Y --python-exit-code 1 --python Game/tools/grove.py -- build/inputs/forest
python Game/tools/impostors.py build/inputs/forest
```

### Earth at orbital altitude

The orbital cloud field and terrestrial cloud-cover guide in `clouds.bin` uses [NASA Blue Marble imagery](https://science.nasa.gov/svs/blue-marble-2002/), Reto Stöckli, NASA Goddard Space Flight Center, enhancements by Robert Simmon, MODIS Science Team. It combines two days of observations. The [original 8192 × 4096 TIFF](https://eoimages.gsfc.nasa.gov/images/imagerecords/57000/57747/cloud_combined_8192.tif) is also available from a [byte-identical archive](https://github.com/voltura/voltura-worlds/blob/main/assets/orbit/earth-clouds-8192.tif). `python Game/tools/clouds.py cloud_combined_8192.tif` verifies SHA-256, converts to 4096 × 2048 luminance, flips vertically and packs RGTC1 mip levels. The terrestrial view samples one compressed 512 × 256 mip for regional cover. Local density, movement, shadows, haze and water colour are procedural. This offline field does not report current weather. No NASA affiliation or endorsement.

The night-light intensity in `night.bin` is from the [2016 Black Marble grayscale world map](https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps/), NASA Earth Observatory, Joshua Stevens, using Suomi NPP VIIRS data. The [3 km JPEG](https://assets.science.nasa.gov/content/dam/science/esd/eo/images/imagerecords/144000/144897/BlackMarble_2016_3km_gray.jpg) is checked, downsampled to 4096 × 2048 and stored in an RGTC1 mip chain by `python Game/tools/night.py BlackMarble_2016_3km_gray.jpg`. Street-level glints and the harbour are fictional. The map records 2016 brightness, not a future census or a live observation. No NASA affiliation or endorsement.

`air.bin` is our integral table from `python Game/tools/air.py`, with exponential Rayleigh and aerosol profiles, a triangular ozone distribution and a spherical 100 km shell. The split at the horizon follows the principle of separate ground and sky paths discussed in [Bruneton's atmospheric model](https://github.com/ebruneton/precomputed_atmospheric_scattering/blob/master/atmosphere/model.h). We use a centroid approximation for solar illumination, not a full multiple-scattering solver.

`overflight.bin` covers four nested views of the launch harbour at 2, 8, 32 and 128 m per texel. The source includes terrain, roads, the footprints of surrounding towns and the bounding volumes of the port meshes. Rebuild after changing them. Each of ten mip levels contains four separately filtered BC7 images. The offline packer verifies that compression preserves the ocean, land and roof classification of every full-resolution pixel. Colour and partial coverage are lossy. On older GPUs the same CPU fallback as the Earth map handles one layer at a time.

From the repository root, using the [vehicle tools environment](../tools/vehicles/README.md) for Python and adjusting the executable path for the build configuration, run

```sh
cmake --build build --target overflight
build/Game/overflight Game/data build/harbour.rgba
python Game/tools/overflight.py build/harbour.rgba
```

### Low lunar orbit

The lunar approach uses [NASA's CGI Moon Kit](https://science.nasa.gov/svs/cgi-moon-kit/). Credit NASA's Scientific Visualization Studio, Ernie Wright, NASA/GSFC, Arizona State University and the LRO Camera and LOLA teams. The WAC camera mosaic and the laser altimeter elevation grid are processed into three compressed layers in `selene.bin`. There is no NASA affiliation or endorsement.

- [LROC image](https://assets.science.nasa.gov/content/dam/science/cds/svs/a000000/a004700/a004720/lroc_color_16bit_srgb_4k.tif) in sRGB at 4096 × 2048. We retain luminance for the close-up pass.
- [LOLA topography](https://assets.science.nasa.gov/content/dam/science/cds/svs/a000000/a004700/a004720/ldem_16.tif) at 16 pixels per degree. Heights are floating-point kilometres relative to a 1737.4 km sphere. We differentiate the field in the east and north directions for lighting. The landing radar, physical terrain and close-range map also sample this field from `lola.bin`. It stores a base, a range, and 64 one-byte residuals per 8 × 8 block. Fine-scale texture, small craters and rocks are procedural. Height packing introduces a 1.50 m RMS error and a 12.42 m maximum error relative to the input. These figures describe compression only.

With both files in that directory, first run `python Game/tools/regolith.py build/v3/refs/Luna`. Build `cmake --build build --target lunar_pack`, then run `python Game/tools/selene.py build/v3/refs/Luna --pack build/Game/lunar_pack.exe` (omit `.exe` on Linux). The packed file reuses the elevation blocks to predict the highest resolution slope maps. A sparse correction restores the original BC4 bytes exactly. The encoder compares every strip with the full atlas before publication. Omitting `--pack` writes the older uncompressed container of BC4 layers, which the renderer also accepts. The reader checks the source SHA-256 digests. The original small atlas remains available at long range. The spacecraft camera uses the same Moon ephemeris as the system chart. The flight model uses a fixed Laplace sphere with a geometric state transformation. No third-party game code is required.

### Milky Way and the optical finder

The diffuse field in `milky.bin` uses the [2020 Deep Star Maps](https://svs.gsfc.nasa.gov/4851) by Ernie Wright, NASA's Scientific Visualization Studio. Background stars are from ESA / Gaia / DPAC, Gaia DR2. This project uses the [celestial background without the bright Hipparcos and Tycho stars](https://assets.science.nasa.gov/content/dam/science/cds/svs/a000000/a004800/a004851/milkyway_2020_8k.exr). The HYG star catalogue is independently projected for each local observer. No agency endorsement is implied.

The 1,007 additional galaxy profiles are derived from [OpenNGC, Mattia Verga, revision d839b00](https://github.com/mattiaverga/OpenNGC/blob/d839b002484f4de9b3c3ead060df2bf12bc1e072/database_files/NGC.csv). They use a magnitude cut of 12 (V when available, otherwise B), recorded angular sizes and orientations. The Small Magellanic Cloud is omitted from this second pass since Gaia resolves it. Galaxies have synthetic light profiles. Their shapes, the photographic display curve and visor glare are artistic approximations. `milky.bin` is distributed separately under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/), with credit to Mattia Verga and the background data sources above.

Rebuild with `Game/tools/starfield.py` and put the EXR and the OpenNGC checkout (`NGC`) in the source folder passed as its argument. The tool checks the two file digests, flips to increasing right ascension and declination, resamples to 3072 × 1536, colour grades, adds faint galaxy profiles, and stores Y plus two signed differences per 4 × 4 block. Changing systems keeps the same far background and reprojects the HYG catalogue at the new origin. It is a small-baseline approximation. The sky is seen from inside the Galactic disc, so the plane and dark lanes are visible along the arms.

### Urban traffic and architecture

The port uses our own instanced facade geometry, directional room-depth shader, and a 512² single-channel skyline. The design draws on [Joost van Dongen's interior mapping technique](https://www.proun-game.com/Oogst3D/CODING/InteriorMapping/InteriorMapping.pdf). Longitudinal traffic control adapts the speed, relative-speed and stopping-gap terms in [Treiber and colleagues' Intelligent Driver Model](https://traffic-simulation.de/info/info_IDM.html), with our own curve limits, obstacle prediction, jerk limits and collision response. These are independent implementations.

### Procedural cities and country roads

The small settlement seed file `places.bin` is derived from the [Natural Earth 1:10m populated places simple dataset](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/10m-populated-places/), v5.1.2. [Natural Earth data are in the public domain](https://www.naturalearthdata.com/about/terms-of-use/). Each record stores longitude and latitude to a microdegree, an approximate population rank and a compact label. Run `python Game/tools/places.py` to reproduce the file from the pinned source archive. Nearby settlements may share a town centre when projected to the same cell. Other villages, buildings, roads, road names and land parcels are fictional. The local plane distorts distances toward the antipode. Coasts and settlement elevations are approximate.

The first thirteen paired layers in `walls.bin` use these CC0 sources.

- [Poly Haven Modular Urban Apartments Facade](https://polyhaven.com/a/modular_urban_apartments_facade) and [Modular Factory Facade](https://polyhaven.com/a/modular_factory_facade) under the [Poly Haven asset license](https://polyhaven.com/license). We combine matching wall and window sections, rasterise the meshes in orthographic projection and bake occlusion, paint and a separate glass mask.
- ambientCG [Facade018A](https://ambientcg.com/view?id=Facade018A), [Facade020A](https://ambientcg.com/view?id=Facade020A), [Facade022A](https://ambientcg.com/view?id=Facade022A) and [Facade025A](https://ambientcg.com/view?id=Facade025A) under the [ambientCG asset license](https://docs.ambientcg.com/license/). The offline tool processes base colour, normal, ambient occlusion and metalness maps.
- [tevy](https://github.com/iruizsalinas/tevy) [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) modules include a [paired window](https://tevy.dev/models/housing-facade-window), [caged window](https://tevy.dev/models/housing-facade-caged-window), [balcony](https://tevy.dev/models/housing-facade-balcony), [air conditioner bank](https://tevy.dev/models/housing-facade-ac-wall), [stone facade](https://tevy.dev/models/facade-stone-module) and [timber wall](https://tevy.dev/models/nordic-house-wall-window). We project the wall surfaces and glass, remove fixed illumination and convert projecting hardware to simplified, vertex-coloured meshes in `vehicles.bin`. One layer shows the more distant modules with the fittings in place.

With the [vehicle tools environment and downloaded inputs](../tools/vehicles/README.md), run `python Game/tools/facades.py build/wall-sources --assets assets --work obj`. Input URLs and SHA-256 hashes are in `Game/tools/facades.json` and `Game/tools/vehicles/inputs.json`. The original model files and source textures stay outside the runtime package. The two arrays contain 512² BC1 colour and 256² BC4 window masks with mipmaps for each layer. The runtime shader computes reflections, room lighting, dirt and scale filtering. The offline launch atlas uses the same road and lot functions as the surface.

Layers 13 through 17 are original elevations drawn by `Game/tools/towers.py`. The facade tool bakes horizontal ribbon windows, vertical fins, glazed curtain walls, enclosed bays and open galleries at four times the output resolution per axis. It downsamples the window masks separately. The runtime uses these masks to light individual rooms and floors, apply reflections and shift the view behind balcony railings. No other source files are needed for these five layers.

`roofing.bin` contains four original 256² BC4 masks for flat and industrial roofs. The generated relief represents membrane laps, repairs, terrace joints and standing seams. Run `python Game/tools/roofing.py` and `python Game/tools/compact.py roofing` from the repository root. The masks share the facade array in the player and occupy 174,816 bytes including mipmaps. Rooftop mechanical equipment reuses the five tevy models credited below. Equipment positions and rotor clearance envelopes are computed from the building footprint and identifier.

The display windows use [tevy CC0 1.0 assets](https://tevy.dev/models), including a [bakery stall](https://tevy.dev/models/bakers-awning-stall), [espresso machine](https://tevy.dev/models/espresso-machine), [gondola shelves](https://tevy.dev/models/grocery-shelf-run), [washer](https://tevy.dev/models/washing-machine), [bicycle](https://tevy.dev/models/road-bicycle), [bookcase](https://tevy.dev/models/bookshelf), [workbench](https://tevy.dev/models/tool-chest-bench) and [tulips](https://tevy.dev/models/tulip-cluster). All 37 source slugs, versions, byte sizes and checksums are in `Game/tools/interiors.json`. The source URL for each is `https://tevy.dev/models/{slug}/v{version}/lod0.glb`. The converter verifies the file and its CC0 declaration, stages furniture in eight original layouts and bakes two walls, a back wall, display cutouts and floor shading into `arcades.bin`. The shader uses [interior mapping](https://www.proun-game.com/Oogst3D/CODING/InteriorMapping/InteriorMapping.pdf) to render a view through the glass. These are exterior views only. No furnishings are physical items in the game.

### Earth map, snow and mountain texture compression

The converter in `Game/tools/bptc.py` uses [ISPC Texture Compressor](https://github.com/GameTechDev/ISPCTextureCompressor) through `ispc-texcomp` in the vehicle tools environment. Surface materials and map colours use lossy BC7 encoding. Each channel is filtered independently. The mountain shader uses only the first three mip levels. Rows wholly above the horizon take no disk space. The rebuild checks binary coverage along the ridge.

On GPUs with [BPTC](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_texture_compression_bptc.txt) support the game uploads the blocks directly. On other GL 3.3 drivers, [bcdec](https://github.com/iOrange/bcdec), © 2022 Sergii Kudlai, expands one mip at a time during initialisation. The vendored header (trailing spaces removed) comes from Git blob `553c3ec5a8b99082956f6b2118d508ae384feb23` under the [MIT license](licenses/bcdec-MIT.txt). The command-line option `--unpack-maps` exercises this fallback.

### City profiles and street geometry

The height and density priors in `heights.bin` use [GHS-BUILT-H R2023A](https://doi.org/10.2905/85005901-3A49-48DD-9D19-6261354F56FE), Pesaresi, Martino and Politis, Panagiotis (2023), European Commission, Joint Research Centre. The [2018 height layers on the AWS Open Data Registry](https://registry.opendata.aws/ghs-built-h/) were accessed on 2026-12-28 under [Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/). Modified for this game. The original authors and the Commission do not endorse the game.

`python Game/tools/heights.py build/height-sources` reads only the 8× overviews of the World Mollweide products. The range digests are pinned in `heights.json`. Around each Natural Earth point, the tool samples a 15×15 neighbourhood of roughly 800 m cells. It reduces net and gross built height to quantiles, a density proxy, a direction of concentration and a coverage count. There are eight bytes per place. Cells including water and voids may bias these statistics. The building designs and street graph are synthetic, with an independent fallback where the samples are sparse.

The same script writes `built.bin` for 994 larger centres. Each 15 × 15 field spans about 12 km in the source projection. Each byte retains four bits of net height and four bits of the gross-to-net ratio, or zero where the observations are inadequate. Height and density guide a compact procedurally generated district. Street orientation, outlines and building locations are invented.

### Urban coastlines

`tidal.bin` contains 17 × 17 signed square-root height samples from the NOAA ETOPO 2022 60 arc-second surface described above at each of the 994 centres. For 586 locations with low terrain it also uses a modified selection of water pixels from [ESA WorldCover 10 m 2021 v200](https://doi.org/10.5281/zenodo.7254221) obtained through [ESA WorldCover data access](https://esa-worldcover.org/en/data-access) on 2026-12-28, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium

Zanaga, D., Van De Kerchove, R., Daems, D., De Keersmaecker, W., Brockmann, C., Kirches, G., Wevers, J., Cartus, O., Santoro, M., Fritz, S., Lesiv, M., Herold, M., Tsendbazar, N.E., Xu, P., Ramoino, F., Arino, O. (2022). ESA WorldCover 10 m 2021 v200. [doi:10.5281/zenodo.7254221](https://doi.org/10.5281/zenodo.7254221).

The adjoining coastal plains in `lowlands.bin` use modified ESA WorldCover 2021 v200 and Copernicus Sentinel data under the same attribution and CC BY 4.0 licence. On 2026-12-29, the offline converter selected permanent water pixels from 458 map tiles. `python Game/tools/lowlands.py build/worldcover Game/data/lowlands.bin` checks the byte ranges pinned in `lowlands.json` and resamples the 32× overviews onto the game ground plane at 448 m spacing. Each of 586 masks covers about 100 km across. The lowlands guide the blend between surveyed coast and generated terrain. Dykes, precise shorelines and river depths cannot be inferred from these masks.

`python Game/tools/water.py path/to/ETOPO2022_60s.tif build/worldcover` checks the NOAA file and the byte ranges listed in `water.json` from 346 Cloud Optimized GeoTIFFs. It samples permanent water (class 80) at 80 m spacing from the 8× overview. The runtime blends the 224 × 224 masks into low-lying land, tapering their edges into the global DEM. Only sea-level water is simulated. Inland lakes at other elevations and small rivers are incomplete. Near roads and buildings, the ground is graded for play. No source organisation endorses these modifications.

### Street meshes

The fourteen building meshes and thirteen street or roof accessories are [tevy](https://tevy.dev/) assets released under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). Original model URLs, lengths and hashes are pinned in `Game/tools/vehicles/inputs.json`. The offline build reorients the models, selects structural components, bakes occlusion and roof elevations, separates glass and packs colour maps and more distant geometry.

- [corner shop block](https://tevy.dev/models/corner-shop-block)
- [public housing slab](https://tevy.dev/models/public-housing-slab)
- [office tower](https://tevy.dev/models/office-tower)
- [apartment block](https://tevy.dev/models/apartment-block)
- [red cottage](https://tevy.dev/models/red-cottage)
- [village house](https://tevy.dev/models/village-house)
- [garage](https://tevy.dev/models/garage)
- [village shop](https://tevy.dev/models/village-shop)
- [adobe house](https://tevy.dev/models/adobe-house)
- [korean villa block](https://tevy.dev/models/korean-villa-block)
- [korean apartment tower](https://tevy.dev/models/korean-apartment-tower)
- [workshop building](https://tevy.dev/models/workshop-building)
- [school building](https://tevy.dev/models/school-building)
- [warehouse](https://tevy.dev/models/warehouse)
- [glass bus shelter](https://tevy.dev/models/glass-bus-shelter)
- [park bench](https://tevy.dev/models/park-bench)
- [city bicycle](https://tevy.dev/models/city-bicycle)
- [drink vending machine white](https://tevy.dev/models/drink-vending-machine-white)
- [fire hydrant](https://tevy.dev/models/fire-hydrant)
- [mailbox row](https://tevy.dev/models/mailbox-row)
- [street recycling bin](https://tevy.dev/models/street-recycling-bin)
- [utility pole](https://tevy.dev/models/utility-pole)
- [apartment playground](https://tevy.dev/models/apartment-playground) and [basketball hoop](https://tevy.dev/models/basketball-hoop) v1. Reduced the meshes and baked their colours into vertices. The hoop has an opaque backboard to keep it in the street furniture pass.
- [concrete utility pole](https://tevy.dev/models/concrete-utility-pole) v1. Retained the mast, crossarms and electrical hardware, baked the colours per vertex and built three mesh levels. Runtime geometry replaces the original stub and drop cables.
- [rooftop water tank](https://tevy.dev/models/rooftop-water-tank)
- [rooftop satellite dish small](https://tevy.dev/models/rooftop-satellite-dish-small)
- [rooftop condenser pair](https://tevy.dev/models/rooftop-condenser-pair)
- [rooftop air handler](https://tevy.dev/models/rooftop-air-handler)
- [rooftop vent stacks](https://tevy.dev/models/rooftop-vent-stacks)

### Urban relief and service districts

The optional courtyard pass uses existing density samples and completed street edges. It revisits empty plots bounded by at least three streets and excludes through roads, existing estates, unsupported grades and protected approaches. Its generated buildings and 384 × 384 single-channel night light field add no new geographic downloads. Night lighting is a projected approximation outside the range of individual lamps.

[Copernicus DEM GLO-90](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) from the [public AWS mirror](https://registry.opendata.aws/copernicus-dem/), retrieved 2026-12-28. Attribution for the modified data in `uplands.bin`

> produced using Copernicus WorldDEM-90 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved

The game uses the 6 arc-second overview of 1,163 cloud-optimised GeoTIFFs. These measure surface heights including vegetation and structures. We reduce isolated peaks, use the GHSL height and coverage fields described above to estimate the ground below dense buildings, and resample 994 regions in local east/south coordinates. The result is an approximation for gameplay. The 192, 384 and 768 m spacings depend on the variation in relief. The runtime stores 5,914,978 rounded heights in 3,028,092 bytes. It unpacks up to six charts per terrain worker and blends their edges with ETOPO. The street profiles, buildings and fine-scale relief are generated.

Run `python Game/tools/uplands.py build/copernicus` with NumPy and Pillow. The script checks the gazetteer and requested GeoTIFF byte ranges against `Game/tools/uplands.json`. It also reads `built.bin` from the GHSL conversion. The download cache stays outside the game.

The compact table `terraces.bin` uses the Natural Earth positions, the modified Copernicus DEM and the GHSL built-up fields above. It stores 45 offsets for the centres of **generated** towns on steep ground. The source data retain their original geographic coordinates. The offsets use 384 m units on the local ground plane and never exceed 3.84 km. The attribution terms for the source layers apply. Build the optional `terrace_pack` target and run `terrace_pack Game/data` after generating the input tables. An optional second argument writes to a separate file for comparison.

### Parkland

Full-block groves, lawns and avenues use existing street edges, local climate, a deterministic cell seed and the elevation sources credited above. The landscaping is fictional. Trunks, shrubs, paths and lamp positions are generated locally. The benches and litter bins reuse the credited CC0 street meshes. The pavement and distant canopy use existing texture arrays.

After the street, berth and bypass surveys, build `parkland_test` and run `parkland_test Game/data --bake path/to/trails.bin` on the reference build. This command ignores the previous table. It samples the in-game ground profile at 49 points per candidate path, including its approach to the street. `trails.bin` contains only the 5,850 six-byte cell addresses excluded by the elevation or 16.8% grade checks, plus an eight-byte header. These are gameplay thresholds. The file inherits the terrain and land use attributions. Install it under `Game/data`, then use `parkland_test Game/data --survey` to repeat the centreline checks and `parkland_test Game/data --all` for fixture and pedestrian checks.

## Mars laser topography and body frame

[The NASA Planetary Data System Geosciences Node](https://pds-geosciences.wustl.edu/missions/mgs/megdr.html) distributes the Mars Global Surveyor MOLA team’s Mission Experiment Gridded Data Records. The input is the [MEGT90N000EB image](https://pds-geosciences.wustl.edu/mgs/urn-nasa-pds-mgs_mola_topography_derived/meg016/megt90n000eb.img) and its [PDS label](https://pds-geosciences.wustl.edu/mgs/urn-nasa-pds-mgs_mola_topography_derived/meg016/megt90n000eb.xml). Data credit NASA, GSFC and the MGS MOLA team. No affiliation or endorsement is implied.

`Game/tools/mola.py` wraps the east-positive 16 samples/degree raster at 180° and encodes 8×8 blocks as fitted planes or 4/8-bit local heights in `mola.bin`. The game adds these metres above the areoid to a sphere of radius 3389.5 km, with procedural small-scale relief. Across the 16,588,800 original cell centres encoding alone contributes a mean absolute error of 14.72 m, 21.75 m RMS, peak 128 m. These statistics exclude the spherical approximation, synthetic terrain, interpolation and measurement uncertainty.

The Mars body frame uses the pole, prime meridian and periodic terms from [NAIF PCK00011](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/pck/pck00011.tpc). [JPL planetary parameters](https://ssd.jpl.nasa.gov/planets/phys_par.html) and [gravitational parameters](https://ssd.jpl.nasa.gov/astro_par.html) supply the reference radius and GM.
