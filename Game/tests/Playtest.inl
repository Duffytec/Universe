#include "ManualTurn.h"
// Exercise the same command handlers as interactive play, with an isolated save.
// Rendering is intentionally sampled; this is not a throughput benchmark.
void verify(GLFWwindow* w, Render& r, Hud& hud, const Catalog& cat, int width, int height, std::ostream& log,
            const fs::path& base) {
    Controller app(
        w,
        fs::current_path() /
            ("smoke-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".sav"),
        cat);
    auto require = [](bool ok, const char* what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    {
        // Use a clean renderer. A street-only visit must not allocate
        // either off-world sky, the black-hole lens or its orbit atlas.
        auto empty = [&] {
            return r.tex[1] && !r.tex[2] && !r.tex[3] && !r.tex[4] && !r.nullOrbits &&
                   !r.skies[1].pending() && !r.skies[2].pending();
        };
        Game viewer;
        r.selectSky(viewer, .001);
        require(empty(), "distant skies resident in town");
        auto field = loadSidereal(base / "data");
        size_t compared = 0;
        auto checkSky = [&](int side) {
            SkyBands bands(cat, side);
            GLuint id = r.tex[side == 2 ? 4 : side + 1];
            require(id && !r.skies[side].pending(), "partial sky in frame");
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, id);
            Sidereal image(size_t(bands.stride()) * bands.height()), strip;
            glGetTexImage(GL_TEXTURE_2D, 0, side ? GL_RGB : GL_RGBA, GL_UNSIGNED_BYTE, image.data());
            checkGL("sky readback");
            for(int i=0;i<bands.count();++i) {
                bands.compose(field, i, strip);
                require(std::equal(strip.begin(), strip.end(), image.begin() + i*strip.size()), "wrong sky rows");
            }
            compared += image.size();
        };
        checkSky(0);
        viewer.mode = Mode::Ship;
        viewer.route = 1;
        r.selectSky(viewer, .001);
        require(!r.tex[2] && r.skies[1].task.valid(), "sky preparation called GL");
        auto& black = r.skies[1];
        black.task.wait();
        r.selectSky(viewer, .001);
        require(black.adding && black.adding->strip == 1 && !r.nullOrbits, "preload budget");
        viewer.phase=Phase::Cruise;
        viewer.cruisePos=saturnMouth(viewer.earth)+V(mouthKm*50.,0.,0.);
        r.selectSky(viewer,.001);
        require(r.tex[3] && !r.nullOrbits, "surface atlas preflight");
        viewer.system = 1;
        viewer.cruisePos = {echoRadius, 0., 0.};
        r.selectSky(viewer, .001);
        require(r.nullOrbits, "moving observer atlas");
        auto count = r.lightPaths.updates;
        r.selectSky(viewer, .001);
        require(count == r.lightPaths.updates, "stationary ray cache");
#include "Kerr.inl"
        viewer.system = 0;
        checkSky(1);
        viewer.route=2;
        viewer.phase=Phase::Transit;
        r.selectSky(viewer,.001);
        checkSky(2);
        r.retireSkies(2,glfwGetTime()+9.);
        require(!r.tex[2]&&!r.tex[3]&&!r.nullOrbits&&r.tex[4], "old sky retained");
        r.retireSkies(0,glfwGetTime()+9.);
        require(empty(), "old texture handles");
        viewer.system=1;
        r.selectSky(viewer,.001);
        checkSky(1);
        r.retireSkies(0,glfwGetTime()+9.);
        require(empty(), "return to earth");
        log<<"Sky readback "<<compared<<" bytes, preflight and direct entry, idle release OK\n";
    }
    auto finishRoad = [&] {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (app.roadSearch.busy()) {
            app.pollRoad();
            require(std::chrono::steady_clock::now() < deadline, "road worker timeout");
            std::this_thread::yield();
        }
    };
    {
        // Compare the same triangles and rebased instances sent to the driver
        // to the contact surface, not just to the fitted building height.
        auto shapes = meshes();
        auto scene = std::make_unique<Scene>();
        auto d = [](F p) { return V(p.x,p.y,p.z); };
        int probes = 0, hips = 0;
        double worst = 0.;
        for (V eye : {V(30864.,48.,-51632.),V(335472.,48.,1689904.),V(10875696.,48.,4743568.)}) {
            V origin(round(eye.x/4096.)*4096.,0.,round(eye.z/4096.)*4096.);
            scene->moving.origin=origin;
            scene->streets(eye,2);
            for(auto& chunk:scene->urban.blocks) {
                if(chunk.shape!=Gable&&chunk.shape!=Hip)continue;
                auto& roof=shapes[chunk.shape];
                for(int i=chunk.first; i<chunk.first+chunk.count; ++i) {
                    auto& inst=scene->urban.parts[i];
                    V c=origin+d(inst.center);
                    if(flat(c,eye)>707.)continue;
                    hips+=chunk.shape==Hip;
                    for(size_t t=0;t<roof.size();t+=3){
                        if(roof[t].n.y<=.001)continue;
                        V q=(d(roof[t].p)+d(roof[t+1].p)+d(roof[t+2].p))/3.;
                        V p=c+d(inst.x)*q.x+d(inst.y)*q.y+d(inst.z)*q.z;
                        double e=std::abs(districtSupport(p+V(0.,.1,0.))-p.y);
                        worst=std::max(worst,e);
                        if(e>.002)log<<"Roof mismatch "<<c.x<<" "<<c.y<<" "<<c.z<<" "<<e<<"\n";
                        require(e<.002,"roof facet support");
                        require(districtObstacle(p-V(0.,.022,0.),0.)&&!districtObstacle(p+V(0.,.022,0.),0.),
                                "roof facet collision");
                        ++probes;
                    }
                }
            }
        }
        log<<"Pitched roof triangles "<<probes<<", "<<hips<<" hipped roofs, maximum error "<<worst<<" m\n";
        require(probes>300&&hips>10,"insufficient pitched roof coverage");
    }
    {
        // Read back the actual GLSL wave envelope on the render GPU.
        // The same local h field is uploaded once and sampled by both
        // the water vertex shader and the live buoyancy probes.
        Program grid;
        grid.submit(base / "shaders", "water.vert", "sky.frag", false, true);
        grid.link();
        grid.use();
        PlanetMaps::assign(grid);
        // Even with rasterization disabled, Mesa validates all sampler types
        // at draw time. Match the sky's array binding for Kerr rays.
        setRayFrame(grid);
        grid.frame("camera", {1, 0, 0}, {0, 1, 0}, {0, 0, -1});
        grid.set("fov", 1.f, 1.f);
        grid.set("eye", V{});
        GLuint feedback = 0;
        glGenBuffers(1, &feedback);
        glBindVertexArray(r.oceanVAO);
        glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, feedback);
        constexpr int vertices = 193 * 225;
        std::vector<float> values(vertices * 5);
        glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, values.size() * sizeof(float), nullptr, GL_STREAM_READ);
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, feedback);
        glEnable(GL_RASTERIZER_DISCARD);
        double error = 0.;
        double contactError=0.,squared=0.;
        int contacts=0;
        Game reference;
        shoreTrial(reference,false);
        int count = 0;
        for (double time : {8., 36., 44., 48., 49.74, 50., 52., 52.3, 53.5, 55.86, 58., 65.999, 66.001, tideAt(0).period * .5}) {
            Tide t = tideAt(time);
            grid.set("seaLevel", float(t.height));
            grid.set("time", float(std::fmod(time,8192.)));
            grid.set("tide", V(t.centre, t.amplitude, t.speed));
            glBeginTransformFeedback(GL_POINTS);
            glDrawArrays(GL_POINTS, 0, vertices);
            glEndTransformFeedback();
            checkGL("ocean grid feedback draw");
            glGetBufferSubData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, values.size() * sizeof(float), values.data());
            for (int i = 0; i < vertices; ++i) {
                auto p = values.data() + 5 * i;
                require(std::isfinite(p[0]) && std::isfinite(p[2]) && std::isfinite(p[4]),
                        "non-finite water vertex");
                double delta = t.height + p[4] * t.amplitude - t.level(p[0], p[2]);
                error = std::max(error, std::abs(delta));
                ++count;
            }
            // Interpolate both faces in exactly the index order submitted in
            // Render. Probe the same quarter-metre survey grid regardless of
            // tessellation. Vertex equality alone misses a floating boat.
            reference.proper = time;
            reference.earth = time * reference.ratio();
            auto node = [&](int i) {
                auto p = values.data() + 5 * i;
                return V{p[0],p[1],p[2]};
            };
            int row=0;
            for(int iz=0;iz<=104;++iz) {
                double z=-17.+iz*.25;
                while(row<223 && node((row+1)*193).z<z) ++row;
                int col=0;
                for(int ix=0;ix<=96;++ix) {
                    double x=-12.+ix*.25;
                    while(col<191 && node(col+1).x<x) ++col;
                    int k=193*row+col;
                    V a=node(k), b=node(k+1), c=node(k+193), d=node(k+194);
                    double u=(x-a.x)/(b.x-a.x), v=(z-a.z)/(c.z-a.z);
                    double h=u+v<=1. ? a.y+(b.y-a.y)*u+(c.y-a.y)*v :
                                         d.y+(c.y-d.y)*(1.-u)+(b.y-d.y)*(1.-v);
                    double gap=std::abs(reference.waterAt({x,h,z})-h);
                    contactError=std::max(contactError,gap);
                    squared+=gap*gap;
                    ++contacts;
                }
            }
            require(values.front() < -1000 && values[vertices * 5 - 3] > 1500, "ocean mesh extent");
        }
        log<<"Night sea interior probes "<<contacts<<" maximum "<<contactError<<" m rms "<<std::sqrt(squared/contacts)<<" m\n";
        require(contacts==142590 && contactError<.027 && std::sqrt(squared/contacts)<.003,"landing cut interpolation");
        Game ripple;
        V world(13776592.6, -2., -474847.21);
        V offset(std::round(world.x / 4096.) * 4096., 0., std::round(world.z / 4096.) * 4096.);
        ripple.proper = 7138920.26;
        WaterFrame push;
        push.add(world, world, .6, 1., {2.3, .9, -1.4});
        for (int i = 0; i < 59; ++i)
            ripple.ripples.update(world, 0, push, 1. / 40.);
        auto& ring = ripple.ripples;
        sample(9, r.rippleField);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Ripples::side, Ripples::side, GL_RG, GL_FLOAT,
                        ring.cells.data());
        grid.set("seaLevel", -2.f);
        grid.set("eye", world - offset);
        grid.set("localPatch", 1);
        grid.set("rippleField", 9);
        WindSea wind(offset, ripple.proper);
        grid.set("oceanPhase", wind.phase);
        grid.set("oceanWarp", wind.warp);
        grid.set("field", V(ring.center.x - offset.x, ring.center.z - offset.z,
                            1. / (Ripples::spacing * Ripples::side)));
        glBeginTransformFeedback(GL_POINTS);
        glDrawArrays(GL_POINTS, 0, Ripples::total);
        glEndTransformFeedback();
        glGetBufferSubData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, Ripples::total * 5 * sizeof(float), values.data());
        double deltaH = 0.;
        for (int i = 0; i < Ripples::total; ++i) {
            auto p = values.data() + 5 * i;
            double h = ripple.waterAt(V(p[0], 0., p[2]) + offset);
            deltaH = std::max(deltaH, std::abs(h - p[1]));
        }
        log << "Local Earth wake " << Ripples::total << " GPU probes, maximum height error " << deltaH << "m\n";
        require(deltaH < .00025, "Earth ripple GPU mismatch");
        glDisable(GL_RASTERIZER_DISCARD);
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
        glDeleteBuffers(1, &feedback);
        glBindVertexArray(r.blank);
        log << "Ocean envelope " << count << " GPU samples, max CPU discrepancy " << error << " m\n";
        require(error < .002, "wave physics differs from rendered crest");
        checkGL("wave transform feedback");
    }
    {
        Program land;
        land.submit(base / "shaders", "regolith.vert", "depth.frag", false, true);
        land.link();
        land.use();
        for (bool mars : {false, true, false}) {
            r.moonMesh.prepare(true, true, mars);
            glActiveTexture(GL_TEXTURE7);
            glBindTexture(GL_TEXTURE_2D, r.moonMesh.height);
            glActiveTexture(GL_TEXTURE0);
            glBindVertexArray(r.moonMesh.vao);
            land.set("terrain", 7);
            land.set("around", 120);
            land.frame("camera", {1., 0., 0.}, {0., 1., 0.}, {0., 0., -1.});
            land.set("fov", 1.f, 1.f);
            land.set("limit", 12.f);
            land.set("ring", .12f, .04f);
            GLuint feedback = 0;
            glGenBuffers(1, &feedback);
            glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, feedback);
            constexpr int samples = 120 * 116;
            std::vector<float> out(samples * 3);
            glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, out.size() * sizeof(float), nullptr, GL_STREAM_READ);
            glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, feedback);
            glEnable(GL_RASTERIZER_DISCARD);
            double worst = 0., sum = 0.;
            int count = 0;
            for (Geo location : std::array<Geo, 6>{{{.002, .07},
                                                    {-1.141, -.0748},
                                                    {-pi + .00001, .52},
                                                    {-.79, -1.286},
                                                    {1.12, 1.49},
                                                    {pi - .000001, 0.}}}) {
                V n = moonNormal(location);
                MoonGround surface(n, mars);
                auto t = surface.frame;
                anchorElevation(land, n, mars);
                land.frame("toMoon", t.x, t.y, t.z);
                land.set("source", float(rockHeight(n, mars)), 1.71f);
                for (V eye : {V(0., 1.71, 0.), V(112., 12., -65.)}) {
                    land.set("eye", eye);
                    glBeginTransformFeedback(GL_POINTS);
                    glDrawArrays(GL_POINTS, 0, samples);
                    glEndTransformFeedback();
                    glGetBufferSubData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, out.size() * sizeof(float), out.data());
                    for (int j = 0; j < samples; j++) {
                        auto p = &out[j * 3];
                        double error = surface.floor(p[0], p[2]) - p[1];
                        require(std::isfinite(error), "Non-finite lunar ground");
                        worst = std::max(worst, fabs(error));
                        sum += error * error;
                        ++count;
                    }
                }
            }
            glDisable(GL_RASTERIZER_DISCARD);
            glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
            glDeleteBuffers(1, &feedback);
            glBindVertexArray(r.blank);
            r.moonMesh.prepare(false, false);
            log << (mars ? "Mars MOLA and dune probes " : "Lunar DEM and crater probes ") << count << " worst "
                << worst << " m, rms " << sqrt(sum / count) << " m\n";
            require(worst < .03, mars ? "Martian GPU height differs from collision"
                                      : "Lunar GPU height differs from collision");
        }
        checkGL("LOLA transform feedback");
    }
    auto& g = app.game;
    int frames = 0, minTiles = Landscape::capacity, maxTiles = 0, maxActive = 0;
    auto paint = [&]() {
        r.begin();
        auto offset = r.lunarTiles.offset;
        const bool frozenSurvey = r.sensor.frozen(g);
        if (app.reuseMenu(width, height))
            r.repeatSurface(g, width, height);
        else if (app.ui.choosing())
            app.drawWheelScene(r, width, height);
        else if (app.ui.garage.active) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, width, height);
            glClear(GL_COLOR_BUFFER_BIT);
        } else if (app.tourOpen())
            app.drawTour(r, width, height);
        else if (app.ui.title && app.ui.practiceOpen)
            app.drawPractice(r, width, height);
        else
            r.draw(g, width, height);
        require(r.lunarTiles.offset <= offset + 524288, "lunar per-frame byte limit");
        if (g.orbit())
            require(r.stats.total == 0 && r.stats.terrainPatches == 0, "ground submissions in orbit");
        if (g.system == 2 && g.mode == Mode::Foot && g.phase == Phase::Ground) {
            require(r.stats.terrainPatches < r.stats.tiles && r.stats.tiles <= Landscape::capacity,
                    "terrain view budget");
            if (frozenSurvey) {
                require(r.stats.terrainPatches == 0 && r.stats.total == 0 && r.stats.calls <= 3,
                        "frozen surface rendered terrain");
            } else {
                maxActive = std::max(maxActive, r.stats.tiles);
                minTiles = std::min(minTiles, r.stats.terrainPatches);
                maxTiles = std::max(maxTiles, r.stats.terrainPatches);
            }
        }
        app.readView(r);
        hud.render(g, cat, app.ui, r.stats, width, height);
        app.rememberMenu(r, g, width, height);
        r.finish();
        checkGL("playtest");
        glfwSwapBuffers(w);
        glfwPollEvents();
        ++frames;
    };
    auto press = [&](int key) {
        app.key(key);
        paint();
    };
    auto clickAction = [&](int key) {
        const auto& ui = app.ui;
        auto i = std::find_if(ui.actions.rbegin(), ui.actions.rend(),
                              [&](const auto& a) { return a.action == key; });
        if (i == ui.actions.rend())
            log << "Missing action " << key << " frame " << frames << "\n";
        require(i != ui.actions.rend(), "missing button");
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        app.mouse((i->x + .5 * i->w) * ww / ui.canvasX, (i->y + .5 * i->h) * hh / ui.canvasY);
        require(ui.hit() == key, "blocked button");
        app.click(GLFW_PRESS);
        app.click(GLFW_RELEASE);
        paint();
    };
    auto advance = [&](int steps, Control in = Control{}) {
        for (int i = 0; i < steps; ++i) {
            if (!app.menu())
                app.advance(in);
            else if (app.ui.map) {
                app.ui.updateChart(g, tick);
                app.ui.uiTime += tick;
                g.stepSatellites(tick, true);
            }
            if (i % 36 == 0)
                paint();
        }
    };
    auto walk = [&](V target) {
        Control in;
        in.move = 1;
        in.sprint = true;
        int donor = -1;
        if (!g.site())
            for (int j = 0; j < int(nodes.size()); ++j)
                if (length(nodes[j].pos - target) < .01)
                    donor = j;
        for (int i = 0; i < 2200 && (donor < 0 ? flat(g.body.pos, target) > 2.39
                                               : nodes[donor].distance(g.body.pos + V(0., .8, 0.)) > 1.24);
             i++) {
            g.body.yaw = azimuth(target - g.body.pos);
            g.step(in);
            if (i % 42 == 0)
                paint();
        }
        require(g.interact().type != Target::None, "unreachable interaction");
        if (donor >= 0)
            require(g.interact().type == Target::Node && g.interact().id == donor, "incorrect donor");
        press(GLFW_KEY_E);
    };
    {
        // A frozen shore must be identical with a fresh surface array and
        // with the Earth cloud/light array left behind by the previous sky.
        Game coast = scene(7);
        auto opening = shoreView(coast, 0., double(width) / height);
        const int strip = std::max(1, height / 6);
        std::vector<unsigned char> first(size_t(width) * strip * 4), second(first.size());
        auto shore = [&](std::vector<unsigned char>& pixels) {
            r.begin();
            r.draw(coast, width, height, &opening);
            r.finish();
            glReadPixels(0, 0, width, strip, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            ++frames;
        };
        glActiveTexture(GL_TEXTURE14);
        glBindTexture(GL_TEXTURE_2D_ARRAY, r.soil[1]);
        glActiveTexture(GL_TEXTURE0);
        shore(first);
        shore(second);
        int worst = 0;
        for (size_t i = 0; i < first.size(); ++i)
            worst = std::max(worst, std::abs(int(first[i]) - int(second[i])));
        log << "Shore after sky pass, worst channel delta " << worst << "\n";
        require(worst <= 1, "ground material changed after a sky pass");
        checkGL("shore material");
    }
    {
        // The result must not depend on which side of the building the
        // camera is looking at, including the non-indirect GL 3.3 path.
        Game street;
        StreetTour fixed;
        require(fixed.select(matchPlace("Shanghai").at(0), 27), "city sight fixture");
        fixed.start(street);
        bool use = r.useSight, indirect = r.cityDraw.enabled;
        std::vector<unsigned char> first(size_t(width) * height * 4), second(first.size());
        auto draw = [&](bool reject, std::vector<unsigned char>& dst) {
            r.useSight = reject;
            r.begin();
            r.draw(street, width, height);
            r.finish();
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, dst.data());
            ++frames;
        };
        int hidden = 0, clipped = 0, removed = 0;
        for (int i = 0; i < 12; ++i) {
            street.body.yaw = pi * i / 6.;
            street.body.pitch = .193 * std::sin(i * .87);
            r.cityDraw.enabled = i < 6 && indirect;
            draw(false, first); // settle cache after rotating
            draw(false, first);
            int before = r.stats.visible;
            draw(true, second);
            int worst = 0, diff = 0;
            if (first != second)
                for (size_t j = 0; j < first.size(); ++j) {
                    int delta = std::abs(int(first[j]) - int(second[j]));
                    worst = std::max(worst, delta);
                    diff += delta > 1;
                }
            if (worst > 1)
                log << "View " << i << " differs in " << diff << " channels, worst " << worst << "\n";
            require(worst <= 1, "occlusion removed visible street geometry");
            hidden += r.stats.occludedStreet;
            clipped += r.stats.clippedStreet;
            removed += before - r.stats.visible;
        }
        r.useSight = use;
        r.cityDraw.enabled = indirect;
        require(hidden > 0 && clipped > 0 && removed > 0, "no city visibility work saved");
        // Check real 16-bit depth near the projected centre of every
        // sizeable wall lid. A higher caster on the same sun ray is fine.
        auto& layer = r.districtShade;
        require(r.streetScale > 0. && layer.tex && layer.w == layer.h && r.townSun.y > .047,
                "missing district shadows");
        std::vector<uint16_t> depth(size_t(layer.w) * layer.h);
        glBindTexture(GL_TEXTURE_2D, layer.tex);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, depth.data());
        size_t rays = 0, missed = 0, distant = 0;
        auto& city = r.scenes[0].urban;
        for (auto& group : city.blocks) {
            if (group.shape != Box)
                continue;
            for (int i = group.first; i < group.first + group.count; ++i) {
                auto& a = city.parts[i];
                if (a.mat < float(Masonry) || a.mat >= float(GravelRoof) || a.y.y < 4. || a.x.Dot(a.x) < 64.f ||
                    a.z.Dot(a.z) < 64.f)
                    continue;
                auto p = city.origin + V(a.center.x, a.center.y + .5 * a.y.y, a.center.z);
                auto q = p - r.shadowCentre;
                auto foot = q - r.townSun * (q.y / r.townSun.y);
                int x = int(std::floor((.5 + foot.x * r.streetScale) * layer.w));
                int z = int(std::floor((.5 - foot.z * r.streetScale) * layer.h));
                if (x < 0 || x >= layer.w || z < 0 || z >= layer.h || std::abs(q.y) > 366.)
                    continue;
                double h = (.5 - depth[z * layer.w + x] / 65535.) * 768.;
                if (h < q.y - .16 && ++missed <= 4)
                    log << "Missing caster " << x << " " << z << " height " << h << " expected " << q.y << "\n";
                ++rays;
                distant += flat(p, street.body.pos) > 448.;
            }
        }
        log << "Urban depth " << rays << " rays, " << distant << " beyond 448m, " << missed << " missed\n";
        require(rays > 400 && distant > 150 && missed * 100 < rays, "district sunrise projection");
        auto calls = r.stats.calls;
        r.shadeTown(city, street.body.pos + V{4., 0., 3.});
        require(r.stats.calls == calls, "reprojected stationary city");
        checkGL("city occlusion");
        log << "12 city sight comparisons, " << hidden << " occluded, " << clipped << " outside, " << removed
            << " fewer instances\n";
    }
    app.assets = base;
    {
        auto original=std::make_unique<Game>(g);
        auto ui=std::make_unique<Display>(app.ui);
        app.ui.title=app.ui.paused=false;
        {
            g=scene(1722);
            auto manual=app.sampleInput([](int key){return key==GLFW_KEY_LEFT_CONTROL?1.:0.;},0.);
            require(manual.handbrake && !manual.jump && RoadPilot::takeover(manual),"independent handbrake key");
            require(g.snowField.rubber && g.snowField.resident()>5,"physical slip marks");
            std::vector<unsigned char> stamped(size_t(width)*height*4), clean(stamped.size());
            auto view=[&](auto& pixels){
                r.begin();
                r.draw(g,width,height,nullptr,true);
                r.finish();
                glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                ++frames;
            };
            view(stamped);
            auto used=r.snowTransfers;
            view(stamped);
            require(r.snowTransfers==used,"idle marks should reuse the atlas");
            g.snowField.clear();
            view(clean);
            size_t dark=0, light=0;
            for(size_t j=0;j<stamped.size();j+=4) {
                int delta=int(clean[j+1])-int(stamped[j+1]);
                dark+=delta>4;
                light+=delta< -4;
            }
            log<<"Pavement tyre traces "<<dark<<" darker pixels, "<<light<<" brighter, zero idle uploads\n";
            require(dark>stamped.size()/4200 && light<dark/5,"road surface hides tyre marks");
            checkGL("rubber field");
        }
        {
            g=scene(1566);
            press(GLFW_KEY_COMMA);
            require(g.motion.signals.side()==-1 && g.motion.signals.lit(),"left stalk");
            press(GLFW_KEY_PERIOD);
            require(g.motion.signals.side()==1 && g.motion.signals.lit(),"right stalk");
            press(GLFW_KEY_SLASH);
            require(g.motion.signals.side()==2 && r.stats.lightSources>1, "hazard switch");
            press(GLFW_KEY_SLASH);
            require(!g.motion.signals.side(),"release hazards");
            std::vector<unsigned char> pixels(size_t(r.primary.w)*r.primary.h*4);
            GLfloat clear[4];
            glGetFloatv(GL_COLOR_CLEAR_VALUE,clear);
            auto measure=[&](double depth) {
                r.primary.bind();
                glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                glClearColor(0.,0.,0.,0.);
                glDepthMask(GL_TRUE);
                glClearDepth(depth);
                glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                auto calls=r.stats.calls;
                r.stats.lightSources=0;
                glDisable(GL_DEPTH_TEST);
                r.runningLights(g,View(g,width,height),0.);
                glReadPixels(0,0,r.primary.w,r.primary.h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                int hits=0;
                for (size_t i=0;i<pixels.size();i+=4)
                    hits+=pixels[i]>0||pixels[i+1]>0||pixels[i+2]>0;
                require(r.stats.calls==calls+1,"traffic bulbs failed to batch");
                return hits;
            };
            int open=measure(1.);
            int blocked=measure(.14);
            glClearDepth(1.);
            glClearColor(clear[0],clear[1],clear[2],clear[3]);
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            glViewport(0,0,width,height);
            checkGL("lamps");
            log<<"Traffic lights "<<r.stats.lightSources<<" emitters, one batch; "<<open
                <<" pixels exposed, "<<blocked<<" behind opaque depth\n";
            require(open>60 && !blocked,"road lamp occlusion");
        }
        {
            StreetTour tour;
            tour.select(matchPlace("Shanghai").at(0),27);
            tour.ride=StreetTour::Drive;
            tour.start(g);
            g.thirdPerson=true;
            auto oldQuality=r.stats.quality;
            bool stream=r.streamStreets;
            r.streamStreets=true;
            r.stats.quality=2;
            paint();
            auto& s=r.scenes[0];
            auto serial=s.urban.serial;
            require(!s.urban.canopy.empty(),"select a planted street for tier test");
            r.stats.quality=0;
            paint();
            require(s.urban.quality==2 && s.cityJob.valid() && s.urban.serial==serial,
                    "automatic tier stalled live roads");
            double deadline=glfwGetTime()+6.;
            while(s.urban.quality!=0 && glfwGetTime()<deadline) paint();
            log<<"Street tier "<<s.urban.quality<<" trees "<<s.urban.canopy.size()<<" pairs "<<s.canopySwap.pairs.size()<<"\n";
            require(s.urban.quality==0 && s.canopySwap.since>=0. && !s.canopySwap.pairs.empty(),
                    "tier did not publish a canopy handover");
            int meshesSeen=0,cardsSeen=0;
            for(int i=0;i<12;++i){
                s.canopySwap.since=glfwGetTime()-.034*i;
                paint();
                for(int k=0;k<=2;++k)meshesSeen+=int(r.grove.visible[k].size());
                cardsSeen+=int(r.grove.visible[4].size());
            }
            require(meshesSeen && cardsSeen,"tree representation did not reach renderer");
            s.canopySwap.since=glfwGetTime()-1.;
            paint();
            require(s.canopySwap.pairs.empty() && s.urban.quality==0,"residual outgoing trees");
            r.streamStreets=stream;
            r.stats.quality=oldQuality;
            log<<"Live road tier change "<<meshesSeen<<" mesh samples, "<<cardsSeen<<" canopy samples OK\n";
        }
        g=scene(1386);
        g.body={{6.,0.,.1},0.,0.};
        g.body.pos.y=g.floorAt(g.body.pos);
        require(g.print(Order{}),"assemble fourth surf item");
        g.body.pos.z+=4.;
        g.body.pos.y=g.floorAt(g.body.pos);
        require(g.print(Order{})&&ShoreRequest::dense(g),"assemble fifth surf item");
        auto waveTime=g.proper;
        auto landing=g.pad();
        auto drain=[&] {
            double until=glfwGetTime()+6.;
            do {
                paint();
                app.tideJob.poll(g,glfwGetTime());
                // Software GL can compile the ocean during paint(). Only
                // time out a job which is still waiting after the poll.
                require(!app.tideJob.running() || glfwGetTime()<until,"async surge timeout");
            } while (app.tideJob.running());
        };
        app.key(GLFW_KEY_Y);
        require(app.tideJob.waiting() && g.proper==waveTime,"background wave started");
        app.key(GLFW_KEY_ESCAPE);
        drain();
        require(!app.ui.paused && g.proper==waveTime && g.pad()==landing,"cancelled surge mutated scene");
        Control warp;
        warp.wait=true;
        app.advance({});
        waveTime=g.proper;
        app.advance(warp);
        require(app.tideJob.waiting() && g.proper==waveTime,"hold T defers dense runup");
        g.body.yaw=.714;
        drain();
        require(g.proper==waveTime+tick*3600. && flat(g.pad(),landing)>4. && g.body.yaw==.714,
                "publish background surge and preserve camera");
        log<<"Async shoreline, cancel / resume and camera OK\n";
#include "Garage.inl"
#include "Calibration.inl"
#include "Pick.inl"
#include "RoverPick.inl"
        g=scene(1635);
        paint();
        auto selected=app.focusMotor;
        require(selected && selected.unit.skin.key==g.traffic.key(3),"project live traffic");
        press(GLFW_KEY_F);
        require(g.roadSeat() && g.traffic.fleet.aboard && g.car.pos==selected.unit.pos &&
                g.roadSkin().paint()==selected.unit.skin.paint() && !g.traffic.available(3),"drive marked car");
        press(GLFW_KEY_J);
        require(app.ui.driver.moving()&&app.ui.road.laneCentre,"autopilot at moving handoff");
        for(int i=0;i<180;++i) app.advance({});
        Control input=app.sampleInput([](int k){return k==GLFW_KEY_W?1.:0.;},0.);
        app.advance(input);
        require(!app.ui.driver.engaged() && input.direct,"direct manual override");
        press(GLFW_KEY_G);
        require(!app.sampleInput([](int){return 0.;},0.).direct,"comfort controls");
        press(GLFW_KEY_C);
        require(g.mode==Mode::Foot && flat(g.body.pos,g.car.pos)<9.,"leave car on location");
        g=scene(1637);
        paint();
        require(app.focusMotor && app.focusMotor.unit.skin.key.source==MotorSource::Terminal,"select harbour coach");
        press(GLFW_KEY_F);
        require(g.roadSeat() && g.roadSkin().special(),"board terminal coach");
        press(GLFW_KEY_J);
        finishRoad();
        require(app.ui.driver.moving() && app.ui.road.active(), "terminal coach departure");
        auto gate = g.car.pos;
        for(int i=0;i<3600 && flat(g.car.pos,gate)<35.;++i) app.advance({});
        require(flat(g.car.pos,gate)>=35. && app.ui.driver.state!=RoadPilot::Departing, "coach joins traffic");
        paint();
        checkGL("coach departure");
        app.ui.driver.release();
        app.ui.road={};
        g=scene(1639);
        press(GLFW_KEY_J);
        finishRoad();
        require(app.ui.driver.moving() && !app.ui.road.departure.empty(), "plan reverse and merge");
        press(GLFW_KEY_J);
        require(!app.ui.driver.engaged(), "cancel manoeuvre");
        app.ui.road={};
        g=scene(1662);
        paint();
        require(app.focusMotor && app.focusMotor.unit.skin.bicycle(),"select visible city bicycle");
        press(GLFW_KEY_F);
        paint();
        require(g.cycling()&&g.roadSeat()&&r.scenes[0].cycle.active,"mount city bicycle");
        require(r.cycleRanges.front()>0 && r.cycleRanges.back()==r.meshCount[StreetCycle],"cycle LOD partitions");
        for(size_t i=1;i<r.cycleRanges.size();++i)
            require(r.cycleRanges[i]>r.cycleRanges[i-1],"missing cycle part");
        press(GLFW_KEY_J);
        finishRoad();
        require(app.ui.driver.moving() && !app.ui.road.departure.empty(),"lane plan for bicycle");
        V stand=g.car.pos;
        for(int i=0;i<3500 && flat(g.car.pos,stand)<30.;++i)app.advance({});
        require(flat(g.car.pos,stand)>=30.,"ride into street");
        app.advance(app.sampleInput([](int k){return k==GLFW_KEY_A?1.:0.;},0.));
        require(!app.ui.driver.engaged(),"rider overrides steering");
        press(GLFW_KEY_C);
        paint();
        require(g.mode==Mode::Foot && !r.scenes[0].cycle.active,"dismount cycle");
        checkGL("cycle rig");
        for (int cab = 1668; cab < 1672; ++cab) {
            g=scene(cab);
            g.velocity=18.;
            paint();
            auto& list=r.scenes[0].moving[Box];
            require(std::any_of(list.begin(),list.end(),[](const Instance& a) {
                return a.mat==SpeedCluster && std::abs(a.color.x-64.8f)<.001f;
            }),"missing utility speed cluster");
        }
        checkGL("cab instruments");
        log<<"Rideable street cycles: merge from rack, override, dismount OK\n";
        g=std::move(*original);
        app.ui=std::move(*ui);
        app.focusMotor={};app.inherited={};app.sourceMotor={};
        log<<"Transfer from rendered street and terminal, manual override and local exit OK\n";
    }
#include "Field.inl"
#include "MovingScan.inl"
#include "Spinning.inl"
#include "Quick.inl"
#include "Overland.inl"
    {
        auto previous=std::make_unique<Game>(g);
        auto before=std::make_unique<Display>(app.ui);
        for (auto exercise : {Exercise::Rover, Exercise::RedRover, Exercise::MarsRover}) {
            g=Game{};
            app.ui.title=app.ui.paused=app.ui.map=false;
            app.ui.trial=true;
            startExercise(g,exercise);
            auto origin=g.car.pos;
            auto target=origin+forward(g.car.yaw+.63)*138.;
            if (g.onRock()) {
                (g.onMars() ? g.marsSurvey : g.lunarSurvey) = -1.;
                press(GLFW_KEY_M);
                press(GLFW_KEY_J);
                require(app.ui.map&&!app.ui.scout.engaged(),"unmapped lunar route");
                press(GLFW_KEY_M);
                (g.onMars() ? g.marsSurvey : g.lunarSurvey) = scanTime;
            } else
                g.satellites[g.system] = scanTime;
            press(GLFW_KEY_M);
            if (!g.onRock())
                app.ui.alternate = true;
            auto goal = g.onRock() ? moonGeo(MoonGround(g.luna.anchor, g.luna.mars).normal(target.x, target.z))
                                   : g.mapGeo(target);
            auto& display=app.ui;
            display.zoom = g.onRock() ? 2.72 : .91;
            display.panX=display.panZ=0.;
            paint();
            double px,py;
            if (g.onRock()) {
                auto basis=moonTangent(moonNormal({display.angle,display.incline}));
                auto pos=basis.local(moonNormal(goal));
                px=display.canvasX*.5+pos.x*display.moonScale();
                py=display.canvasY*.5+pos.z*display.moonScale();
            } else {
                auto v=target-display.scoutPoint(g);
                px=(display.canvasX-318.)*.5+v.x*display.canvasY/display.globeSpan(g);
                py=display.canvasY*.513+v.z*display.canvasY/display.globeSpan(g);
            }
            int ww,hh;glfwGetWindowSize(w,&ww,&hh);
            app.mouse(px*ww/display.canvasX,py*hh/display.canvasY);
            app.click(GLFW_PRESS);
            app.click(GLFW_RELEASE);
            paint();
            require(display.scoutMap(g)&&flat(display.scoutPoint(g),target)<.001,"clicked rover waypoint inversion");
            clickAction(GLFW_KEY_J);
            require(!app.ui.map&&app.ui.scout.moving(),"rover route selected on map");
            for(int j=0;j<860 && flat(origin,g.car.pos)<4.;++j)app.advance({});
            require(flat(origin,g.car.pos)>3.9 && app.ui.scout.moving(),"rover starts automatically");
            press(GLFW_KEY_M);
            paint();
            press(GLFW_KEY_M);
            Control input;input.strafe=-.95;
            app.advance(input);
            require(!app.ui.scout.engaged(),"rover steering handoff");
        }
        g=std::move(*previous);
        app.ui=std::move(*before);
        log << "Terrain route selection on Moon, Mars and Red Plain charts, motion and driver takeover OK\n";
    }
    {
        auto previous=std::make_unique<Game>(g);
        auto before=std::make_unique<Display>(app.ui);
        g=scene(1564);
        auto& u=app.ui;
        u.title=u.paused=u.map=u.flatMap=u.alternate=false;
        u.road={};u.driver.release();u.scout.release();u.trial=true;
        press(GLFW_KEY_M);
        u.zoom=2.85;
        paint();
        int ww,hh;
        glfwGetWindowSize(w,&ww,&hh);
        auto mouseAt = [&](double x,double y){app.mouse(x*ww/u.canvasX,y*hh/u.canvasY);};
        auto pin = [&](double meters, double drag) {
            auto face=forward(g.car.yaw);
            double x=(u.canvasX-318.)*.5+face.x*meters*u.canvasY/u.globeSpan(g);
            double y=u.canvasY*.513+face.z*meters*u.canvasY/u.globeSpan(g);
            mouseAt(x,y);
            app.click(GLFW_PRESS);
            mouseAt(x+drag,y);
            app.click(GLFW_RELEASE);
        };
        pin(40.,19.);
        require(!u.road.active()&&!app.roadSearch.busy()&&u.pointAway,"drag must not start a route");
        u.resetView(g);u.zoom=2.85;
        paint();
        pin(1.,.1);
        finishRoad();
        press(GLFW_KEY_J);
        require(u.map&&u.streetPick&&!app.roadSearch.busy()&&!u.driver.queued,"rejected pin stays idle");
        press(GLFW_KEY_N);
        require(!u.streetPick&&!u.road.active(),"dismiss rejected stop");
        pin(28.,0.);
        pin(48.,0.);
        finishRoad();
        require(u.road.active()&&u.road.pinned&&!u.driver.engaged()&&
                flat(u.road.pin,g.car.pos+forward(g.car.yaw)*76.)<.02,"latest click becomes the selected stop");
        paint();
        clickAction(GLFW_KEY_J);
        require(!u.map&&u.driver.moving(),"start selected street");
        for(int k=0;k<198;k++)app.advance({});
        Control left;left.strafe=-.8;
        app.advance(left);
        require(!u.driver.engaged()&&u.road.active(),"steering takes over selected route");
        press(GLFW_KEY_M);
        press(GLFW_KEY_N);
        require(!u.road.active()&&!u.streetPick,"clear selected stop");
        press(GLFW_KEY_M);
        g=std::move(*previous);
        app.ui=std::move(*before);
        log<<"Click or drag, rejection, latest of two pins, street autopilot, steering and cancel OK\n";
    }
    app.ui.title = true;
    paint();
    {
        auto origin = g.body.pos;
        auto when = g.earth;
        clickAction(GLFW_KEY_R);
        require(app.ui.title && app.ui.roaming && app.preview, "roaming entry");
        int city = app.ui.tour.place;
        auto start = app.preview->body.pos;
        clickAction(GLFW_KEY_SPACE);
        require(app.ui.tour.place == city && app.preview->body.pos != start, "next street");
        press(GLFW_KEY_R);
        require(app.ui.tour.place != city, "random city");
        clickAction(GLFW_KEY_SLASH);
        for (char c : std::string("Shang"))
            app.character(c);
        press(GLFW_KEY_DOWN);
        require(app.ui.search && app.ui.tourChoice == 1, "tour keyboard results");
        press(GLFW_KEY_UP);
        clickAction(townResult);
        require(!app.ui.search && app.ui.tour.place == matchPlace("Shanghai").at(0), "choose Shanghai");
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        auto dragPreview = [&](bool enabled = true) {
            auto& p = *app.preview;
            auto before = p.observer();
            app.mouse(.48 * ww, .46 * hh);
            app.click(GLFW_PRESS);
            app.mouse(.615 * ww, .527 * hh);
            app.click(GLFW_RELEASE);
            require(!app.ui.drag, "drag remains active");
            auto after = p.observer();
            if (enabled) {
                require(app.repaintTour && std::abs(wrap(after.yaw - before.yaw) + .6021) < .0001 &&
                            std::abs(after.pitch - before.pitch - .18224) < .0001,
                        "preview turn");
            } else
                require(after.yaw == before.yaw && after.pitch == before.pitch, "search moved camera");
            paint();
            return after;
        };
        for (int i = 0; i < 8 && r.land.loading(); ++i)
            paint();
        require(app.stillTour(width, height) && !app.stillTour(width + 1, height),
                "frozen tour redraw or stale resize");
        auto plain = app.preview->observer();
        dragPreview();
        press(GLFW_KEY_HOME);
        require(app.preview->observer().yaw == plain.yaw && app.preview->observer().pitch == plain.pitch,
                "review reset");
        press(GLFW_KEY_F2);
        require(app.ui.hidden && app.ui.actions.empty(), "invisible buttons");
        auto walkView = dragPreview();
        press(GLFW_KEY_ESCAPE);
        require(!app.ui.hidden && app.tourOpen(), "exit photo view");
        press(GLFW_KEY_SLASH);
        dragPreview(false);
        press(GLFW_KEY_ESCAPE);
        auto selected = app.preview->body.pos;
        auto car = app.preview->car.pos;
        auto clock = app.preview->earth;
        clickAction(GLFW_KEY_2);
        require(app.preview->roadSeat() && app.preview->car.pos == car, "choose car");
        auto nose = app.preview->car.yaw;
        auto seat = dragPreview();
        require(app.preview->car.yaw == nose && app.preview->car.pos == car && app.preview->velocity == 0.,
                "preview changed driving state");
        press(GLFW_KEY_1);
        require(app.preview->observer().yaw == walkView.yaw && app.preview->observer().pitch == walkView.pitch,
                "lost walk angle");
        press(GLFW_KEY_2);
        require(app.preview->observer().yaw == seat.yaw && app.preview->observer().pitch == seat.pitch,
                "lost car angle");
        press(GLFW_KEY_RIGHT);
        auto flight = dragPreview();
        clickAction(GLFW_KEY_3);
        require(app.ui.tour.overhead && app.preview->drone.pitch < -.8 && app.preview->drone.pos == flight.pos,
                "intersection view");
        auto lower = dragPreview();
        press(GLFW_KEY_3);
        require(!app.ui.tour.overhead && app.preview->drone.yaw == flight.yaw &&
                    app.preview->drone.pitch == flight.pitch, "lost horizon");
        press(GLFW_KEY_3);
        require(app.preview->drone.yaw == lower.yaw && app.preview->drone.pitch == lower.pitch,
                "lost street view");
        press(GLFW_KEY_3);
        clickAction(GLFW_KEY_T);
        require(app.preview->drone.yaw == flight.yaw && app.preview->drone.pitch == flight.pitch &&
                    app.preview->quad.heading == flight.yaw && app.preview->quad.velocity == V{},
                "time change moved aircraft");
        require(app.preview->mode == Mode::Drone && app.preview->earth != clock &&
                    app.preview->body.pos == selected,
                "aerial preview / time");
        auto eye = app.preview->drone.pos;
        clickAction(GLFW_KEY_ENTER);
        require(!app.ui.title && app.ui.trial && !app.ui.roaming && g.mode == Mode::Drone &&
                    g.drone.pos == eye && g.body.pos == selected && !g.autoNav && g.drone.yaw == flight.yaw &&
                    g.drone.pitch == flight.pitch,
                "tour transfer");
        advance(3);
        require(std::abs(wrap(g.drone.yaw - flight.yaw)) < .002, "aircraft jumped on handover");
        press(GLFW_KEY_F6);
        require(app.preview->drone.yaw == flight.yaw && app.preview->drone.pitch == flight.pitch,
                "returned to another heading");
        require(app.ui.title && app.ui.roaming && !app.ui.trial && app.preview->drone.pos == eye &&
                    g.body.pos == origin && g.earth == when && !fs::exists(app.path),
                "tour isolation");
        press(GLFW_KEY_SLASH);
        app.character(U'上');
        app.character(U'海');
        press(GLFW_KEY_BACKSPACE);
        require(app.ui.query == "上", "tour UTF-8 edit");
        app.character(U'海');
        press(GLFW_KEY_ENTER);
        require(!app.ui.search && app.ui.tour.place == matchPlace("Shanghai").at(0), "tour search");
        clickAction(GLFW_KEY_1);
        clickAction(GLFW_KEY_P);
        auto park = app.ui.tour.park;
        const auto gate = app.preview->body.pos;
        require(park != V{} && flat(park, gate) < 50. && !cityObstacle(gate, .51), "no path at park entry");
        press(GLFW_KEY_3);
        require(app.ui.tour.overhead && app.preview->drone.pitch < -.9 &&
                    unit(park - app.preview->drone.pos).Dot(forward(app.preview->drone.yaw, app.preview->drone.pitch)) > .99999,
                "aerial park view");
        press(GLFW_KEY_1);
        clickAction(GLFW_KEY_ENTER);
        require(g.mode == Mode::Foot && g.body.pos == gate, "park placement");
        press(GLFW_KEY_F6);
        require(app.preview->body.pos == gate, "park return");
        press(GLFW_KEY_P);
        require(app.ui.tour.park != V{} && app.ui.tour.park != park, "repeated park");
        press(GLFW_KEY_SPACE);
        require(app.ui.tour.park == V{}, "park camera retained on street");
        // Plan while parked, replace a still-pending destination, then hand
        // the unmodified centreline to a manually controlled car.
        auto &journey=app.ui.journey;
        auto shanghai=app.ui.tour.place;
        clickAction(GLFW_KEY_TAB);
        require(app.ui.search && journey.choose && journey.nearby.size()==5 &&
                journey.nearby[0]==matchPlace("Suzhou").at(0), "nearby city list");
        press(GLFW_KEY_DOWN);
        require(app.ui.tourChoice==1,"nearby destination focus");
        press(GLFW_KEY_ESCAPE);
        require(!app.ui.search && app.ui.tour.place==shanghai && journey.target==-1,"dismiss trip picker");
        clickAction(GLFW_KEY_TAB);
        for (char c : std::string("Beijing"))
            app.character(c);
        app.key(GLFW_KEY_ENTER);
        require(journey.pending && app.roadSearch.busy(), "trip worker");
        app.key(GLFW_KEY_TAB);
        for (char c : std::string("Suzhou"))
            app.character(c);
        press(GLFW_KEY_ENTER);
        require(journey.pending && app.ui.tour.ride == StreetTour::Drive, "replace destination");
        app.key(GLFW_KEY_ENTER);
        require(app.ui.roaming && app.ui.title, "started with no route");
        finishRoad();
        paint();
        require(!journey.pending && journey.plan.active() && journey.chart.ready() &&
                journey.target==matchPlace("Suzhou").at(0) && app.ui.tour.place==shanghai,
                "tour plan after replacement");
        auto end=journey.plan.line.back();
        auto lengthKm=journey.plan.lengths.back()*.001;
        auto driver=app.preview->car.pos;
        require(flat(end,townSites()[journey.target].pos)<1780. && flat(driver,journey.plan.line.front())<9.,
                "trip endpoints");
        press(GLFW_KEY_T);
        require(journey.plan.active() && app.preview->car.pos==driver, "clock changed trip");
        clickAction(GLFW_KEY_ENTER);
        require(g.roadSeat() && g.car.pos==driver && !g.autoNav && app.ui.road.active() &&
                app.ui.road.line.back()==end && app.ui.road.lengths.back()*.001==lengthKm,"road handover");
        press(GLFW_KEY_M);
        press(GLFW_KEY_F);
        require(app.ui.map && app.ui.road.active() && !app.ui.driver.engaged(),"display tour route");
        clickAction(GLFW_KEY_J);
        require(!app.ui.map && app.ui.driver.moving(),"map drive action");
        advance(408);
        require(flat(g.car.pos,driver)>1. && app.ui.driver.moving(),"automatic road movement");
        Control brakeNow; brakeNow.jump=true;
        advance(1,brakeNow);
        require(!app.ui.driver.engaged() && g.motion.pedalBrake && app.ui.road.active(),"pedal takeover");
        press(GLFW_KEY_J);
        require(app.ui.driver.engaged(),"road resume");
        press(GLFW_KEY_J);
        require(!app.ui.driver.engaged(),"road release");
        log<<"Road pilot via map, traction, brake takeover and resume OK\n";
        press(GLFW_KEY_N);
        require(!app.ui.road.active(),"cancel selected tour route");
        press(GLFW_KEY_F6);
        finishRoad();
        paint();
        require(!app.ui.road.active() && journey.plan.active() && journey.plan.line.back()==end &&
                app.preview->car.pos==driver && g.body.pos==origin && g.earth==when && !fs::exists(app.path),
                "route isolated from campaign");
        clickAction(GLFW_KEY_J);
        require(!app.ui.title && app.ui.driver.moving() && g.roadSeat(),"tour assisted departure");
        Control fastRoad;
        fastRoad.wait=true;
        double fastStart=g.earth;
        advance(2,fastRoad);
        require(std::abs((g.earth-fastStart)-12*tick)<1.e-6,"assisted road time");
        fastRoad.strafe=-1.;
        advance(1,fastRoad);
        require(!app.ui.driver.engaged() && std::abs((g.earth-fastStart)-13*tick)<1.e-6,
                "instant manual override at normal speed");
        press(GLFW_KEY_F6);
        finishRoad();
        paint();
        clickAction(GLFW_KEY_BACKSPACE);
        require(app.ui.roaming && journey.target<0 && !journey.chart.ready() && !journey.plan.active(),
                "clear drive");
        press(GLFW_KEY_TAB);
        clickAction(townResult);
        require(journey.pending,"nearest destination");
        press(GLFW_KEY_SPACE);
        require(!journey.pending && journey.target<0 && !app.roadSearch.busy(),"stale planned departure");
        log << "City-to-city driver, replanning and map handover at " << lengthKm << " km OK\n";
        clickAction(GLFW_KEY_ESCAPE);
        require(!app.ui.roaming && !app.preview && app.ui.title && app.ui.titleItem == 3, "tour exit");
        log << "City tour, name search, drag on 3 platforms, idle, handover and return OK\n";
    }
    clickAction(GLFW_KEY_TAB);
    require(app.ui.practiceOpen && app.ui.title, "open practice");
#include "Browser.inl"
    for (int group = 0; group < exerciseGroups; group++) {
        clickAction(practiceGroup + group);
        for (int j = 0; j < exercisesPerGroup; j++) {
            int which = group * exercisesPerGroup + j;
            clickAction(practicePick + which);
            require(app.ui.trial && !app.ui.title && app.runningExercise == which && !g.autoNav,
                    "launch exercise");
            advance(3);
#include "Drill.inl"
#include "Mars.inl"
#include "Yard.inl"
#include "Rain.inl"
            if (avenueDrive(Exercise(which))) {
                auto& u = app.ui;
                finishRoad();
                require(u.road.active() && !u.driver.engaged() && g.velocity == 0. &&
                        !u.road.cue(g.car.pos, forward(g.car.yaw)).reverse,
                        "avenue manual start with forward directions");
                press(GLFW_KEY_M);
                u.zoom = 2.85;
                require(u.map && u.layer(g) == 0 && u.globeSpan(g) < 330., "street view from vehicle");
                clickAction(GLFW_KEY_J);
                require(!u.map && u.driver.moving(), "avenue drive action");
                advance(324);
#include "Wing.inl"
                Control take;
                take.strafe = .3;
                advance(1, take);
                require(!u.driver.engaged() && u.road.active(), "avenue steering takeover");
            }
            if (which == int(Exercise::Boulevard)) {
                auto& u = app.ui;
                press(GLFW_KEY_N);
                finishRoad();
                require(u.road.active() && !g.autoNav && g.velocity == 0., "manual directions to next town");
                auto earlier = u.road.line.back();
                press(GLFW_KEY_M);
                require(u.map && u.layer(g) == 0 && u.globeSpan(g) < 13700., "road map at driving scale");
                // Pan the town into view even on a narrow 4:3 window.
                auto goal = g.mapGeo((g.car.pos + district(1, -1).p) * .5);
                u.pointAway = true;
                u.angle = goal.lon;
                u.incline = goal.lat;
                for (int i = 0; i < 2; ++i) {
                    if (hud.chartJob.valid())
                        hud.chartJob.wait();
                    paint();
                }
                int pick = -1;
                for (int k = 0; k < int(u.roadPins.size()); ++k)
                    if (flat(u.roadPins[k], district(1, -1).p) < .1)
                        pick = k;
                if (pick < 0)
                    log << "Map range " << u.globeSpan(g) << " m, pins " << u.roadPins.size() << " towns "
                        << hud.streets.areas.size() << "\n";
                require(pick >= 0, "linked town pin");
                clickAction(townPin + pick);
                finishRoad();
                require(u.road.active() && u.road.lengths.back() > 4900. &&
                            flat(earlier, u.road.line.back()) > 300.,
                        "choose another town");
                require(u.cancelRoad(g.mapPoint(u.destination(g)), g.active().pos), "reframe whole route");
                clickAction(GLFW_KEY_N);
                require(!u.road.active(), "clear route on map");
                press(GLFW_KEY_HOME);
                press(GLFW_KEY_N);
                finishRoad();
                require(u.road.active(), "restart on road map");
                press(GLFW_KEY_M);
                require(!u.map && u.road.active() && !g.autoNav, "live route with driver in control");
            }
            if (which == int(Exercise::PortRoad)) {
                auto& u = app.ui;
                auto dock =
                    std::find_if(berths().begin(), berths().end(), [](auto& b) { return b.port == 952; });
                require(dock != berths().end(), "Shanghai terminal");
                press(GLFW_KEY_M);
                u.zoom = 2.66;
                paint();
                int pick = -1;
                for (int k = 0; k < int(u.roadPins.size()); ++k)
                    if (flat(u.roadPins[k], dock->start) < .08)
                        pick = k;
                require(pick >= 0, "harbour pin");
                clickAction(townPin + pick);
                finishRoad();
                require(u.road.active() && flat(u.road.line.back(), dock->start) < .2 &&
                            u.road.lengths.back() < 150.,
                        "short driveway rather than a town detour");
                press(GLFW_KEY_M);
                require(!u.map && !g.autoNav && g.velocity == 0., "player owns port steering");
            }
            if (which >= int(Exercise::Lakes) && which <= int(Exercise::Country)) {
                auto& u = app.ui;
                finishRoad();
                require(u.road.active() && !g.autoNav && g.velocity < .1, "manual journey start");
                require(!u.road.cue(g.car.pos, forward(g.car.yaw)).reverse, "forward route");
                press(GLFW_KEY_M);
                press(GLFW_KEY_F);
                require(u.map && u.pointAway && u.road.active() && u.layer(g) == 0, "road overview");
                press(GLFW_KEY_M);
                press(GLFW_KEY_N);
                require(!u.map && !u.road.active(), "stop directions in the car");
            }
            if (which == int(Exercise::Drive)) {
                int previous = g.coach;
                press(GLFW_KEY_RIGHT_BRACKET);
                require(g.coach == (previous + 1) % Game::coachCount, "parked car selection");
                press(GLFW_KEY_TAB);
                require(!g.thirdPerson, "cockpit view");
                g.velocity = 4.;
                press(GLFW_KEY_LEFT_BRACKET);
                require(g.coach == (previous + 1) % Game::coachCount, "in motion lock");
                g.velocity = 0.;
                press(GLFW_KEY_LEFT_BRACKET);
                require(g.coach == previous, "vehicle restored");
                // One GPU press per changed shell. Read back only in
                // verification, never during normal steering or a crash.
                require(!r.press.generations && !r.press.bytes, "press allocated on an intact car");
                g.panels[g.coach].strike(20., 0., 1., 0., 1.);
                paint();
                const auto& pressMesh = r.press;
                require(pressMesh.type == Apex && pressMesh.bytes < 700000 &&
                        pressMesh.generations == 1, "initial crush allocation");
                {
                    struct Record {
                        float p[3];
                        int8_t n[4];
                        uint8_t tint[4];
                    };
                    static_assert(sizeof(Record) == Render::Press::stride);
                    int changed = 0, untouched = 0;
                    double travel = 0.;
                    for (int i = 0; i < 2; ++i) {
                        auto k = i == 0 ? Apex : ApexGlass;
                        auto n = r.vertexCount[k - firstVehicle];
                        std::vector<Record> baked(n);
                        std::vector<int16_t> original(n * 10);
                        glBindBuffer(GL_ARRAY_BUFFER, pressMesh.buffer[i]);
                        glGetBufferSubData(GL_ARRAY_BUFFER, 0, n * sizeof(Record), baked.data());
                        glBindBuffer(GL_ARRAY_BUFFER, r.mesh[k]);
                        glGetBufferSubData(GL_ARRAY_BUFFER, 0, n * sizeof(Record), original.data());
                        auto span = stock(k).span;
                        for (int j = 0; j < n; ++j) {
                            auto& a = baked[j];
                            auto* src = &original[10 * j];
                            V delta{(a.p[0] - src[0] / 32767.) * span.x * .5,
                                    (a.p[1] - src[1] / 32767.) * span.y * .5,
                                    (a.p[2] - src[2] / 32767.) * span.z * .5};
                            double d = length(delta);
                            require(std::isfinite(d) && d < .49, "panel escaped the car");
                            if (src[2] > 0) {
                                require(d < .0002, "rear changed on frontal strike");
                                ++untouched;
                            }
                            if (d > .004)
                                ++changed;
                            travel = std::max(travel, d);
                            V normal{a.n[0] / 127., a.n[1] / 127., a.n[2] / 127.};
                            require(std::abs(length(normal) - 1.) < .024, "bad pressed normal");
                        }
                    }
                    require(changed > 650 && untouched > 1500 && travel > .23, "missing dent");
                    log << "Vehicle panels " << changed << " displaced, " << untouched
                        << " rear samples stable, maximum " << travel << " m, " << pressMesh.bytes
                        << " bytes on GPU\n";
                }
                paint();
                require(pressMesh.generations == 1, "damage recalculated at idle");
                for (int k = 1; k < Game::coachCount; ++k) {
                    press(GLFW_KEY_RIGHT_BRACKET);
                    require(!g.panels[k].peak(), "dents transferred to next shell");
                    g.panels[k].strike(14., -1., 0., -1., 0.);
                    paint();
                    require(pressMesh.generations == unsigned(k + 1) && pressMesh.bytes < 700000,
                            "wrong shell updated");
                    press(GLFW_KEY_BACKSPACE);
                    require(!g.panels[k].peak(), "repair action");
                }
                press(GLFW_KEY_RIGHT_BRACKET);
                paint();
                require(g.coach == previous && g.panels[g.coach].peak() &&
                        pressMesh.type == Apex, "return to damaged body");
                press(GLFW_KEY_BACKSPACE);
                paint();
                require(!g.panels[g.coach].peak() && r.scenes[0].bent[0].shape < 0 && !pressMesh.bytes,
                        "return to unmodified mesh");
                {
                    auto previousVehicle=std::make_unique<Game>(g);
                    int active=0;
                    size_t peak=0;
                    const Shape shells[]={LowFloorBus,DonorEV,EarthMover,FlatTruck};
                    for(int k=0;k<4;++k) {
                        g=scene(1673+k);
                        paint();
                        auto& pts=r.scenes[0].bent;
                        require(pts[0].shape==shells[k]&&pts[1].shape==-1&&
                                pts[0].at<r.scenes[0].moving[shells[k]].size()&&r.press.type==shells[k]&&
                                r.press.bytes==r.vertexCount[shells[k]-firstVehicle]*Render::Press::stride,
                                "utility body did not use one mesh");
                        auto before=r.press.generations;
                        paint();
                        require(r.press.generations==before,"utility press repeated");
                        peak=std::max(peak,r.press.bytes);
                        ++active;
                    }
                    g=scene(1625);
                    paint();
                    require(r.scenes[0].nearbyCount==1&&r.nearbyPress[0].bytes&&
                            !r.nearbyPress[1].bytes,"both traffic shells on contact");
                    auto& fleet=g.traffic.fleet;
                    for(int i=0;i<5;++i){
                        auto p=g.car.pos+V{double(6+i*4),0.,0.};
                        ParkedMotor parked;
                        parked.car=bayMotor(p,0.,{0.,1.,0.},0);
                        parked.damage.strike(10.+i,0.,1.,0.,1.);
                        fleet.rest.push_back(parked);
                    }
                    paint();
                    size_t bytes=r.press.bytes+r.nearbyPress[0].bytes+r.nearbyPress[1].bytes;
                    require(r.scenes[0].nearbyCount==2&&r.nearbyPress[1].bytes&&bytes<=3*700000,
                            "bounded nearby shell buffers");
                    unsigned before=r.nearbyPress[0].generations+r.nearbyPress[1].generations;
                    paint();
                    require(before==r.nearbyPress[0].generations+r.nearbyPress[1].generations,"repeated nearby press");
                    g=std::move(*previousVehicle);
                    paint();
                    require(!r.nearbyPress[0].bytes&&!r.nearbyPress[1].bytes&&!r.press.bytes,"release press buffers");
                    checkGL("transferred panels");
                    log<<"Pressed "<<active<<" utility shells max "<<peak<<" B, mixed crash "<<bytes<<" B, idle reuse OK\n";
                }
#include "Axles.inl"
#include "Gauges.inl"
#include "Mirrors.inl"
#include "ParkingCamera.inl"
#include "RoadGlass.inl"
#include "Pace.inl"
#include "Passing.inl"
#include "Wipers.inl"
#include "Proximity.inl"
#include "Contact.inl"
#include "Headlights.inl"
#include "Summit.inl"
                auto& u = app.ui;
                press(GLFW_KEY_M);
                press(GLFW_KEY_SLASH);
                for (char c : std::string("Nanjing"))
                    app.character(c);
                press(GLFW_KEY_ENTER);
                press(GLFW_KEY_N);
                finishRoad();
                require(u.map && u.road.active() && u.road.lengths.back() > 250000. &&
                            u.globeSpan(g) > 17800. && !g.autoNav && g.velocity == 0.,
                        "fit the cross-country route from a city search");
                paint();
                press(GLFW_KEY_N);
                require(!u.road.active() && !app.roadSearch.busy(), "end route on the fitted map");
                press(GLFW_KEY_M);
            }
            press(GLFW_KEY_F6);
            require(!app.ui.road.active() && app.ui.title && app.ui.practiceOpen && app.ui.exercise == which &&
                        !app.ui.trial && !app.ui.drill.active() && !fs::exists(app.path) && g.earth == 0.,
                    "restore practice");
        }
    }
    for (int i = 1; i < exerciseGroups - 1; ++i)
        press(GLFW_KEY_LEFT);
    press(GLFW_KEY_DOWN);
    require(app.ui.exercise == int(Exercise::Orbit), "keyboard activity selection");
    press(GLFW_KEY_ENTER);
    require(g.phase == Phase::Space && app.ui.trial, "launch from keyboard");
    press(GLFW_KEY_F6);
    clickAction(GLFW_KEY_ESCAPE);
    require(app.ui.title && !app.ui.practiceOpen && !app.preview, "return from exercise");
    log << "All manual activities, preview, mouse and keyboard, save isolation OK\n";
    press(GLFW_KEY_UP);
    press(GLFW_KEY_ENTER);
    require(!app.ui.title && app.ui.trial && g.stage == 5 && g.mode == Mode::Foot && g.returned,
            "keyboard free exploration");
    {
        auto& s = app.ui.stick;
        PadFrame pad;
        pad.size = 6;
        pad.mapped = true;
        pad.axes[4] = pad.axes[5] = -1.;
        s.enabled = true;
        auto button = [&](int k) {
            pad.buttons = k < 0 ? 0 : 1u << k;
            s.sample(pad);
            app.stickKeys(tick);
        };
        button(-1);
        button(Stick::North);
        require(g.mode == Mode::Drone && !s.ready, "Launch drone manually via D-pad");
        button(-1);
        button(Stick::RB);
        require(g.quad.fpv && !g.thirdPerson, "FPV pad camera");
        button(-1);
        button(Stick::North);
        require(g.quad.uptilt == 25, "Steer camera");
        press(GLFW_KEY_F);
        require(!g.quad.fpv, "Return to observation camera");
        button(-1);
        button(Stick::X);
        require(g.quad.mode == Quad::Angle, "Select angle");
        button(Stick::X);
        require(g.quad.mode == Quad::Angle, "Hold without repeating");
        button(-1);
        button(Stick::A);
        require(g.quad.mode == Quad::Height, "Button recovery");
        button(-1);
        button(Stick::B);
        require(g.mode == Mode::Foot, "Recover drone");
        button(-1);
        button(Stick::Start);
        require(app.ui.paused, "Controller pause");
        button(-1);
        button(Stick::Start);
        require(!app.ui.paused, "Controller resume");
        s.disconnect();
        log << "Pad: drone, mode, recovery and pause edges OK\n";
    }
    {
        auto site = harbourLot(0);
        press(GLFW_KEY_V);
        g.drone.pos = site.centre + V(0., site.size.y + 1.8 + g.quad.spec().skids, 0.);
        g.quad.start(g.drone);
        g.droneCharge = 50.;
        press(GLFW_KEY_G);
        advance(120);
        require(g.chargingQuad() && g.droneCharge > 54., "touch down and idle on the roof charger");
        const bool chase = g.thirdPerson;
        if (!chase)
            press(GLFW_KEY_TAB);
        for (auto model : {Quad::Micro, Quad::Survey, Quad::X2}) {
            press(GLFW_KEY_RIGHT_BRACKET);
            require(g.quad.type == model && g.quad.stopped && g.chargingQuad(), "change parked platform");
            require(View(g, width, height).exterior, "chase camera uses model scale");
        }
        if (!chase)
            press(GLFW_KEY_TAB);
        press(GLFW_KEY_G);
        Control in;
        in.lift = 1.;
        advance(135, in);
        require(!g.quad.stopped && g.drone.pos.y > site.size.y + 4., "lift off on collective");
        press(GLFW_KEY_M);
        require(app.ui.map && app.ui.scoutMap(g),"roof chart");
        app.ui.slideChart(g,-.24,.13);
        paint();
        V waypoint=app.ui.scoutPoint(g);
        clickAction(GLFW_KEY_J);
        require(!app.ui.map && app.ui.scout.moving() && flat(waypoint,app.ui.scout.target)<.01,"airborne map point");
        advance(320);
        require(app.ui.scout.current(g) && g.quad.mode==Quad::Height,"altitude servo");
        advance(1,in);
        require(!app.ui.scout.engaged(),"take over collective");
        log<<"Quad map, climb and manual handoff OK\n";
        g.drone.pos = nodes[1].pos + V(0., 1.75, 0.);
        g.quad.start(g.drone);
        g.taken &= ~(1u << 1);
        press(GLFW_KEY_E);
        require(!(g.taken & 2), "yaw must not dismantle");
        press(GLFW_KEY_K);
        require((g.taken & 2) != 0, "dedicated pickup");
        g.drone.pos = nodes[14].centre() + V(-.25, 1.53, .15);
        g.quad.start(g.drone);
        g.taken &= ~(1u << 14);
        press(GLFW_KEY_I);
        require(app.ui.printer.active && app.ui.printer.subject == scanDonor - 14, "remote roof inventory");
        press(GLFW_KEY_TAB);
        press(GLFW_KEY_ENTER);
        press(GLFW_KEY_2);
        require(app.ui.printer.subject == scanDonor - 14 && !(g.taken & (1u << 14)),
                "scan without printing or reclaiming");
        clickAction(GLFW_KEY_X);
        require(!app.ui.printer.active && g.mode == Mode::Drone && (g.taken & (1u << 14)),
                "remote roof salvage");
        press(GLFW_KEY_I);
        require(!app.ui.printer.active, "cannot reclaim twice");
        log << "Drone inventory, no remote fabrication and roof salvage OK\n";
        press(GLFW_KEY_V);
        log << "Rooftop charging, manual lift, independent yaw and pickup OK\n";
    }
    {
        auto earlier = g;
        g = Game{};
        g.stage = 5;
        Control in;
        in.move = 1.;
        g.body.yaw = pi;
        advance(457, in);
        g.body.yaw = -pi * .5;
        advance(769, in);
        require(ShuttleBoat::atPier(g.body.pos) && g.interact().type == Target::Ferry, "walk to gangway");
        press(GLFW_KEY_E);
        require(g.ferries().ships[0].aboard(g.body.pos), "walk onto moving vessel");
        press(GLFW_KEY_E);
        require(ShuttleBoat::atPier(g.body.pos), "return to gangway");
        press(GLFW_KEY_E);
        auto time = g.earth;
        auto start = g.body.pos;
        in = {};
        in.wait = true;
        advance(360, in);
        require(g.ferries().ships[0].aboard(g.body.pos) && std::abs(g.earth - time - 18.) < .002 &&
                    flat(start, g.body.pos) > 29.,
                "6x ferry clock");
        press(GLFW_KEY_E);
        advance(103);
        require(g.swim.wet > .45 && g.mode == Mode::Foot, "leave ferry in water");
        log << "Walk from spawn to ferry, board, fast travel and disembark OK\n";
        g = std::move(earlier);
    }
    press(GLFW_KEY_P);
    require(g.alpine, "free exploration ski start");
    press(GLFW_KEY_F6);
    require(app.ui.title && !app.ui.trial && !fs::exists(app.path), "free exploration isolation");
    press(GLFW_KEY_L);
    require(g.landingMoon() && !g.flight.valid && g.luna.program == Lander::Hand && !g.luna.throttle &&
                app.ui.trial && g.tracking(),
            "Lunar manual start");
    press(GLFW_KEY_F1);
    require(app.ui.guide == 6 && app.ui.paused, "Lunar training page");
    press(GLFW_KEY_RIGHT);
    require(app.ui.guide == 7, "Gamepad settings");
    {
        auto& s = app.ui.stick;
        clickAction(settingPad + 2);
        require(s.dead == 11, "Raise stick deadzone");
        PadFrame pad;
        pad.size = 6;
        pad.mapped = true;
        pad.axes[4] = pad.axes[5] = -1.;
        s.sample(pad);
        clickAction(settingPad);
        require(s.enabled && !s.ready, "Opt in");
        clickAction(flipPad);
        require(s.axis[0].sign == 1, "Reverse power");
        clickAction(bindPad + 1);
        require(s.learn == 1, "Listening");
        pad.axes[3] = -.8;
        s.sample(pad);
        require(s.axis[1].source == 3 && s.axis[1].sign == -1 && s.learn < 0, "Learn channel");
        clickAction(settingPad + 6);
        require(!s.enabled && s.dead == 10, "Restore settings");
        s.disconnect();
    }
    press(GLFW_KEY_RIGHT);
    require(app.ui.guide == 0, "Guide wrap");
    press(GLFW_KEY_ESCAPE);
    press(GLFW_KEY_2);
    require(fabs(g.luna.radar.clearance - 400.) < .01 && g.luna.program == Lander::Hand, "400 m practice");
    press(GLFW_KEY_3);
    require(fabs(g.luna.radar.clearance - 25.) < .01 && g.luna.program == Lander::Hand, "25 m practice");
    press(GLFW_KEY_TAB);
    require(g.atPanel(), "Moon interactive console");
    clickAction(thrustKey + 4);
    require(g.luna.throttle == 1., "Set lunar throttle");
    clickAction(engineCut);
    require(g.luna.throttle == 0., "Close lunar throttle");
    clickAction(moonTrim);
    require(fabs(g.luna.throttle * g.flight.thrust(g.boost) / g.flight.mass() - g.luna.radar.gravity) < .000001,
            "Gravity trim");
    clickAction(GLFW_KEY_F);
    require(g.luna.program == Lander::Guide, "Lander autopilot switch");
    clickAction(moonHand);
    require(g.luna.program == Lander::Hand, "Lander manual switch");
    clickAction(GLFW_KEY_TAB);
    advance(2600);
    require(g.luna.landed && g.luna.lastImpact < 2.7 && g.luna.lastImpact > 0., "Hand practice touchdown");
    press(GLFW_KEY_1);
    press(GLFW_KEY_V);
    require(!g.tracking(), "Lunar crew station");
    press(GLFW_KEY_B);
    require(!g.moonBeacon, "Worklight toggle");
    press(GLFW_KEY_B);
    press(GLFW_KEY_V);
    press(GLFW_KEY_G);
    require(g.luna.program == Lander::Retrograde && g.luna.throttle == 0., "Lunar retro lock");
    press(GLFW_KEY_L);
    require(g.flight.lunar && g.phase == Phase::Space, "Lunar abort with orbital energy");
    press(GLFW_KEY_L);
    require(g.landingMoon(), "Lunar descent selected from orbit");
    press(GLFW_KEY_M);
    require(app.ui.map && app.ui.layer(g) == 10 && g.lunarSurvey < 0. && !g.mapped(),
            "Independent Moon survey");
    clickAction(GLFW_KEY_H);
    advance(540);
    require(g.lunarSurvey > 4. && !g.mapped(), "Lunar tiles revealing");
    app.ui.zoomChart(g, 8.);
    app.ui.slideChart(g, .02, .04);
    paint();
    advance(1640);
    require(g.mapped(), "LOLA coverage");
    press(GLFW_KEY_HOME);
    press(GLFW_KEY_M);
    press(GLFW_KEY_F);
    {
        Control time;
        time.wait = true;
        for (int i = 0; i < 16000 && g.landingMoon() && !g.luna.crash; i++) {
            app.advance(time);
            if (i % 60 == 0)
                paint();
        }
        require(g.luna.landed && g.mode == Mode::Foot && g.luna.lastImpact < 1. && g.site() == 4,
                "Crew landed");
        press(GLFW_KEY_K);
        require(g.flight.cargo > 3.1, "Sample stowed");
        press(GLFW_KEY_TAB);
        press(GLFW_KEY_C);
        require(g.mode == Mode::Car && g.following(), "Moon buggy");
        Control power;
        power.move = 1.;
        advance(195, power);
        power.move = 0.;
        power.jump = true;
        advance(580, power);
        press(GLFW_KEY_C);
        require(g.mode == Mode::Foot, "Parked buggy");
        press(GLFW_KEY_M);
        app.ui.zoomChart(g, 23.);
        paint();
        press(GLFW_KEY_M);
        press(GLFW_KEY_R);
        press(GLFW_KEY_E);
        require(g.landingMoon() && g.luna.seated, "Entered vehicle");
        press(GLFW_KEY_R);
        require(g.luna.landed && g.mode == Mode::Foot && flat(g.car.pos, {}) < 10.,
                "Disembark after stowing rover");
        press(GLFW_KEY_E);
        press(GLFW_KEY_F);
        for (int i = 0; i < 14000 && g.landingMoon() && !g.luna.crash; i++) {
            app.advance(time);
            if (i % 60 == 0)
                paint();
        }
        require(g.flight.lunar && g.phase == Phase::Space && elements(g.orbitState(), lunarMu).low > 1787.,
                "Lunar return to orbit");
    }
    press(GLFW_KEY_F6);
    require(app.ui.title && !app.ui.trial && !fs::exists(app.path) && !r.moonMesh.height,
            "Lunar trial released");
    {
        // Exercise a complete out-and-back with exactly the menu defaults
        // and public inputs. No pose, date, velocity or inventory writes.
        press(GLFW_KEY_F7);
        press(GLFW_KEY_U);
        for (int slot = 0; slot < 3; ++slot) {
            clickAction(shipSlot + slot);
            clickAction(shipVariant + (slot == 2 ? 2 : 1));
        }
        clickAction(GLFW_KEY_ENTER);
        require(!app.menu() && g.flight.propellant == 13700. && g.flight.kit.pick[1] == 1, "Departure loadout");
        Control warp;
        warp.wait = true;
        auto mission = [&](auto predicate, bool fast) {
            for (int i = 0; i < 100000 && predicate(); ++i) {
                app.advance(fast ? warp : Control{});
                if (i % 271 == 0)
                    paint();
            }
            paint();
        };
        press(GLFW_KEY_F);
        press(GLFW_KEY_SPACE);
        mission([&] { return g.powered(); }, true);
        require(g.phase == Phase::Space, "Departure orbit");
        auto burn = [&](int choice) {
            press(GLFW_KEY_O);
            clickAction(choice);
            clickAction(GLFW_KEY_ENTER);
            require(!app.menu() && g.flight.plan.armed, "Confirmed lunar flight leg");
        };
        burn(GLFW_KEY_5);
        mission([&] { return !g.flight.lunar && g.phase == Phase::Space; }, false);
        require(g.flight.lunar, "Lunar approach");
        burn(GLFW_KEY_5);
        mission([&] { return g.flight.plan.armed; }, false);
        double peri = elements(g.orbitState(), lunarMu).low - seleneM * .001;
        log << "Lunar sortie: parking " << peri << " km, reserve " << g.flight.budget(g.boost) << " m/s\n";
        press(GLFW_KEY_L);
        require(g.landingMoon() && !app.ui.lunarPractice, "Physical descent only");
        press(GLFW_KEY_F);
        mission([&] { return g.landingMoon() && !g.luna.crash; }, true);
        require(g.luna.landed, "Lunar flight surface");
        log << "Lunar touchdown " << g.luna.lastImpact << " m/s, slope " << g.luna.radar.grade * 180. / pi
            << " deg, reserve " << g.flight.budget(g.boost) << " m/s\n";
        press(GLFW_KEY_K);
        require(g.flight.cargo >= 3.2, "Scientific load");
        press(GLFW_KEY_E);
        press(GLFW_KEY_F);
        mission([&] { return g.landingMoon() && !g.luna.crash; }, true);
        require(g.flight.lunar && g.phase == Phase::Space, "Physical ascent");
        burn(GLFW_KEY_6);
        mission([&] { return g.phase == Phase::Space; }, false);
        require(g.entering(), "Sortie reaches Earth");
        mission([&] { return g.entering(); }, true);
        require(g.phase == Phase::Ground && g.outpost() && g.flight.propellant > 0., "Recovered on Earth");
        log << "Lunar sortie return " << g.descent.peakLoad << " g, remaining " << g.flight.propellant
            << " kg\n";
        press(GLFW_KEY_F6);
    }
    press(GLFW_KEY_F7);
    g.dock();
    press(GLFW_KEY_M);
    press(GLFW_KEY_PAGE_DOWN);
    paint();
    clickAction(GLFW_KEY_L);
    require(!app.ui.map&&g.outpost()&&g.launch.rangeId==2&&flat(g.pad(),spaceport(2).deck)<54.,"chart to pontoon");
    advance(12);
    press(GLFW_KEY_G);
    require(g.powered()&&!g.launch.guided&&g.launch.rangeId==2,"local manual stack");
    press(GLFW_KEY_F6);
    press(GLFW_KEY_F7);
    require(g.powered() && g.tracking() && !g.launch.running && app.ui.trial, "open staged launch");
    {
        auto t=g.earth;
        auto deck=g.launch.port().deck;
        clickAction(GLFW_KEY_PAGE_DOWN);
        require(g.launch.rangeId==2&&g.earth>t&&length(g.ship.pos-deck)>10000.&&!g.launch.running,
                "move stack from the pad control");
        press(GLFW_KEY_PAGE_UP);
        require(g.launch.rangeId==1&&length(g.ship.pos-deck)<.001,"select range with keyboard");
        paint();
    }
    {
        // Run a complete pad interaction on the actual HUD with mouse input.
        // All positions stay in logical canvas units at every window aspect.
        auto& d = app.ui;
        auto& l = g.launch;
        auto& a = l.axes;
        require(app.pointer() && app.flightPointer() && !app.menu(), "live exterior mouse");
        int ww = 0, hh = 0;
        glfwGetWindowSize(w, &ww, &hh);
        auto mouseAt = [&](double x, double y) { app.mouse(x * ww / d.canvasX, y * hh / d.canvasY); };
        auto leverAt = [&](double frac) {
            double angle = (frac - .5) * 2.04;
            mouseAt(d.canvasX * .5 - 105. * cos(angle), d.canvasY - 122. - 105. * sin(angle));
        };
        double initialPan = g.panShip;
        mouseAt(d.canvasX * .4, 320.);
        require(g.panShip == initialPan, "hover without camera drift");
        app.panFlight(GLFW_PRESS);
        mouseAt(d.canvasX * .4 + 80., 328.);
        app.panFlight(GLFW_RELEASE);
        require(std::abs(g.panShip - initialPan) > .15, "drag outside camera");
        mouseAt(30., 151.);
        require(d.hit() == ascentGoal, "orbit strip hit");
        app.click(GLFW_PRESS);
        mouseAt(30. + 15.2 * 13., 152.);
        require(l.target == 300. && d.goalPosition() == 440., "defer forecast while dragging");
        app.click(GLFW_RELEASE);
        require(l.target == 440., "new orbit height");
        paint();
        require(app.scrollFlight(-1.) && l.target == 420., "adjust altitude by wheel");
        clickAction(GLFW_KEY_RIGHT);
        require(l.heading == 105., "change bearing");
        clickAction(GLFW_KEY_LEFT);
        mouseAt(30. + 15.2 * 6., 151.);
        app.click(GLFW_PRESS);
        app.click(GLFW_RELEASE);
        require(l.heading == 90. && l.target == 300., "restore pad target");
        clickAction(ascentSAS);
        require(a.hold == Ascent::Axes::Off, "disable dampers");
        for (int j = 0; j < 6; ++j) {
            clickAction(GLFW_KEY_1 + j);
            require(a.hold == j + 1 && !l.guided && !l.program, "fly selected direction");
        }
        clickAction(GLFW_KEY_1);
        clickAction(GLFW_KEY_CAPS_LOCK);
        clickAction(GLFW_KEY_R);
        require(a.fine && a.gas, "exterior RCS and precision switches");
        mouseAt(d.canvasX * .5, d.canvasY - 241.);
        require(d.hit() == GLFW_KEY_B, "speed window");
        app.click(GLFW_PRESS);
        app.click(GLFW_RELEASE);
        require(a.reference == 1, "surface speed");
        clickAction(GLFW_KEY_B);
        require(a.reference == 2, "orbital speed");
        clickAction(GLFW_KEY_B);
        clickAction(ascentWarp + 3);
        require(l.warp == 3 && app.scrollFlight(-1.) && l.warp == 2, "time rate selector");
        for (int i = 0; i <= 40; ++i) {
            leverAt(i / 40.);
            require(d.hit() == ascentLever, "continuous arc hit area");
        }
        leverAt(.5);
        app.click(GLFW_PRESS);
        require(std::abs(l.throttle - .5) < .001 && !l.warp, "manual throttle resets warp");
        leverAt(.77);
        app.click(GLFW_RELEASE);
        require(std::abs(l.throttle - .77) < .001 && app.scrollFlight(1.) && std::abs(l.throttle - .775) < .001,
                "flight throttle drag and fine scroll");
        app.click(GLFW_PRESS);
        app.key(GLFW_KEY_X);
        leverAt(.95);
        require(!d.pad.drag && l.throttle == 0. && !l.armed, "cutoff cancels held throttle");
        app.click(GLFW_RELEASE);
        require(l.fullTwr(g.flight.mass()) > Ascent::liftTwr &&
                    l.stageReserve(g.flight.mass(), 101325.) < l.stageReserve(g.flight.mass(), 0.),
                "lift tick and atmospheric impulse");
        clickAction(GLFW_KEY_X);
        clickAction(GLFW_KEY_L);
        clickAction(GLFW_KEY_SPACE);
        require(!l.armed && !l.running && a.locked, "mouse staging interlock");
        clickAction(GLFW_KEY_L);
        clickAction(GLFW_KEY_SPACE);
        require(l.armed && !l.running, "manual pad arming");
        clickAction(GLFW_KEY_Z);
        advance(96);
        require(l.running && l.age > 0.6 && l.throttle == 1. && !l.guided, "manual mouse ignition");
        clickAction(GLFW_KEY_M);
        double angle = d.plot.angle;
        mouseAt(d.canvasX * .5, 271.);
        require(!d.hit(), "open plotting area");
        app.click(GLFW_PRESS);
        mouseAt(d.canvasX * .5 + 80., 286.);
        app.click(GLFW_RELEASE);
        require(std::abs(d.plot.angle - angle) > .18 && d.plot.touched, "drag live trajectory");
        clickAction(ascentWarp + 1);
        advance(12);
        require(l.activeWarp == 5. && g.powered(), "live warp");
        clickAction(GLFW_KEY_SPACE);
        require(l.level == 1 && l.since == 0. && l.fuel == l.kit.stack(1).loadedFuel && !l.warp,
                "stage from live trajectory");
        clickAction(GLFW_KEY_M);
        clickAction(GLFW_KEY_V);
        require(!app.pointer() && !g.tracking(), "release cursor inside craft");
        press(GLFW_KEY_V);
        press(GLFW_KEY_F2);
        require(!app.pointer() && d.actions.empty(), "clean view restores camera mouse");
        press(GLFW_KEY_F2);
        require(app.flightPointer(), "return to controls");
        clickAction(GLFW_KEY_TAB);
        require(g.atPanel() && app.pointer() && !app.flightPointer(), "live console from pad");
        press(GLFW_KEY_F6);
        press(GLFW_KEY_F7);
        log << "Exterior mouse pad, staging, course, time controls and throttle arc OK\n";
    }
    {
        auto sample = [&](std::initializer_list<int> held, double now = 0.) {
            return app.sampleInput(
                [&](int key) { return std::find(held.begin(), held.end(), key) != held.end() ? 1. : 0.; }, now);
        };
        require(sample({GLFW_KEY_W}).tilt == -1. && sample({GLFW_KEY_W}).move == 0., "body nose down");
        press(GLFW_KEY_H);
        require(sample({GLFW_KEY_W}).move == 1. && !sample({GLFW_KEY_W}).bodyAxes, "classic keymap");
        press(GLFW_KEY_H);
        press(GLFW_KEY_T);
        app.releaseKey(GLFW_KEY_T, app.holdSince + .08);
        require(!g.launch.axes.hold, "SAS off");
        press(GLFW_KEY_T);
        require(sample({GLFW_KEY_T}, app.holdSince + .4).wait, "warp hold");
        app.releaseKey(GLFW_KEY_T, app.holdSince + .45);
        require(!g.launch.axes.hold, "warp did not toggle SAS");
        press(GLFW_KEY_1);
        press(GLFW_KEY_L);
        press(GLFW_KEY_SPACE);
        require(g.launch.axes.locked && !g.launch.armed, "launch interlock");
        press(GLFW_KEY_L);
        press(GLFW_KEY_SPACE);
        for (int i = 0; i < 396; i++)
            app.advance(sample({GLFW_KEY_LEFT_SHIFT}));
        require(g.launch.running && g.launch.throttle == 1. && g.launch.age > 1.,
                "manual throttle and ignition");
        press(GLFW_KEY_M);
        require(app.ui.livePlot(g) && !app.menu(), "trajectory with live controls");
        auto start = g.launch.age;
        press(GLFW_KEY_RIGHT_BRACKET);
        require(app.ui.plot.horizon == 2, "projected cutoff");
        for (int i = 0; i < 52; i++)
            app.advance(sample({GLFW_KEY_LEFT_CONTROL, GLFW_KEY_D, GLFW_KEY_E}));
        require(g.launch.age > start + .4 && app.ui.livePlot(g), "uninterrupted trajectory");
        press(GLFW_KEY_M);
        require(!app.ui.livePlot(g) && g.tracking(), "return from live view");
        require(g.launch.throttle < .95 && g.launch.axes.omega.y < 0. && g.launch.axes.omega.z < 0.,
                "yaw roll and throttle");
        press(GLFW_KEY_TAB);
        clickAction(GLFW_KEY_R);
        clickAction(holdKey + 2);
        require(g.atPanel() && g.launch.axes.gas && g.launch.axes.hold == 2, "cockpit SAS and jets");
        clickAction(GLFW_KEY_L);
        clickAction(GLFW_KEY_L);
        press(GLFW_KEY_BACKSPACE);
        require(!g.powered() && !g.atPanel(), "emergency escape");
        press(GLFW_KEY_F6);
        press(GLFW_KEY_F7);
        press(GLFW_KEY_CAPS_LOCK);
        press(GLFW_KEY_Z);
        press(GLFW_KEY_SPACE);
        auto& l = g.launch;
        for (int i = 0; i < 520 * 120 && g.powered(); i++) {
            if (l.level == 0 && l.fuel < 1.e-6)
                press(GLFW_KEY_SPACE);
            app.advance(pitchDownAtTick(i, l.rangeId) ? sample({GLFW_KEY_W}) : sample({}));
            if (i % 2400 == 0)
                paint();
            if (l.level && l.cutoff() < 0.)
                break;
        }
        press(GLFW_KEY_X);
        require(g.powered() && !l.guided && !l.program && l.axes.active && l.level && l.throttle == 0.,
                "manual shutdown");
        press(GLFW_KEY_SPACE);
        auto insertion = elements(g.orbitState(), gravityKm(0));
        log << "Keyboard-only flight " << l.age << " s, " << insertion.low - 6371. << " x "
            << insertion.high - 6371. << " km, Q " << l.maxQ << " Pa\n";
        require(g.phase == Phase::Space && insertion.closed && insertion.low > 6661. && insertion.high < 6681.,
                "keyboard insertion");
        press(GLFW_KEY_F6);
        press(GLFW_KEY_F7);
    }
    press(GLFW_KEY_U);
    require(app.ui.hangar.active && app.menu(), "shipyard");
    clickAction(shipFamily);
    require(app.ui.hangar.kit.orbiter(), "orbiter selection");
    clickAction(shipHatch);
    require(app.ui.hangar.open, "opening cargo bay");
    press(GLFW_KEY_TAB);
    require(app.ui.hangar.kit.pick[0] == 0 && !app.ui.hangar.open, "cycle airframe library");
    clickAction(shipVariant + 1);
    clickAction(shipSlot + 2);
    clickAction(shipVariant + 2);
    clickAction(shipSlot + 3);
    clickAction(shipVariant + 1);
    clickAction(GLFW_KEY_ENTER);
    require(!app.menu() && g.flight.kit.pick[0] == 1 && g.flight.propellant == 13700. &&
                g.launch.fuel == 280000.,
            "replace airframe, tank and booster");
    press(GLFW_KEY_U);
    clickAction(GLFW_KEY_HOME);
    clickAction(GLFW_KEY_ENTER);
    require(!app.menu() && g.flight.kit.pick == Loadout{}.pick, "restore stock");
    press(GLFW_KEY_TAB);
    require(g.atPanel() && !app.menu() && app.pointer(), "live pad controls");
    clickAction(GLFW_KEY_UP);
    clickAction(GLFW_KEY_RIGHT);
    clickAction(GLFW_KEY_V);
    require(!g.atPanel() && g.tracking() && app.flightPointer(), "pad remote");
    require(g.launch.heading == 105 && g.launch.target == 320, "launch configuration");
    require(!g.launch.guided && g.launch.throttle == 0., "no default full power");
    press(GLFW_KEY_O);
    require(app.menu() && app.ui.curve.active && app.pointer(), "editable height curve");
    clickAction(knotId + 2);
    clickAction(GLFW_KEY_D);
    require(app.ui.curve.path.points[2].km == 12., "change turn height");
    clickAction(GLFW_KEY_ENTER);
    require(g.launch.program && g.launch.customTurn && g.launch.turn.points[2].km == 12. && !g.launch.guided,
            "activate curve");
    press(GLFW_KEY_SPACE);
    require(!g.launch.running && g.launch.armed, "armed under pad restraint");
    press(GLFW_KEY_TAB);
    clickAction(thrustKey + 4);
    advance(96);
    require(g.launch.running && g.launch.throttle == 1. && g.launch.altitude() > .0008 && !g.launch.guided,
            "pilot liftoff");
    press(GLFW_KEY_TAB);
    press(GLFW_KEY_F6);
    press(GLFW_KEY_F7);
    press(GLFW_KEY_F);
    require(g.launch.target == 300. && g.launch.heading == 90., "fresh trial pad");
    for (int i = 0; i < 3; ++i)
        press(GLFW_KEY_PERIOD);
    press(GLFW_KEY_SPACE);
    advance(135);
    press(GLFW_KEY_V);
    require(!g.tracking() && g.launch.running && g.launch.age > 44., "onboard launch");
    advance(170);
    press(GLFW_KEY_V);
    advance(174);
    require(g.launch.level == 1 && g.launch.q < 1000. && r.stats.terrainPatches == 0, "upper stage");
    advance(850);
    require(g.phase == Phase::Space && g.tracking() && !g.autoNav, "release");
    auto parking = elements(g.orbitState(), gravityKm(0));
    log << "Staged flight ap/pe " << parking.high - 6371. << " " << parking.low - 6371. << " km, i "
        << parking.inclination * 180 / pi << " deg, q " << g.launch.maxQ << " Pa\n";
    require(fabs(parking.inclination - fabs(g.launch.port().place.lat)) < .0001 && fabs(parking.low - 6671.) < 3., "coast plane");
    press(GLFW_KEY_O);
    require(app.ui.planning, "insertion planner");
    clickAction(GLFW_KEY_G);
    app.ui.scroll(g, 4.);
    require(app.ui.groundTrack && app.ui.trackMag > 1., "track zoom");
    press(GLFW_KEY_HOME);
    clickAction(GLFW_KEY_G);
    require(!app.ui.groundTrack && app.ui.trackMag == 1., "orbit view");
    clickAction(GLFW_KEY_4);
    clickAction(GLFW_KEY_G);
    require(g.flight.plan.count == 1 && g.flight.plan.cost() < 100., "perigee preset");
    if (hud.coastJob.valid())
        hud.coastJob.wait();
    paint();
    require(hud.footprint.result == Entry::Contact && hud.footprint.locations.size() > 5, "async prediction");
    V site = hud.footprint.locations.back();
    clickAction(GLFW_KEY_ENTER);
    for (int it = 0; g.phase == Phase::Space && it < 4800; ++it) {
        if (!g.flight.plan.armed && g.flight.warp == 0)
            for (int j = 0; j < 5; ++j)
                app.key(GLFW_KEY_PERIOD);
        app.advance({});
        if (it % 80 == 0)
            paint();
    }
    require(g.entering() && g.tracking(), "entry event");
    press(GLFW_KEY_F);
    require(!g.descent.guide, "entry hand control");
    press(GLFW_KEY_F);
    press(GLFW_KEY_V);
    require(!g.tracking() && g.descent.guide, "interior camera");
    for (int i = 0; i < 3; ++i)
        press(GLFW_KEY_PERIOD);
    advance(450);
    require(g.descent.heat > 50000. && r.stats.terrainPatches == 0, "visible thermal load");
    press(GLFW_KEY_V);
    for (int it = 0; g.entering() && it < 5000; ++it) {
        app.advance({});
        if (it % 55 == 0 || g.descent.clearance < 10.)
            paint();
    }
    require(g.outpost() && g.interact().type == Target::Ship &&
                length(site - geography(g.pad()).normal()) < .000021,
            "touchdown forecast");
    log << "Glide and splashdown " << g.descent.age << "s, " << g.descent.peakLoad << "g peak, "
        << g.descent.speed << "m/s. Miss " << length(site - geography(g.pad()).normal()) * sphereM << "m\n";
    press(GLFW_KEY_E);
    require(g.powered() && !g.launch.running && g.launch.guided && length(g.ship.pos-g.launch.port().deck)<.01, "splashdown transfer to launch pad");
    press(GLFW_KEY_F6);
    require(app.ui.title && !fs::exists(app.path), "staged flight isolation");
    press(GLFW_KEY_F12);
    require(app.ui.trial && app.ui.printer.active && app.ui.printer.order.product == Rover,
            "open fabrication sandbox");
    double stock = g.work.store.mass();
    clickAction(GLFW_KEY_ENTER);
    require(!app.menu() && g.work.pieces.size() == 1, "print rover");
    press(GLFW_KEY_I);
    clickAction(designChoice + Collector);
    clickAction(fitChoice + Roof);
    require(app.ui.printer.order.parent == 1, "find roof socket");
    clickAction(GLFW_KEY_ENTER);
    require(g.work.find(1)->load > 0., "panel mount");
    press(GLFW_KEY_C);
    require(g.work.pilot == 1 && g.mode == Mode::Car, "take wheel");
    press(GLFW_KEY_TAB);
    require(g.following() && View(g, width, height).exterior, "rover chase");
    double heading = g.car.yaw;
    g.look(.42, .19);
    require(g.car.yaw == heading && g.observer().yaw != heading, "independent camera");
    press(GLFW_KEY_X);
    press(GLFW_KEY_TAB);
    require(!g.following() && fabs(g.panSurface) < .0001, "rover cockpit");
    advance(24);
    press(GLFW_KEY_C);
    press(GLFW_KEY_I);
    clickAction(GLFW_KEY_TAB);
    press(GLFW_KEY_DOWN);
    if (app.ui.printer.subject != 2)
        press(GLFW_KEY_DOWN);
    require(app.ui.printer.subject == 2, "select attachment");
    clickAction(GLFW_KEY_X);
    press(GLFW_KEY_X);
    require(g.work.pieces.empty() && std::abs(g.work.store.mass() - stock) < 1.e-6, "reclaim assembly");
    press(GLFW_KEY_I);
    clickAction(GLFW_KEY_B);
    auto settleDesign = [&]() {
        auto deadline = glfwGetTime() + 8.;
        while (app.inputDesign.busy() && glfwGetTime() < deadline) {
            app.pollDesign();
            paint();
        }
        require(!app.inputDesign.busy(), "CAD worker returned");
    };
    clickAction(GLFW_KEY_BACKSPACE);
    settleDesign();
    require(g.work.library.empty() && app.ui.printer.report == "已取消导入", "cancel unpublished design");
    clickAction(GLFW_KEY_B);
    settleDesign();
    require(!app.inputDesign.busy() && g.work.library.size() == 1 && app.ui.printer.order.product == Custom,
            "real OBJ import");
#include "Patterns.inl"
    paint();
    require(!r.meshCount[FirstDesign + 1] && !r.patternCapacity[1], "cold CAD buffer released");
    press(GLFW_KEY_RIGHT_BRACKET);
    clickAction(GLFW_KEY_ENTER);
    require(g.work.pieces.size() == 1 && g.work.pieces[0].kg > 2.1, "scaled print");
    press(GLFW_KEY_X);
    require(g.work.pieces.empty() && std::abs(g.work.store.mass() - stock) < 1.e-6, "reclaim print");
    press(GLFW_KEY_I);
    clickAction(GLFW_KEY_B);
    press(GLFW_KEY_ESCAPE);
    require(!app.menu() && app.inputDesign.busy() && app.wheel(GLFW_KEY_LEFT_ALT, true),
            "CAD import allows quick actions in background");
    app.endWheel(false);
    press(GLFW_KEY_I);
    clickAction(designChoice + Collector);
    settleDesign();
    require(g.work.library.size() == 1 && app.ui.printer.order.product == Collector,
            "background import keeps user's selection and does not duplicate");
    press(GLFW_KEY_F6);
    require(app.ui.title && !fs::exists(app.path) && g.work.pieces.empty() && g.work.library.empty(),
            "trial isolated");
    log << "Rover, solar roof, controls, local CAD worker, x8 volume, disassembly and ledger OK\n";
    press(GLFW_KEY_F12);
    clickAction(designChoice + JetPod);
    clickAction(GLFW_KEY_Y);
    require(g.body.pos.x < -13. && app.ui.printer.order.product == JetPod, "trial water launch");
    clickAction(GLFW_KEY_ENTER);
    require(!app.menu() && g.work.pieces.size() == 1 && g.interact().type == Target::Skiff,
            "waterjet placement");
    advance(128);
    press(GLFW_KEY_E);
    require(g.sailing() && g.thirdPerson && !g.helmPod()->drive.energy, "board waterjet");
    press(GLFW_KEY_B);
    require(g.helmPod()->drive.energy > .5, "install boat cell");
    press(GLFW_KEY_M);
    require(app.ui.scoutMap(g),"boat chart");
    {
        // Select the live channel, then a point under the occupied pier.
        // A rejected click must leave the map and the helm with the player.
        auto aim = [&](V point) {
            auto delta = point - app.ui.scoutPoint(g);
            const double span = app.ui.globeSpan(g);
            app.ui.slideChart(g, delta.x / span, delta.z / span);
            paint();
            require(flat(point,app.ui.scoutPoint(g)) < .04,"boat map aim");
        };
        auto here=g.active().pos;
        for(V target:{V(ShuttleBoat::berthX,-2.,-10.),V(-23.,-2.,ShuttleBoat::dockZ)}) {
            aim(target);
            clickAction(GLFW_KEY_J);
            require(app.ui.map && !app.ui.scout.engaged() && app.ui.scoutNote[0] &&
                    flat(here,g.active().pos)<1.e-6,"boat chart refusal");
        }
        aim(here);
        log << "Ferry route and pier rejected without engaging or moving the boat OK\n";
    }
    app.ui.slideChart(g,-.23,-.1);
    paint();
    clickAction(GLFW_KEY_J);
    require(!app.ui.map && app.ui.scout.moving(),"waterjet route");
    advance(12);
    Control steerBoat;
    steerBoat.move = 1.;
    advance(245, steerBoat);
    require(!app.ui.scout.engaged(),"manual throttle");
    press(GLFW_KEY_TAB);
    require(!g.thirdPerson && g.velocity > 2.32, "ride first-person");
    steerBoat.strafe = .45;
    advance(234, steerBoat);
    require(g.sailing() && g.helmPod()->drive.port > g.helmPod()->drive.starboard &&
                g.helmPod()->drive.watts > 1350. && g.ripples.active(),
            "powered waterjet");
    press(GLFW_KEY_TAB);
    Control stopBoat;
    stopBoat.jump = true;
    advance(365, stopBoat);
    require(g.sailing() && std::abs(g.velocity) < .7, "brake afloat");
    press(GLFW_KEY_E);
    advance(41);
    require(g.mode == Mode::Foot && !g.work.skipper && g.swim.wet > .13, "swim away from jet");
    press(GLFW_KEY_F6);
    require(app.ui.title && !fs::exists(app.path) && g.work.pieces.empty(), "skiff trial isolated");
    log << "Printed twin jet, helm, passenger camera, turn, brake, dismount OK\n";
    clickAction(GLFW_KEY_F1);
    require(app.ui.paused && !app.ui.expanded(), "main settings with adaptive HUD");
    {
        for (int i = 0; i < 96 && !app.stillMenu(width, height); ++i)
            paint();
        require(app.stillMenu(width, height) && !app.stillMenu(width + 1, height),
                "idle pause and resized pause");
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        app.mouse(1., 1.);
        require(app.reuseMenu(width, height), "pause backdrop lost on pointer move");
        paint();
        require(r.stats.calls == 1 && r.stats.visible == 0, "pause hover drew 3D geometry");
        press(GLFW_KEY_8);
        require(!app.reuseMenu(width, height) && !app.stillMenu(width, height),
                "live controller preview frozen");
        press(GLFW_KEY_1);
        log << "Idle pause, single-pass hover, resize wake and live monitor OK\n";
    }
    app.ui.glance = true;
    require(app.ui.expanded() && !app.ui.detailed, "temporary instruments");
    app.ui.glance = false;
    clickAction(GLFW_KEY_H);
    require(app.ui.detailed && app.ui.expanded(), "detailed instruments");
    clickAction(GLFW_KEY_4);
    require(app.ui.guide == 3, "launch guide");
    press(GLFW_KEY_RIGHT);
    require(app.ui.guide == 4, "orbit guide");
    clickAction(GLFW_KEY_K);
    clickAction(GLFW_KEY_MINUS);
    press(GLFW_KEY_T);
    require(app.ui.menuStill && app.ui.sensitivity == 11 && app.ui.soundLevel == 7, "comfort settings");
    auto prefs = app.path;
    prefs += ".ini";
    Display loaded;
    require(app.ui.saveOptions(prefs) && loaded.readOptions(prefs) && loaded.sensitivity == 11 &&
                loaded.soundLevel == 7 && loaded.menuStill && loaded.detailed,
            "pilot settings persist");
    press(GLFW_KEY_ESCAPE);
    for (int i = 0; i < 96 && !app.stillMenu(width, height); ++i)
        paint();
    require(app.ui.title && !app.ui.paused && app.stillMenu(width, height), "static home drawing while idle");
    press(GLFW_KEY_F1);
    // Prior releases saved the same options without the optional HUD section.
    {
        std::ifstream previous(prefs);
        std::string prefix, line;
        while (std::getline(previous, line) && line.rfind("Hud1 ", 0) != 0)
            prefix += line + "\n";
        previous.close();
        std::ofstream(prefs, std::ios::trunc) << prefix;
        require(loaded.readOptions(prefs) && !loaded.detailed && loaded.sensitivity == 11 &&
                    loaded.soundLevel == 7 && loaded.menuStill,
                "pre-HUD preferences retain settings and default to adaptive instruments");
    }
    press(GLFW_KEY_H);
    clickAction(GLFW_KEY_J);
    clickAction(GLFW_KEY_EQUAL);
    press(GLFW_KEY_T);
    require(app.ui.saveOptions(prefs) && loaded.readOptions(prefs) && loaded.sensitivity == 10 &&
                loaded.soundLevel == 8 && !loaded.menuStill && !loaded.detailed,
            "restore pilot settings");
    fs::remove(prefs);
    clickAction(GLFW_KEY_ESCAPE);
    require(app.ui.title && !app.ui.paused, "home");
    require(!app.ui.menuStill && !app.stillMenu(width, height), "moving home camera frozen");
    clickAction(GLFW_KEY_F10);
    require(app.ui.guided && app.ui.trial, "guided trial");
    for (int i = 0; i < 70 && !g.transit(); i++)
        advance(48);
    require(g.transit(), "guided throat");
    press(GLFW_KEY_F10);
    require(!app.ui.guided && g.transit(), "manual takeover");
    press(GLFW_KEY_F6);
    require(!fs::exists(app.path) && app.ui.title && g.earth == 0., "trial changed original slot");
    clickAction(GLFW_KEY_F10);
    advance(8650);
    require(!app.ui.guided && app.ui.trial && g.system == 1 && g.phase == Phase::Ground, "guided complete");
    press(GLFW_KEY_F6);
    clickAction(GLFW_KEY_ENTER);
    require(!app.ui.title && !app.ui.trial && !fs::exists(app.path) && g.earth == 0., "exit demo");
    log << "Start menu, demo, takeover and no-save return OK\n";
    {
        // Sample the actual scene colour before the HUD at both times of day.
        std::vector<unsigned char> row(r.primary.w * 4);
        auto skyBrightness = [&](double hours) {
            Game view = scene(0);
            view.body.pitch = .72;
            view.earth = view.proper = hours * 3600.;
            r.begin();
            r.draw(view, width, height);
            r.finish();
            const auto& target = r.primary;
            glBindFramebuffer(GL_READ_FRAMEBUFFER, target.fb);
            glReadPixels(0, 3 * target.h / 4, target.w, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            double sum = 0.;
            for (int i = 0; i < target.w; ++i)
                sum += row[4 * i + 1];
            return sum / target.w;
        };
        double noon = skyBrightness(0.), night = skyBrightness(8.), next = skyBrightness(24.);
        log << "Sky row green channel, afternoon / night / next day: " << noon << " / " << night << " / "
            << next << "\n";
        require(noon > night + 45. && next > night + 45. && night > 1., "day and night sky");
        checkGL("Earth day/night");
        auto redSample=[&](int which,double elapsed) {
            auto world=scene(which);
            world.earth+=elapsed;
            r.begin();
            r.draw(world,width,height);
            r.finish();
            const auto& target=r.primary;
            glBindFramebuffer(GL_READ_FRAMEBUFFER,target.fb);
            int w=target.w,h=target.h/4;
            std::vector<unsigned char> pixels(4*w*h);
            glReadPixels(0,target.h-h,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
            return pixels;
        };
        auto sunward=redSample(1483,0.);
        auto darkside=redSample(1485,0.);
        auto rotated=redSample(1485,86400.*bodies[12].periodDays*.25);
        double bright=0.,dark=0.;
        size_t changed=0;
        for(size_t j=0;j<sunward.size();j+=4) {
            bright+=sunward[j]; dark+=darkside[j];
            changed+=std::abs(int(darkside[j])-int(rotated[j]))>14;
        }
        auto n=sunward.size()/4;
        log<<"Red Plain daylight and dark sky: "<<bright/n<<" / "<<dark/n<<"; "<<changed<<" changed samples over quarter orbit\n";
        require(bright>dark+6.*n&&dark>0.&&changed>n/400,"Proxima latitude and sidereal sky");
        checkGL("Proxima day and stars");

        // Exercise the actual Earth-space shader on both sides of the
        // old 8192 s time wrap and verify that the combined layer is bound.
        auto front = [&](int index) {
            Game view = scene(index);
            r.begin();
            r.draw(view, width, height);
            r.finish();
            const auto& target = r.primary;
            int w = target.w / 3, h = target.h / 3;
            std::vector<unsigned char> rgb(4 * w * h);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, target.fb);
            glReadPixels(w, h, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgb.data());
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            return rgb;
        };
        auto earlier = front(623), later = front(624);
        double delta = 0., mean = 0., squares = 0.;
        require(earlier.size() == later.size() && !earlier.empty(), "matching orbital targets");
        for (size_t i = 1; i < later.size(); i += 4) {
            delta += std::abs(int(earlier[i]) - int(later[i]));
            mean += later[i];
            squares += int(later[i]) * later[i];
        }
        double pixels = later.size() / 4;
        mean /= pixels;
        double variance = squares / pixels - mean * mean;
        log << "Earth cloud front G " << mean << " variance " << variance << " 8192 s wrap MAE "
            << delta / pixels << "\n";
        require(variance > 50. && delta / pixels < 1.25, "Earth front continuity");
        glActiveTexture(GL_TEXTURE14);
        GLint layers = 0, depth = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &layers);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &depth);
        glActiveTexture(GL_TEXTURE0);
        require(GLuint(layers) == r.planets.resources[3] && depth == 2, "night and clouds share two layers");
        checkGL("Earth overlays");
    }
    press(GLFW_KEY_F1);
    double before = g.earth;
    advance(24);
    require(g.earth == before, "pause");
    require(app.stillMenu(width, height), "in-game pause did not sleep");
    clickAction(GLFW_KEY_F8);
    require(app.ui.muted, "mute button");
    clickAction(GLFW_KEY_F8);
    clickAction(GLFW_KEY_N);
    require(app.ui.reset, "new-game confirmation");
    clickAction(GLFW_KEY_ESCAPE);
    require(!app.ui.reset && app.ui.paused, "cancel confirmation");
    clickAction(GLFW_KEY_ESCAPE);
    app.mouse(0, 0);
    app.mouse(200, 0);
    require(std::abs(g.body.yaw - .16) < .01, "mouse look");
    press(GLFW_KEY_M);
    require(app.ui.map && app.ui.layer(g) == 0, "Earth globe");
    app.ui.zoomChart(g, 6.);
    paint();
    require(app.ui.globeSpan(g) < 25000. && app.ui.globeSpan(g) > 2000. && app.ui.layer(g) == 0,
            "regional zoom");
    app.ui.zoomChart(g, 4.);
    paint();
    require(app.ui.layer(g) == 1, "wheel to street view");
    app.ui.zoomChart(g, -5.);
    paint();
    require(app.ui.layer(g) == 0, "wheel back to globe");
    press(GLFW_KEY_HOME);
    clickAction(GLFW_KEY_G);
    require(app.ui.layer(g) == 6, "Earth rectangular map");
    {
        Game old = g;
        g.stage = 5;
        // A global expedition uses the same location before and after
        // zooming. No teleportation into deep water.
        app.ui.angle = -142. * pi / 180.;
        app.ui.incline = -10. * pi / 180.;
        paint();
        clickAction(GLFW_KEY_L);
        require(app.ui.map && flat(g.body.pos, initial) < 1., "ocean landing guard");
        press(GLFW_KEY_G);
        Geo loc{-105.27 * pi / 180., 39.8 * pi / 180.};
        app.ui.angle = loc.lon;
        app.ui.incline = loc.lat;
        app.ui.pointAway = true;
        app.ui.zoomChart(g, 10.);
        paint();
        require(app.ui.layer(g) == 1 && flightDistance(app.ui.destination(g), loc) < .001,
                "remote zoom retains selection");
        clickAction(GLFW_KEY_L);
        require(!app.menu() && flightDistance(g.location(), loc) < 122. && g.body.pos.y > 1000.,
                "land in Rockies");
        View view(g, width, height);
        auto& target = r.primary;
        int row = target.h / 7;
        // Grass blades can be just millimetres in front of the ground. Compare
        // against a second, terrain-only scanline instead of rejecting hits
        // on the strength of their distance to our expected answer.
        std::vector<float> pixels(target.w), composite(target.w);
        target.bind();
        glReadPixels(0, row, target.w, 1, GL_DEPTH_COMPONENT, GL_FLOAT, composite.data());
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, row, target.w, 1);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        r.groundShader(g, 0).use();
        r.drawLand(g, view, 0, {}, {});
        glReadPixels(0, row, target.w, 1, GL_DEPTH_COMPONENT, GL_FLOAT, pixels.data());
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        checkGL("terrain depth scan");
        double worst = 0.;
        int visible = 0, clear = 0;
        for (int i = 0; i < 19; ++i) {
            int col = target.w * (10 + i) / 38;
            double z = pixels[col];
            if (z <= 0. || z > .9999)
                continue;
            V ray = view.z + view.x * ((2. * (col + .5) / target.w - 1.) * view.sx) +
                    view.y * ((2. * (row + .5) / target.h - 1.) * view.sy);
            V hit = view.pos + ray * (.160006 / (2.00007273 - 2. * z));
            double e = std::abs(hit.y - surfaceHeight(0, hit.x, hit.z));
            require(composite[col] <= z + 1.e-6, "missing visible terrain");
            clear += std::abs(composite[col] - z) <= 1.e-6;
            ++visible;
            worst = std::max(e, worst);
        }
        log << "Rockies terrain " << visible << " depths, " << clear << " exposed, maximum residual "
            << worst << " m, distance " << flat(g.body.pos, initial) << " m\n";
        require(visible == 19 && clear >= 11 && worst < .012, "camera-relative terrain depth");
        press(GLFW_KEY_R);
        require(flat(g.body.pos, initial) < .01, "home recall");
        g = old;
        press(GLFW_KEY_M);
    }
    clickAction(switchB);
    require(app.ui.layer(g) == 0 && app.ui.wheel > 0., "marker zoom starts from globe");
    double highestRatio = 0., lastSpan = app.ui.globeSpan(g);
    for (int i = 0; i < 90; ++i) {
        app.ui.updateChart(g, 1. / 60.);
        double span = app.ui.globeSpan(g);
        if (i % 4 == 0)
            paint();
        require(span < lastSpan + .0001, "zoom reversal");
        highestRatio = std::max(highestRatio, lastSpan / span);
        lastSpan = span;
    }
    require(app.ui.layer(g) == 1 && std::abs(lastSpan - localSpan(g)) < .001, "local port map");
    log << "Ground map zoom to " << lastSpan << " m, single frame ratio up to " << highestRatio << "\n";
    {
        int checks = 0, solids = 0;
        double miss = 0.;
        int probes = 0;
        for (V p : {V(220., 0., -1980.), V(320., 0., -1856.), V(384., 0., -1920.), V(64., 0., -2048.),
                    V(-1536., 0., 901.), V(-1536., 0., 837.)}) {
            r.topo.update(p, 310., 0., true);
            auto& page = r.topo.pages[0];
            constexpr int edge = Render::Topography::coverN;
            auto& cover = page.cover;
            require(cover.size() == edge * edge && r.topo.cover, "near survey allocation");
            std::vector<Render::Topography::Page::Field> pixels(cover.size());
            glBindTexture(GL_TEXTURE_2D, r.topo.cover);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            for (int j = 0; j < edge; ++j)
                for (int i = 0; i < edge; ++i) {
                    int x = int(page.origin.x / 8) + i - edge / 2, z = int(page.origin.z / 8) + j - edge / 2;
                    auto a = vegetation(x, z);
                    auto p = pixels[j * edge + i];
                    ++checks;
                    if (a.type == Prop::None) {
                        require(!p.h, "phantom solid after map drag");
                        continue;
                    }
                    ++solids;
                    V center{x * 8. + p.x * 8. / 255., a.p.y, z * 8. + p.z * 8. / 255.};
                    miss = std::max(miss, flat(center, a.p));
                    require((p.kind >> 6) == a.type && std::abs(p.h * .125 - a.height) <= .063 && miss < .023,
                            "map solid identity");
                }
            for (int j = 0; j < terrainN; j += 13)
                for (int i = 0; i < terrainN; i += 17) {
                    auto q = page.height[j * terrainN + i];
                    double x = page.origin.x + 4 * (i - terrainN / 2),
                           z = page.origin.z + 4 * (j - terrainN / 2);
                    require(q == float(earthKnot(x, z)), "stale terrain after pan");
                    ++probes;
                }
        }
        r.topo.releaseCold(glfwGetTime() + 7.);
        require(solids > 500, "map vegetation sample size");
        log << "Survey foliage and rocks " << solids << "/" << checks << " texels, max centre error " << miss
            << " m\n";
        require(!r.topo.dem && !r.topo.layers && !r.topo.cover && r.topo.pages[0].height.empty() &&
                    r.topo.pages[0].cover.empty(),
                "release survey working set when idle");
        paint();
        require(r.topo.dem && r.topo.layers, "resume survey after sleep");
        log << "Elevation cache " << probes << " overlap probes and release OK\n";
    }
    {
        // Hold one Earth job open while the camera switches worlds twice.
        // The window thread must return before this job is signalled.
        Render::Topography map;
        std::promise<void> resume;
        constexpr int layer = 0;
        map.pages[layer].origin = {};
        map.pages[layer].height.assign(terrainN * terrainN, -7777.f);
        map.pending = layer;
        map.worker = std::async(std::launch::async,
                                [start = resume.get_future()] { start.wait_for(std::chrono::seconds(2)); });
        map.update({}, 18000., 1., false, 2);
        map.update({}, 18000., 2., false, 0);
        bool waiting = map.pending == layer && map.obsolete.load() && map.worker.valid() &&
                       map.worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        resume.set_value();
        require(waiting, "switching planets must not wait for old map pages");
        map.worker.wait();
        map.update({}, 18000., 3., false, 0);
        require(!map.obsolete && map.validAfter[layer] == 0. && map.pages[layer].origin.x > 1.e9,
                "cancelled map tile cannot be reused or uploaded");
        map.update({}, 120., 4., true, 2);
        auto& page = map.pages[layer];
        require(map.pending == -1 && map.validAfter[layer] && map.site == 2 &&
                    page.height[(terrainN * terrainN) / 2] == float(surfaceHeight(2, 0., 0.)),
                "first zoom uses active planet");
        log << "Map switches skip unfinished work and reject stale tiles after a return OK\n";
    }
    press(GLFW_KEY_2);
    require(app.ui.map && g.route == 1, "route must wait for space");
    {
        Game original = g;
        clickAction(GLFW_KEY_SLASH);
        require(app.ui.search, "ground gazetteer");
        app.character(U'上');
        app.character(U'海');
        paint();
        clickAction(townResult);
        require(!app.ui.search && app.ui.pointAway && app.ui.layer(g) == 0, "city search location");
        auto dest = app.ui.destination(g);
        require(std::abs(dest.lon * 180. / pi - 121.43) < .1 && std::abs(dest.lat * 180. / pi - 31.2) < .1,
                "Shanghai");
        require(flat(g.body.pos, original.body.pos) < .1, "search moves only the chart");
        if (g.stage < 2) {
            press(GLFW_KEY_L);
            require(app.ui.map && flat(g.body.pos, original.body.pos) < .1, "shuttle waits for unlock");
            g.stage = 2;
            paint();
        }
        clickAction(GLFW_KEY_L);
        require(!app.ui.map && flat(g.body.pos, groundPoint(dest)) < 1. && !cityObstacle(g.body.pos, .38),
                "Shanghai shuttle");
        require(flat(g.car.pos, g.body.pos) < 40. && roadSample(g.car.pos.x, g.car.pos.z).paved(),
                "local shuttle EV");
        press(GLFW_KEY_C);
        require(g.roadSeat(), "remote car at selected city");
        g = original;
        press(GLFW_KEY_M);
        paint();
        log << "Gazetteer, Shanghai camera, landing and local vehicle OK\n";
    }
    clickAction(GLFW_KEY_P);
    require(g.alpine && !app.menu(), "train to mountains");
    {
        // A dry valley may lie below the sea plane of other sites. Reconstruct
        // terrain hits from the actual depth buffer using pixel centres.
        const auto& target = r.primary;
        View eye(g, width, height);
        const int row = target.h / 9;
        std::vector<float> depth(target.w);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, target.fb);
        glReadPixels(0, row, target.w, 1, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        double worst = 0.;
        for (int i = 0; i < 17; ++i) {
            int col = target.w * (24 + i) / 64;
            double z = depth[col];
            require(z > 0. && z < .999, "mountain ground missing below sea level");
            V ray = eye.z + eye.x * ((2. * (col + .5) / target.w - 1.) * eye.sx) +
                    eye.y * ((2. * (row + .5) / target.h - 1.) * eye.sy);
            V hit = eye.pos + ray * (.160006 / (2.00007273 - 2. * z));
            worst = std::max(worst, std::abs(hit.y - surfaceHeight(3, hit.x, hit.z)));
        }
        log << "Alpine terrain depth 17 samples, maximum height error " << worst << " m\n";
        require(worst < .01, "mountain physics differs from rendered ground");
        checkGL("alpine depth");
    }
    {
        Game original = g;
        press(GLFW_KEY_3);
        require(g.alpine && g.ski.on && g.body.pos.z < -3400., "upper lift");
        paint();
        require(r.stats.terrainPatches > 0 && r.stats.tiles > r.stats.terrainPatches, "open valley near crest");
        advance(378);
        press(GLFW_KEY_2);
        require(g.body.pos.z > -1350. && g.body.pos.z < -1300., "middle lift");
        g = original;
        press(GLFW_KEY_Y);
        require(g.alpine && g.ski.on && g.thirdPerson, "ski lift");
        advance(996);
        paint();
        require(r.trackField && g.snowField.resident() > 4, "alpine tracks uploaded");
        auto sent = r.snowTransfers;
        paint();
        paint();
        require(sent == r.snowTransfers, "unchanged snow upload");
        using S = SnowField;
        std::vector<int8_t> cells(size_t(S::dim) * S::dim);
        sample(15, r.trackField);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_BYTE, cells.data());
        int covered = 0, raised = 0;
        for (int j = 0; j < S::dim; ++j)
            for (int i = 0; i < S::dim; ++i) {
                auto& t = g.snowField.pages[(j / S::side) * S::width + i / S::side];
                int cpu = t.version ? t.cell[j % S::side * S::side + i % S::side] : 0;
                int gpu = cells[j * S::dim + i];
                if (std::abs(gpu - cpu) > 1)
                    require(false, "snow surface GPU mismatch");
                if (cpu > 16)
                    ++covered;
                else if (cpu < -4)
                    ++raised;
            }
        require(covered > 910 && raised > 600, "blade depth and loose ridges");
        log << "Snow CPU/GPU " << cells.size() << " samples, " << covered << " compressed, " << raised
            << " ridges, " << sent << " uploads, idle 0\n";
        g = std::move(original);
        paint();
        require(!r.trackField, "release snow GPU pages");
    }
    press(GLFW_KEY_M);
    press(GLFW_KEY_TAB);
    advance(162);
    require(app.ui.layer(g) == 1, "mountain relief");
    auto verifyPanning = [&]() {
        auto& u = app.ui;
        u.slideChart(g, .17, -2.61);
        Geo pin = u.destination(g);
        V mapped = g.mapPoint(pin);
        require(flat(mapped, g.active().pos) > 900., "unbounded map cursor");
        u.zoomChart(g, -3.);
        require(u.layer(g) == 0 && flat(g.mapPoint(u.destination(g)), mapped) < .00001, "map zoom out pin");
        u.zoomChart(g, 3.);
        require(u.layer(g) == 1 && flat(g.mapPoint(u.destination(g)), mapped) < .00001, "map zoom in pin");
        paint();
        auto& t = r.topo;
        t.update(mapped, 148., 0., true, g.site());
        auto& page = t.pages[0];
        double worst = 0.;
        for (int i = 0; i < terrainN; i += 7)
            for (int j = 0; j < terrainN; j += 5) {
                double h = surfaceHeight(g.site(), page.origin.x + 2. * (i - terrainN / 2),
                                         page.origin.z + 2. * (j - terrainN / 2));
                worst = std::max(worst, std::abs(h - page.height[i + j * terrainN]));
            }
        log << "Map page zone " << g.site() << " error " << worst << " m at " << mapped.x << "," << mapped.z
            << "\n";
        require(worst < .001, "local atlas does not match active physics");
        u.resetView(g);
        paint();
    };
    verifyPanning();
    clickAction(GLFW_KEY_P);
    require(!g.alpine && !app.ui.map, "back to port");
    before = g.earth;
    log << "Pause buttons, Earth globe, world projection, local charts and train OK\n";
    for (int i = 0; i < 4; ++i) {
        app.key(GLFW_KEY_F4);
        Adaptive{}.update(r.stats, app.ui);
        paint();
    }
    press(GLFW_KEY_F6);
    require(g.orbit() && app.ui.trial, "trial");
    {
        Game original = g;
        press(GLFW_KEY_TAB);
        require(g.atPanel() && !g.tracking() && !app.menu(), "onboard");
        double clock = g.earth;
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        auto& d = app.ui;
        auto aim = [&](double x, double y) {
            app.mouse(((d.canvasX - Console::width) * .5 + x) * ww / d.canvasX,
                      (Console::top(d.canvasY) + y) * hh / d.canvasY);
        };
        require(d.actions.size() > 14, "console keys");
        for (const auto& action : d.actions)
            require(action.x > 0. && action.y > 0. && action.x + action.w < d.canvasX &&
                        action.y + action.h < d.canvasY,
                    "console touch area");
        clickAction(holdKey + 2);
        require(g.flight.hold == 2, "velocity align");
        advance(480);
        V bore = g.flight.attitude.turn({0., 0., -1.});
        require(bore.Dot(g.course()) > .999 && g.earth - clock > 3.9, "live attitude lock");
        clickAction(holdKey + 1);
        aim(49., 270.);
        require(d.hit() == lever, "thrust grip");
        app.click(GLFW_PRESS);
        aim(48., 179.);
        advance(30);
        require(fabs(g.flight.throttle - .5) < .001, "drag lever");
        aim(49., 45.);
        app.click(GLFW_RELEASE);
        aim(0., 340.);
        require(g.flight.throttle == 1. && d.deck.pressed == 0, "retain throttle");
        advance(30);
        double fuel = g.flight.propellant;
        require(fuel < 9585. && fuel > 9565., "motor flow");
        clickAction(engineCut);
        require(g.flight.throttle == 0., "click engine off");
        clickAction(translationBank);
        aim(955., 85.);
        require(d.hit() == stickKey + 1, "RCS target");
        app.click(GLFW_PRESS);
        Control held = app.input();
        require(held.rcs && held.lift == -1., "down command");
        advance(30, held);
        app.click(GLFW_RELEASE);
        require(!app.input().rcs && g.flight.propellant < fuel && g.flight.propellant > fuel - 1.,
                "release RCS");
        clickAction(angleBank);
        aim(763., 184.);
        app.click(GLFW_PRESS);
        advance(36, app.input());
        app.click(GLFW_RELEASE);
        require(g.flight.omega.z < -.5 && app.input().roll == 0., "roll");
        clickAction(navBank);
        clickAction(holdKey + 8);
        advance(480);
        require(g.flight.attitude.turn({0., 0., -1.}).Dot(rtn(g.orbitState()).normal) < -.999,
                "negative normal");
        clickAction(GLFW_KEY_TAB);
        require(!g.atPanel() && !app.pointer(), "leave console");
        g = original;
        press(GLFW_KEY_TAB);
        clickAction(GLFW_KEY_O);
        require(!g.atPanel() && app.menu(), "console to editor");
        log << "Active cockpit: lever and flow, SAS, translation, roll, negative normal, launch controls OK\n";
    }
    {
        require(app.ui.planning && app.ui.map && app.ui.layer(g) == 8, "open orbit design");
        clickAction(GLFW_KEY_1);
        require(g.flight.plan.count == 2 && g.flight.plan.cost() > 1000., "transfer preview");
        double original = g.flight.plan.burns[0].dv.x;
        clickAction(plotPlus + 1);
        require(g.flight.plan.burns[0].dv.x > original, "prograde step");
        clickAction(plotPick + 1);
        require(app.ui.node == 1, "pick second burn");
        clickAction(GLFW_KEY_DELETE);
        require(g.flight.plan.count == 1, "remove burn");
        clickAction(GLFW_KEY_N);
        require(g.flight.plan.count == 2, "insert burn");
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        auto shift = [&](double ratio) {
            app.mouse((47. + (app.ui.canvasX - 412.) * ratio) * ww / app.ui.canvasX,
                      (app.ui.canvasY - 54.) * hh / app.ui.canvasY);
        };
        shift(.68);
        app.click(GLFW_PRESS);
        shift(.73);
        app.click(GLFW_RELEASE);
        require(std::abs(g.flight.plan.burns[1].time - app.ui.timeSpan * .73) < .01, "burn timeline");
        clickAction(GLFW_KEY_1);
        clickAction(GLFW_KEY_B);
        require(!app.ui.continuous, "reference impulses");
        clickAction(GLFW_KEY_B);
        auto sim = g.flight.project(g.orbitState(), g.system, g.boost);
        require(sim.status == Projection::Clear, "launch windows");
        clickAction(GLFW_KEY_ENTER);
        require(!app.ui.map && g.flight.plan.armed, "arm injection and circularization");
        advance(4200);
        auto el = elements(g.orbitState(), gravityKm(0));
        require(!g.flight.plan.armed && std::abs(el.high - 10371.) < .5 && el.eccentricity < 3.e-5 &&
                    fabs(el.high - elements(sim.after[1], gravityKm(g.system)).high) < .0005,
                "transfer result");
        press(GLFW_KEY_Z);
        press(GLFW_KEY_PERIOD);
        require(g.flight.warp == 1, "warp key");
        press(GLFW_KEY_COMMA);
        press(GLFW_KEY_X);
        require(g.freeLook && g.flight.warp == 0, "inertial orbit view");
        press(GLFW_KEY_X);
        press(GLFW_KEY_F6);
        press(GLFW_KEY_F6);
        log << "Two finite engine firings, timeline drag, budget and circular orbit OK\n";
    }
    {
        // Use the real action registry for both SOI changes, including the
        // gradual texture uploads, instead of teleporting to a lunar view.
        press(GLFW_KEY_O);
        clickAction(GLFW_KEY_5);
        require(app.ui.lunarCourse && g.flight.plan.count == 2, "TLI planner");
        // An unsuccessful solve must not execute the old, still
        // physically valid transfer when Enter is pressed.
        double fuel = g.flight.propellant;
        g.flight.propellant = .01;
        clickAction(GLFW_KEY_5);
        g.flight.propellant = fuel;
        paint();
        require(app.ui.moonError, "failed TLI flagged");
        press(GLFW_KEY_ENTER);
        require(app.ui.planning && !g.flight.plan.armed, "stale TLI inhibited");
        clickAction(GLFW_KEY_5);
        clickAction(plotPlus + 4);
        auto prediction = predictMoon(g, g.flight, true);
        require(prediction.patch.found && fabs(prediction.floor - app.ui.lunarAltitude) < .2,
                "moving Moon aim");
        clickAction(GLFW_KEY_ENTER);
        require(g.flight.transferWarp > 0. && g.flight.plan.armed && !app.menu(), "TLI program");
        int steps = 0;
        auto run = [&](auto live, int stride) {
            while (live() && ++steps < 115000) {
                app.advance({});
                if (steps % stride == 0)
                    paint();
            }
            paint();
        };
        run([&] { return !g.flight.lunar && g.phase == Phase::Space; }, 142);
        require(g.flight.lunar && !g.flight.transferWarp, "lunar gravity");
        press(GLFW_KEY_O);
        clickAction(GLFW_KEY_5);
        require(g.flight.plan.count == 1 && g.flight.plan.cost() > 600., "LOI program");
        clickAction(GLFW_KEY_ENTER);
        // Rendering every 111 physics steps would allow fewer than 33
        // upload slots on the shortest approach. Sample at least 70 frames.
        run([&] { return g.flight.plan.armed; }, 37);
        auto q = elements(g.orbitState(), lunarMu);
        require(q.closed && q.eccentricity < .0005 && fabs(q.low - 1737.4 - prediction.floor) < 1.,
                "lunar parking");
        // An unpaced, offscreen flight can finish before the producer gets
        // enough wall time for the 16 normal strips. Stay in the actual orbit,
        // poll without blocking the draw and keep enforcing the frame budget.
        int arrivalFrames = 0;
        double transferLimit = glfwGetTime() + 5.;
        while (r.lunarTiles.level >= 0 && r.lunarTiles.stream && glfwGetTime() < transferLimit) {
            auto& tiles = r.lunarTiles;
            if (!tiles.stream->poll(false) && !tiles.stream->exhausted()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }
            if (++arrivalFrames > 40)
                break;
            paint();
        }
        log << "Lunar arrival " << arrivalFrames << " pending uploads\n";
        log << "lunar residency level " << r.lunarTiles.level << " uploaded bytes " << r.lunarTiles.offset
            << "\n";
        require(r.lunarTiles.level < 0 && r.lunarTiles.offset == LunarLight::full && r.lunarTiles.handle,
                "lunar stream did not reach full detail");
        press(GLFW_KEY_O);
        clickAction(GLFW_KEY_6);
        require(app.ui.earthCourse && g.flight.plan.count == 1 && g.flight.plan.cost() > 550., "TEI program");
        require(hud.pathPreview.returning() && app.ui.timeSpan > hud.pathPreview.arrival,
                "Earth return timeline");
        auto savedNode = g.flight.plan.burns[0];
        for (double f : {.04, .7, .964}) {
            auto& u = app.ui;
            u.pointerX = (47. + (u.canvasX - 318. - 94.) * f) / u.canvasX;
            u.pointerY = 1. - 54. / u.canvasY;
            paint();
            require(u.hit() == plotTime && std::abs(u.timelineTime() - u.timeSpan * f) < 1.e-6,
                    "hover timeline");
        }
        require(g.flight.plan.burns[0].time == savedNode.time && !g.flight.plan.armed,
                "non-mutating TEI preview");
        clickAction(GLFW_KEY_ENTER);
        run([&] { return g.phase == Phase::Space; }, 134);
        require(g.entering() && !g.flight.lunar && !g.flight.transferWarp && !r.lunarTiles.handle,
                "Earth interface & unload");
        g.descent.warp = 3;
        run([&] { return g.entering(); }, 82);
        require(g.outpost() && g.phase == Phase::Ground, "lunar return touchdown");
        log << "Earth-Moon-Earth: " << q.low - 1737.4 << " km parking, " << g.descent.peakLoad << " g, "
            << g.flight.propellant << " kg left, texture streaming and controls OK\n";
        press(GLFW_KEY_F6);
        press(GLFW_KEY_F6);
    }
    press(GLFW_KEY_M);
    require(app.ui.layer(g) == 2, "Sun & planets");
    {
        const auto e = g.earth, p = g.proper;
        auto& u = app.ui;
        auto point = [&](double f) {
            int w0, h0;
            glfwGetWindowSize(w, &w0, &h0);
            app.mouse((Display::epochStart + (u.canvasX - Display::epochStart - Display::epochEnd) * f) * w0 /
                          u.canvasX,
                      (u.canvasY - 98.) * h0 / u.canvasY);
        };
        point(.117);
        require(u.hit() == chartTime, "time rail hit");
        app.click(GLFW_PRESS);
        point(.641);
        app.click(GLFW_RELEASE);
        paint();
        require(std::abs(u.epochFraction - .641) < .002 && !u.drag && hud.tracks.epoch > e + 135. * 86400. &&
                    e == g.earth && p == g.proper,
                "frozen mission and future orrery");
        press(GLFW_KEY_F);
        require(u.epochFraction == 0. && u.map && !g.deep() && hud.tracks.epoch == e,
                "forecast never initiates a jump");
        press(GLFW_KEY_PERIOD);
        clickAction(chartNow);
        require(u.epochFraction == 0. && u.map, "return to live sky");
        log << "Interactive ephemeris: drag and return to present, no elapsed mission time OK\n";
    }
    {
        auto& u = app.ui;
        const auto sourceFocus=g.focus;
        const bool sourcePortal=u.gatePlot;
        const double angle=u.angle;
        const auto savedPos=g.positionKm();
        const double epoch=g.earth;
        int ww,hh;
        glfwGetWindowSize(w,&ww,&hh);
        auto moveToArc=[&](int body) {
            for(auto& arc:u.ink.lines) {
                if(arc.body!=body)continue;
                const double x=.5*(arc.x+arc.u),y=.5*(arc.y+arc.v);
                if(x<160.||x>u.canvasX-375.||y<100.||y>u.canvasY-185.)continue;
                app.mouse(x*ww/u.canvasX,y*hh/u.canvasY);
                if(!u.hit() && u.ink.orbitAt(x,y)==body)return true;
            }
            return false;
        };
        int target=sourceFocus==5?4:5;
        require(moveToArc(target),"orbital line reachable");
        app.click(GLFW_PRESS);
        require(u.drag&&u.ink.pending==target,"orbit press pending");
        double x=u.pointerX*ww,y=u.pointerY*hh;
        app.mouse(x+35.,y);
        app.mouse(x,y);
        app.click(GLFW_RELEASE);
        require(!u.drag&&u.ink.pending<0&&g.focus==sourceFocus&&!u.detail,"drag on orbit does not select");
        u.angle=angle;
        paint();
        require(moveToArc(target),"line after release");
        app.click(GLFW_PRESS);app.click(GLFW_RELEASE);paint();
        require(g.focus==target&&!u.detail&&u.map&&!g.deep()&&g.earth==epoch&&length(savedPos-g.positionKm())<1.e-5,
                "orbital line changes only destination");
        for(int id=0;id<9;++id){
            bool hit=false;
            for(const auto& box:u.actions)if(box.action==pickBody+id&&box.y<u.canvasY-121.&&box.h==24.&&box.w>24.){
                app.mouse((box.x+box.w*.5)*ww/u.canvasX,(box.y+box.h*.5)*hh/u.canvasY);
                hit|=u.hit()==box.action;
            }
            require(hit,"orbital caption hit region");
        }
        log<<"Direct orbit picking, drag cancellation and nine unobstructed solar labels OK, "
           <<u.ink.lines.size()<<" projected segments\n";
        const double oldTilt=u.incline,oldEpoch=u.epochFraction;
        int poses=0,captions=0,minimum=9,centres=0;
        for(double tilt:{-.18,0.,.083,.291,.561,1.28}){
            for(int j=0;j<12;++j) {
                u.angle=angle+j*.533;
                u.incline=tilt;
                u.epochFraction=j*.087;
                paint();
                int clear=0;
                for(const auto& box:u.actions)if(box.action>=pickBody&&box.action<=pickBody+8&&box.y<u.canvasY-121.&&box.h==24.&&box.w>24.){
                    app.mouse((box.x+box.w*.5)*ww/u.canvasX,(box.y+box.h*.5)*hh/u.canvasY);
                    require(box.x>0.&&box.x+box.w<u.canvasX-296.&&box.y>59.,"overlapping chart panels");
                    if (u.hit()!=box.action)
                        log<<"blocked label "<<box.action<<" "<<box.w<<" x "<<box.h<<" at "<<box.x<<","<<box.y<<" by "<<u.hit()<<" tilt "<<tilt<<" angle "<<u.angle<<"\n";
                    require(u.hit()==box.action,"obstructed solar caption");
                    ++clear;
                }
                for(const auto& box:u.actions)if(box.action>=pickBody&&box.action<=pickBody+8&&box.w==box.h&&box.y<u.canvasY-121.){
                    app.mouse((box.x+box.w*.5)*ww/u.canvasX,(box.y+box.h*.5)*hh/u.canvasY);
                    if (u.hit()!=box.action) log<<"blocked disc "<<box.action<<" by "<<u.hit()<<" tilt "<<tilt<<"\n";
                    require(u.hit()==box.action,"orbit disc centre not selectable");
                    ++centres;
                }
                minimum=std::min(minimum,clear);
                captions+=clear;
                ++poses;
            }
        }
        log<<poses<<" solar projections, "<<centres<<" disc centres, "<<captions<<" clickable captions, fewest in one view "<<minimum<<"\n";
        require(minimum>=8,"solar labels too densely packed");
        u.angle=angle;u.incline=oldTilt;u.epochFraction=oldEpoch;
        g.targetBody(sourceFocus);
        u.gatePlot=sourcePortal;
        paint();
    }
    clickAction(pickMouth);
    require(g.focus == 6 && app.ui.gatePlot, "choose Saturn wormhole");
    clickAction(GLFW_KEY_J);
    require(g.deep() && g.drive.gateTarget && !g.autoNav, "manual route to Saturn");
    press(GLFW_KEY_TAB);
    clickAction(GLFW_KEY_Z);
    require(g.atPanel() && g.flight.hold == 6 && !g.autoNav, "aim without propulsion");
    paint();
    {
        auto p = g.cruisePos;
        auto v = g.cruiseVector;
        Control key;
        app.ui.deck.action(g, cruiseKey + 4, 0., 720.);
        app.ui.deck.input(key);
        require(key.lift < 0., "lateral correction control");
        app.ui.deck.pressed = 0;
        require(length(p - g.cruisePos) < 1.e-8 && length(v - g.cruiseVector) < 1.e-8,
                "pilot command queued only");
    }
    press(GLFW_KEY_TAB);
    press(GLFW_KEY_R);
    require(!g.deep() && g.phase == Phase::Space, "leave manual route at Earth");
    press(GLFW_KEY_M);
    clickAction(GLFW_KEY_2);
    require(g.route == 2 && !app.ui.map && !g.returned && g.toGate, "trial access to red route");
    press(GLFW_KEY_M);
    clickAction(GLFW_KEY_1);
    require(g.route == 1 && !app.ui.map && !g.returned, "trial primary route");
    press(GLFW_KEY_M);
    clickAction(GLFW_KEY_Z);
    require(app.ui.orbitScale == 1, "linear inner orbits");
    require(std::abs(length(hud.tracks.points[4]) * 2. - length(positionOf(4, g.earth)) / au) < 1.e-8,
            "Mars linear radius");
    clickAction(GLFW_KEY_Z);
    require(app.ui.orbitScale == 2, "linear outer orbits");
    require(std::abs(length(hud.tracks.points[8]) * 31. - length(positionOf(8, g.earth)) / au) < 1.e-8,
            "Neptune linear radius");
    clickAction(GLFW_KEY_Z);
    require(app.ui.orbitScale == 0, "compact orrery");
    clickAction(pickBody + 6);
    require(g.focus == 6, "Saturn row");
    clickAction(GLFW_KEY_J);
    require(g.deep() && !g.autoNav && !g.drive.gateTarget && g.focus == 6, "hand-flown planetary navigation");
    {
        auto v = g.cruiseVector, p = g.cruisePos;
        press(GLFW_KEY_O);
        paint();
        require(g.phase == Phase::Space && app.ui.planning && g.flight.plan.count == 1, "orbit handover");
        press(GLFW_KEY_ESCAPE);
        press(GLFW_KEY_J);
        require(g.deep() && length(g.cruisePos - p) < .00002 && length(g.cruiseVector - v) < .000001,
                "return to cruise preserves momentum");
        log << "Manual O/J handover between inertial frames OK\n";
    }
    press(GLFW_KEY_R);
    press(GLFW_KEY_M);
    if (g.focus != 6)
        clickAction(pickBody + 6);
    clickAction(GLFW_KEY_ENTER);
    require(app.ui.layer(g) == 4, "body inspector");
    clickAction(GLFW_KEY_RIGHT_BRACKET);
    require(g.focus == 7, "planet cycle");
    press(GLFW_KEY_ESCAPE);
    clickAction(switchB);
    require(app.ui.layer(g) == 3, "HYG star map");
    clickAction(GLFW_KEY_SLASH);
    app.ui.query = "Vega";
    paint();
    require(app.ui.starMatch >= 0 && cat.stars[app.ui.starMatch].id == 90979, "Vega lookup");
    press(GLFW_KEY_ENTER);
    require(!app.ui.search && app.ui.star >= 0, "recentre");
    app.key(GLFW_KEY_SLASH);
    app.character(U'天');
    app.character(U'狼');
    app.character(U'座');
    app.key(GLFW_KEY_BACKSPACE);
    app.character(U'星');
    press(GLFW_KEY_ENTER);
    require(app.ui.star >= 0 && app.ui.star == cat.lookup("sIRIus"),
            "Chinese alias, backspace and same-frame search");
    press(GLFW_KEY_SLASH);
    app.ui.query = "70666";
    paint();
    press(GLFW_KEY_ENTER);
    require(app.ui.star >= 0 && cat.stars[app.ui.star].id == 70666, "HYG ID lookup");
    clickAction(GLFW_KEY_X);
    auto target = cat.stars[cat.lookup("70666")];
    require(g.freeLook && !app.ui.map &&
                length(g.catalogueAxis(View(g, width, height).z) - unit({target.x, target.z, target.y})) <
                    1.e-6,
            "view the searched source");
    press(GLFW_KEY_X);
    press(GLFW_KEY_M);
    clickAction(switchB);
    clickAction(switchA);
    clickAction(pickBody);
    clickAction(GLFW_KEY_F);
    require(g.deep() && g.autoNav && !app.ui.map, "plot cruise to Sun");
    Control warp;
    warp.wait = true;
    advance(170, warp);
    log << "Sun track beta=" << g.beta() << " gamma=" << g.ratio() << " distance=" << length(g.cruisePos) / au
        << " AU\n";
    require(g.beta() > .85 && g.ratio() > 1.6, "relativistic cruise");
    V course = forward(g.ship.yaw, g.ship.pitch);
    press(GLFW_KEY_X);
    View aft(g, width, height);
    require(g.autoNav && g.freeLook && aft.z.Dot(course) < -.999, "independent rear view");
    require(doppler(g.beta(), aft.z.Dot(course)) < .22, "redshift");
    app.mouse(110., 36.);
    app.mouse(135., 75.);
    require(g.autoNav && length(course - forward(g.ship.yaw, g.ship.pitch)) < 1.e-10,
            "looking changed velocity");
    press(GLFW_KEY_X);
    require(!g.freeLook, "pilot view");
    press(GLFW_KEY_RIGHT_BRACKET);
    g.magnify(60.);
    auto forwardView = View(g, width, height);
    require(g.autoNav && g.sightIndex == 0 && g.magnification == 6. &&
                std::abs(forwardView.sy * 6. - aft.sy) < 1.e-10 &&
                length(g.catalogueAxis(forwardView.z) - g.sightTarget) < 1.e-5,
            "inertial scope compensates for aberration");
    advance(2, warp);
    require(g.autoNav && length(g.catalogueAxis(View(g, width, height).z) - g.sightTarget) < 1.e-5,
            "independent flight guidance");
    g.look(.25, 0.);
    require(g.sightLabel.empty(), "release optical lock");
    press(GLFW_KEY_X);
    require(!g.freeLook && g.magnification == 1., "leave scope");
    log << "Star finder, aberration, named targets and optical zoom OK\n";
    advance(600, warp);
    require(!g.autoNav && g.deep() && length(g.cruisePos) < bodies[0].radiusKm * 4., "arrive at Sun");
    press(GLFW_KEY_R);
    advance(1180, warp);
    require(g.phase == Phase::Space && !g.toGate, "cruise recovery");
    press(GLFW_KEY_M);
    clickAction(GLFW_KEY_G);
    require(app.ui.lunar && app.ui.layer(g) == 2, "Earth-Moon frame");
    clickAction(pickBody + moonId);
    require(g.focus == moonId, "lunar row");
    clickAction(GLFW_KEY_ENTER);
    require(app.ui.layer(g) == 4, "lunar inspector");
    clickAction(GLFW_KEY_F);
    require(g.deep() && g.autoNav && g.focus == moonId, "lunar transfer start");
    for (int j = 0; j < 3300 && g.autoNav; ++j) {
        app.advance({});
        if (j % 48 == 0)
            paint();
    }
    paint();
    require(g.deep() && !g.autoNav && length(g.cruisePos - positionOf(moonId, g.earth)) < 4900.,
            "lunar arrival");
    require(r.stats.celestialBodies > 0 && r.stats.celestialBodies < 10, "celestial culling");
    log << "Lunar arrival " << length(g.cruisePos - positionOf(moonId, g.earth)) << " km, "
        << r.stats.celestialBodies << "/10 bodies submitted\n";
    press(GLFW_KEY_M);
    require(app.ui.lunar, "restore lunar page");
    press(GLFW_KEY_J);
    require(!app.ui.map, "J from map");
    advance(80, warp);
    if (g.deep())
        log << "Lunar return target " << g.focus << " auto " << g.autoNav << " centre distance "
            << length(g.cruisePos - positionOf(3, g.earth)) << " speed " << g.velocity << " warp "
            << g.drive.active << "\n";
    require(!g.deep() && g.phase == Phase::Space, "lunar recovery");
    press(GLFW_KEY_F6);
    press(GLFW_KEY_F6);
    log << "Planet selection by click, HYG queries, solar approach and return OK\n";
    double dx = 0, dy = 0;
    require(View(g, width, height).project(g.aimingPoint(), dx, dy) && std::abs(dx) < 1.e-6 &&
                std::abs(dy) < 1.e-6,
            "off-centre approach");
    press(GLFW_KEY_F);
    require(g.deep() && g.drive.gateTarget, "Saturn navigation from orbit");
    press(GLFW_KEY_TAB);
    clickAction(GLFW_KEY_2);
    require(g.drive.gear == 1, "select second drive range");
    clickAction(GLFW_KEY_4);
    require(g.drive.gear == 3, "select full drive range");
    press(GLFW_KEY_TAB);
    for (int i = 0; i < 4; i++)
        press(GLFW_KEY_PERIOD);
    for (int i = 0; i < 70 && !g.transit(); i++)
        advance(48);
    require(g.transit() && !g.system && !g.trips, "trial entrance");
    for (int i = 0; i < 70 && g.transit(); i++)
        advance(48);
    require(g.system == 1, "trial transit");
    {
        auto handoff = std::make_unique<Game>(g);
        press(GLFW_KEY_M);
        require(app.ui.map && app.ui.layer(g) == 2, "Echo chart");
        if (g.focus != 9)
            clickAction(pickBody + 9);
        clickAction(GLFW_KEY_PAGE_UP);
        require(g.drive.ring == 5, "larger ring");
        clickAction(GLFW_KEY_J);
        require(g.deep() && !g.autoNav && g.focus == 9, "manual patrol");
        press(GLFW_KEY_TAB);
        clickAction(GLFW_KEY_PAGE_DOWN);
        require(g.drive.ring == 4 && g.atPanel(), "smaller ring");
        auto trackingHole = [&] {
            View view(g, width, height);
            require(g.freeLook && !g.atPanel() && view.spherical && view.z.Dot(g.shadowCone().axis) > .99999,
                    "track aberrated shadow");
        };
        press(GLFW_KEY_H);
        trackingHole();
        press(GLFW_KEY_X);
        press(GLFW_KEY_F);
        auto follow = [&] {
            for (int i = 0; i < 4; i++)
                press(GLFW_KEY_PERIOD);
            for (int i = 0; i < 160 && g.autoNav; i++)
                advance(32);
        };
        follow();
        require(!g.autoNav && g.deep() && std::abs(length(g.cruisePos) - g.orbitTarget()) < 3. &&
                    std::abs(g.ratio() - 1.3381681371392) < .00001,
                "circular arrival");
        press(GLFW_KEY_H);
        trackingHole();
        for (int i = 0; i < 4; i++)
            press(GLFW_KEY_PERIOD);
        double t0 = g.earth, tau0 = g.proper;
        advance(322);
        trackingHole();
        require(g.earth > t0 + 8000. && std::abs((g.earth - t0) / (g.proper - tau0) - g.ratio()) < .0002,
                "orbital clock while observing");
        press(GLFW_KEY_X);
        press(GLFW_KEY_R);
        follow();
        require(!g.deep() && g.phase == Phase::Space, "recover near Night Sea");
        log << "Echo horizon chart, manual handoff, 6.25 M rendezvous, optical tracking and return OK\n";
        g = *handoff;
        paint();
    }
    press(GLFW_KEY_L);
    require(g.approach.requested && g.autoNav, "request low approach");
    for (int j = 0; j < 75 && g.phase == Phase::Space; ++j)
        advance(36);
    require(g.lowFlight() && g.luna.program == Lander::Hand && g.tracking(), "low manual hand-off");
    press(GLFW_KEY_V);
    press(GLFW_KEY_TAB);
    clickAction(GLFW_KEY_G);
    require(g.luna.program == Lander::Retrograde, "landing horizontal brake");
    clickAction(GLFW_KEY_F);
    require(g.luna.program == Lander::Guide, "approach toggled");
    press(GLFW_KEY_TAB);
    press(GLFW_KEY_V);
    Control finalTime;
    finalTime.wait = true;
    for (int j = 0; j < 108 && g.lowFlight() && !g.luna.crash; ++j)
        advance(36, finalTime);
    require(g.phase == Phase::Ground && flat(g.pad(), pads[1]) < .3 && g.touchdownHold, "landing at first island");
    advance(1);
    require(r.background.hemisphere && r.background.samples >= 1024, "coastal HDR reflection cache");
    press(GLFW_KEY_R);
    Control toward;
    toward.move = -1.;
    advance(62, toward);
    press(GLFW_KEY_G);
    require(g.lowFlight() && g.luna.seated, "VTOL from rock");
    press(GLFW_KEY_Z);
    advance(355);
    require(g.lowFlight() && !g.luna.seated && g.luna.radar.speed.y > 3., "pilot full power");
    press(GLFW_KEY_F);
    for (int j = 0; j < 108 && g.lowFlight(); ++j)
        advance(22, finalTime);
    require(g.phase == Phase::Space && g.flight.valid, "away departure");
    r.background.seen = glfwGetTime() - 7.;
    advance(1);
    require(!r.background.hemisphere && !r.background.target && !r.background.samples,
            "out of water reflection cache release");
    log << "Night Sea direct hand-off and cockpit brake, landing and pilot lift confirmed. Propellant "
        << g.flight.propellant << " kg\n";
    press(GLFW_KEY_F5);
    press(GLFW_KEY_F6);
    require(!g.orbit() && !app.ui.trial && g.stage == 0 && g.earth == before, "restored original game");
    Game saved;
    require(saved.load(app.path) && saved.stage == 0, "trial overwrote normal slot");
    press(GLFW_KEY_L);
    for (int i = 0; i < 3; i++)
        walk(nodes[i].pos);
    walk(fabricator);
    require(g.factory && app.ui.table.selection == 0, "station UI");
    auto material = g.work.store.mass();
    clickAction(workStep + 4);
    clickAction(workDrive + 1);
    require(app.ui.table.boost && g.stage == 0, "Inspect future engine");
    press(GLFW_KEY_ENTER);
    require(g.stage == 0 && app.ui.table.selection == 0 && material == g.work.store.mass(),
            "Preview cannot skip assembly");
    clickAction(GLFW_KEY_1);
    require(g.factory && g.stage == 1 && app.ui.table.selection == 1, "Advance to quad");
    clickAction(GLFW_KEY_1);
    press(GLFW_KEY_C);
    require(g.mode == Mode::Car, "car");
    Control drive;
    drive.move = 1;
    advance(180, drive);
    press(GLFW_KEY_C);
    press(GLFW_KEY_V);
    require(g.mode == Mode::Drone, "drone");
    drive.lift = 1;
    advance(305, drive);
    press(GLFW_KEY_V);
    require(g.relay.episodes > 0, "courier did not train");
    press(GLFW_KEY_L);
    walk(nodes[3].pos);
    walk(nodes[4].pos);
    walk(fabricator);
    press(GLFW_KEY_1);
    press(GLFW_KEY_1);
    clickAction(workDrive + 1);
    require(g.stage == 4 && app.ui.table.boost, "Review uprated feed");
    double reserve = g.work.store.mass() - plans[4].bill(true).mass();
    clickAction(GLFW_KEY_2);
    require(std::abs(g.work.store.mass() - reserve) < 1.e-6, "Fabricator mass balance");
    require(g.stage == 5 && g.boost, "assembly");
    log << "manufacturing and both remotes OK\n";
    auto voyage = [&](int target) {
        walk(pads[g.system] + V(0, 0, 2));
        if(!g.system){
            require(g.powered()&&g.launch.guided&&!g.launch.running,"ground transfer");
            press(GLFW_KEY_SPACE);
            for(int i=0;i<3;i++)press(GLFW_KEY_PERIOD);
            for(int j=0;j<18000&&g.powered();++j){
                app.advance({});
                if(j%180==0)paint();
            }
            require(g.launch.level==1,"upper stage reached on voyage");
        }
        advance(745);
        require(g.orbit(), "takeoff");
        if (target == 2) {
            press(GLFW_KEY_M);
            clickAction(GLFW_KEY_2);
            require(g.route == 2 && !app.ui.map, "second route");
        }
        press(GLFW_KEY_F);
        if (g.deep())
            for (int i = 0; i < 4; i++)
                press(GLFW_KEY_PERIOD);
        for (int i = 0; i < 120 && !g.transit(); i++)
            advance(48);
        advance(61);
        require(g.transit() && g.system != target && g.vibration() > 0., "throat animation");
        press(GLFW_KEY_M);
        require(!app.ui.map && g.transit(), "throat controls");
        press(GLFW_KEY_F5);
        double throatTime = g.duration;
        advance(182);
        press(GLFW_KEY_F9);
        require(g.transit() && g.duration == throatTime, "saved inside throat");
        for (int i = 0; i < 75 && g.transit(); i++)
            advance(48);
        require(g.system == target && g.orbit(), "wormhole transit");
        press(GLFW_KEY_F5);
        double saved = g.proper;
        advance(30);
        press(GLFW_KEY_F9);
        require(g.proper == saved && g.system == target, "in-flight restore");
        press(GLFW_KEY_F);
        if (g.deep()) {
            for (int i = 0; i < 4; i++)
                press(GLFW_KEY_PERIOD);
            for (int i = 0; i < 155 && g.deep(); i++)
                advance(48);
            require(g.phase == Phase::Space && !g.system, "Saturn to Earth");
            press(GLFW_KEY_F);
        }
        advance(1790);
        require(g.mode == Mode::Foot && g.phase == Phase::Ground && g.system == target, "landing");
        log << "landed at " << target << ", trips " << g.trips << "\n";
    };
    voyage(1);
    press(GLFW_KEY_M);
    require(app.ui.layer(g) == 5, "no surface data before deployment");
    press(GLFW_KEY_G);
    require(app.ui.layer(g) == 5 && !app.ui.forecast, "forecast must require a satellite");
    clickAction(GLFW_KEY_H);
    advance(360);
    app.ui.zoomChart(g, 16.);
    paint();
    require(app.ui.layer(g) == 5 && !app.ui.alternate && !app.ui.siteKnown(g), "no zoom prior to local pass");
    press(GLFW_KEY_HOME);
    advance(648);
    require(!g.mapped() && g.satellites[1] > 8., "mapping delay");
    app.ui.zoomChart(g, 16.);
    paint();
    require(app.ui.layer(g) == 1 && app.ui.siteKnown(g) && !g.mapped(),
            "landing site resolves during partial survey");
    app.ui.zoomChart(g, -16.);
    require(app.ui.layer(g) == 5 && !app.ui.alternate, "satellite in progress after local inspection");
    press(GLFW_KEY_HOME);
    advance(1160);
    require(g.mapped() && app.ui.layer(g) == 0, "reveal terrain after survey");
    app.ui.zoomChart(g, 10.);
    paint();
    require(app.ui.layer(g) == 1, "satellite globe to coast");
    app.ui.zoomChart(g, -16.);
    paint();
    require(app.ui.layer(g) == 0, "coast to surveyed globe");
    clickAction(switchB);
    advance(166);
    require(app.ui.layer(g) == 1, "island relief");
    clickAction(GLFW_KEY_G);
    require(app.ui.layer(g) == 7, "tide forecast");
    {
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        double start = g.proper, reference = g.earth;
        auto move = [&](double fraction) {
            auto& ui = app.ui;
            app.mouse(ww * (76. + (ui.canvasX - 470.) * fraction) / ui.canvasX,
                      hh * (ui.canvasY - 171.) / ui.canvasY);
        };
        move(.2);
        app.click(GLFW_PRESS);
        move(.5);
        app.click(GLFW_RELEASE);
        paint();
        require(std::abs(app.ui.fraction - .5) < 1.e-7 && g.proper == start && g.earth == reference,
                "preview changed time");
        auto delay = g.ocean().period * app.ui.fraction;
        Tide expected = tideAt(g.nightTime() + delay);
        clickAction(GLFW_KEY_ENTER);
        require(!app.ui.map && g.proper == start + delay && g.earth == reference + delay * g.ratio(),
                "forecast wait clocks");
        require(std::abs(g.ocean().height - expected.height) < .0001 &&
                    std::abs(g.ocean().until - expected.until) < .0001,
                "forecast and simulation mismatch");
        log << "Tidal forecast +" << delay / 3600. << " local hours, +" << (g.earth - reference) / 3600.
            << " Earth hours: " << expected.height + 16. << " m, " << g.ocean().amplitude << " m crest OK\n";
    }
    press(GLFW_KEY_M);
    clickAction(switchB);
    clickAction(GLFW_KEY_Y);
    require(!app.ui.map && std::abs(g.ocean().until - 12.) < 1.e-5, "jump to wave");
    advance(1512);
    require(g.system == 1 && g.mode == Mode::Foot, "safe on ridge");
    log << "Unmapped surface, satellite deployment, contour map and high wave OK\n";
    Control wait;
    wait.wait = true;
    advance(120, wait);
    require(g.earth - g.proper > 550., "clock differential");
    walk(beacon);
    if(g.wash.free){
        if(g.waterAt(pads[1])>-.55) press(GLFW_KEY_Y);
        press(GLFW_KEY_R);
        require(!g.wash.free && flat(g.pad(),pads[1])<.001,"recover after accelerated storm");
    }
    voyage(0);
    walk(fabricator);
    require(g.returned, "delivery");
    voyage(2);
    require(!g.mapped() && g.satellites[1] >= scanTime, "mapping persists per system");
    press(GLFW_KEY_H);
    advance(2170);
    press(GLFW_KEY_M);
    press(GLFW_KEY_TAB);
    advance(162);
    require(app.ui.layer(g) == 1, "red planet relief");
    verifyPanning();
    press(GLFW_KEY_M);
    for (int j = 0; j < 3; j++)
        walk(surveySite(j));
    require(g.survey == 3, "survey");
    voyage(0);
    press(GLFW_KEY_F5);
    Game restored;
    require(restored.load(app.path) && restored.trips == 4 && restored.survey == 3, "final save");
    require(minTiles > 0 && maxTiles > 0 && maxTiles < maxActive, "terrain culling");
    require(restored.scanned == g.scanned && restored.scanned > 556., "lost clock survey");
    log << "Red Plain terrain " << minTiles << "-" << maxTiles << "/" << maxActive
        << " patches on foot, none in orbit\n";
    auto clockBefore = g.earth;
    press(GLFW_KEY_ESCAPE);
    clickAction(GLFW_KEY_HOME);
    require(app.ui.title && app.ui.hasSave && !app.ui.paused && restored.load(app.path) && restored.trips == 4,
            "dock at main menu with intact save");
    clickAction(GLFW_KEY_E);
    require(app.ui.trial && app.ui.exploring && !app.ui.title && g.earth != clockBefore, "free exploration from existing game");
    auto exploration=app.explorationSlot();
    require(exploration!=app.path&&!fs::exists(exploration),"unique exploration slot");
    require(g.takeWheel({g.traffic.vehicle(2)}),"transfer before exploration save");
    auto key=g.traffic.fleet.current.key;
    advance(19);
#include "MapMove.inl"
    auto placed=g.car.pos;
    double at=g.earth;
    press(GLFW_KEY_ESCAPE);
    clickAction(GLFW_KEY_F5);
    require(!app.ui.paused && app.ui.hasExploration && fs::exists(exploration),"manual exploration checkpoint");
    press(GLFW_KEY_C);
    advance(6);
    app.store(false);
    press(GLFW_KEY_F6);
    require(!app.ui.exploring && app.ui.title,"leave free world");
    clickAction(GLFW_KEY_E);
    press(GLFW_KEY_ESCAPE);
    clickAction(GLFW_KEY_F9);
    require(!app.ui.paused && g.mode==Mode::Car && g.traffic.fleet.aboard && g.freeDrive &&
            g.traffic.fleet.current.key==key && g.earth==at && length(g.car.pos-placed)<.02,
            "reopen exact free vehicle");
    require(restored.load(app.path)&&restored.earth==clockBefore&&restored.trips==4,"free mode changed voyage");
    fs::remove(exploration);
    log<<"Exploration slot, ride, manual resume and survival isolation OK\n";
    press(GLFW_KEY_F6);
    clickAction(GLFW_KEY_ENTER);
    require(!app.ui.trial && !app.ui.title && g.earth == clockBefore && g.trips == 4,
            "continue after temporary scenario");
    log << "Settings and main menu restore OK\n";
    fs::remove(app.path);
    glFinish();
    checkGL("playtest end");
    log << "PASS " << frames << " rendered frames, delta " << g.earth - g.proper << " s\n";
}
