{
    // Independent high-accuracy reference. The GPU integrates the decoupled
    // Mino equations in u and a vector on a rotating sphere. Here use the
    // null Hamiltonian in the original global chart, with affine steps.
    struct State {
        V x, p;
        State add(const State& d, double h) const { return {x + d.x * h, p + d.p * h}; }
    };
    auto turn = [](V v) { return V(v.z, 0., -v.x); };
    struct Image {
        V star;
        std::array<V, 2> hit{};
        int count = 0;
    };
    auto trace = [&](const EchoObserver& f, V ray, V disk) {
        State src{f.normal * f.radius, f.stretch(ray)};
        const double a = f.a, aa = a * a;
        double l = turn(src.x).Dot(src.p);
        double E = -f.lapse + f.drag * l;
        auto derivative = [&](const State& s) {
            double r = length(s.x), rr = r * r;
            V n = s.x / r;
            double sigma = rr + aa * n.y * n.y;
            double pr = n.Dot(s.p), q = ((rr + aa) * E - a * l) / (rr - 2. * r + aa);
            V tangent = s.p - n * pr;
            V v = n * ((rr - 2. * r + aa) * pr) + tangent * rr + turn(s.x) * (a * (q - E));
            V g = (n * ((r - 1.) * pr * pr - 2. * E * r * q + (r - 1.) * q * q + r * tangent.Dot(tangent)) +
                   tangent * ((aa - 2. * r) * pr / r) - turn(s.p) * (a * (q - E)) -
                   (V(0., 1., 0.) - n * n.y) * (aa * E * E * n.y / r));
            return State{v / sigma, -g / sigma};
        };
        Image image{};
        for (int i = 0; i < 6200; ++i) {
            double dt = .0047 * length(src.x);
            State b = derivative(src), c = derivative(src.add(b, .5 * dt)), d = derivative(src.add(c, .5 * dt)),
                  e = derivative(src.add(d, dt));
            State next = src.add({b.x + e.x + (c.x + d.x) * 2., b.p + e.p + (c.p + d.p) * 2.}, dt / 6.);
            double h = src.x.Dot(disk), k = next.x.Dot(disk);
            if (h * k < 0. && image.count < 2)
                image.hit[image.count++] = mix(src.x, next.x, h / (h - k));
            if (length(next.x) > 3800.) {
                image.star = unit(next.p);
                break;
            }
            if (length(next.x) < 1.92)
                break;
            src = next;
        }
        return image;
    };
    constexpr int w0 = Render::KerrAtlas::width, h0 = Render::KerrAtlas::height;
    std::vector<float> data(size_t(w0) * h0 * 8);
    int rays = 0, nodes = 0, lost = 0, good = 0, bad = 0;
    double diskWorst = 0., worst = 0., squared = 0.;
    Random rng{0xc17e9ab9u};
    for (auto pair : {V{3.25, 0., 0.}, V{4.5, -.72, 0.}, V{6.25, 0., 0.}, V{8., .994, 0.}, V{12., 0., 0.},
                      V{35., .1, 0.}}) {
        double mu = pair.y;
        V radial = {sqrt(1. - mu * mu), mu, 0.};
        viewer.cruisePos = radial * (pair.x * massKm);
        EchoObserver f(viewer.cruisePos);
        r.selectSky(viewer, .001);
        bindRays(r.nullOrbits);
        glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_FLOAT, data.data());
        checkGL("Kerr path readback");
        for (int i = 0; i < 155; ++i) {
            int x = 1 + int(rng.next() * (w0 - 1)), y = int(rng.next() * h0);
            const float* light = &data[4 * (x + y * w0)];
            const float* node = light + w0 * h0 * 4;
            double az = (y + .5) * 2. * pi / h0;
            double edge = CriticalCurve(f, sin(az)).angle;
            double p = (x + .5) / w0 - .25;
            double theta = edge + (p < 0. ? -edge * 16. : (pi - edge) * (16. / 9.)) * p * p;
            if (std::abs(theta - edge) < .006)
                continue;
            V ray = (f.east * sin(az) + radial.Cross(f.east) * cos(az)) * sin(theta) - radial * cos(theta);
            auto hit = trace(f, ray, r.lightPaths.disk);
            V star{light[0], light[1], light[2]};
            ++rays;
            if ((length(hit.star) > .5) != (length(star) > .5))
                ++lost;
            if (length(star) > .5 && length(hit.star) > .5) {
                double error = acos(std::clamp(unit(star).Dot(hit.star), -1., 1.)) * 180. / pi;
                worst = std::max(worst, error);
                squared += error * error;
                ++good;
            }
            for (int k = 0; k < 2; ++k) {
                const V pt = hit.hit[k];
                double r0 = length(pt);
                V observed{node[k * 2], 0., node[k * 2 + 1]};
                double u = length(observed);
                bool visible = r0 > 3.82 && r0 < 11.20;
                if (!visible && !(u > 1. / 11.15 && u < 1. / 3.85))
                    continue;
                if (u <= 0. || r0 <= 0.) {
                    ++bad;
                    continue;
                }
                double error = std::abs(1. / (u * r0) - 1.) + length(unit(observed) - unit(V(pt.x, 0., pt.z)));
                diskWorst = std::max(diskWorst, error);
                ++nodes;
            }
        }
    }
    log << "Kerr comparison " << rays << " rays, " << good << " escaped, " << lost
        << " capture mismatches. Sky worst " << worst << " deg, RMS " << sqrt(squared / std::max(good, 1))
        << " deg. " << nodes << " luminous nodes, " << bad
        << " missing or invented, worst combined fractional and directional error " << diskWorst << "\n";
    require(rays >= 800 && good >= 400 && !lost && worst < .25 && nodes >= 180 && !bad && diskWorst < .01,
            "Kerr geodesics on GPU");
}
