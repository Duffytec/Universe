#include "ArtInput.h"
#include "CockpitGlove.h"
#include "Steering.h"
#include "Stock.h"
#include <iostream>
#include <stdexcept>
#include <cstring>
using namespace tide;
namespace {
constexpr Shape wheels[] = {ApexHand,     HybridHand,  SaloonHand,   EstateHand, ScoutHand,
                            CargoVanHand, MinibusHand, FastbackHand, CityCarHand};
using Mesh = std::vector<V>;
void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Driving glove regression");
}
std::array<Mesh, Game::coachCount> read(const std::filesystem::path& data) {
    std::array<Mesh, Game::coachCount> out;
    ArtInput file(data / "vehicles.bin");
    stockmesh::Reader r;
    r.open(file);
    for (int i = firstVehicle; i < FirstDesign; ++i) {
        r.next(file);
        for (int k = 0; k < Game::coachCount; ++k)
            if (i == wheels[k]) {
                const auto& part = stock(wheels[k]);
                for (size_t j = 0; j < r.current.close; ++j) {
                    int16_t xyz[3];
                    std::memcpy(xyz, r.vertices.data() + r.indices[j] * stockmesh::stride, 6);
                    V p(xyz[0] * part.span.x, xyz[1] * part.span.y, xyz[2] * part.span.z);
                    out[k].push_back(p / 65534.);
                }
            }
    }
    return out;
}
// Distance from the hand centre to the imported triangle surface, after
// undoing the hub rotation. A bounding sphere would miss a flattened rim.
double surface(const Mesh& mesh, V p) {
    double best = 1.;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        V a = mesh[i] - p, b = mesh[i + 1] - p, c = mesh[i + 2] - p;
        V n = (b - a).Cross(c - a);
        double m = n.Dot(n);
        if (m <= 1.e-19)
            continue;
        double d = n.Dot(a);
        if (d * d > best * m)
            continue;
        auto edge = [&](V a, V b) {
            V u = b - a;
            V q = a - u * saturate(a.Dot(u) / u.Dot(u));
            best = std::min(best, q.Dot(q));
        };
        if (a.Cross(b).Dot(n) >= 0. && b.Cross(c).Dot(n) >= 0. && c.Cross(a).Dot(n) >= 0.)
            best = std::min(best, d * d / m);
        else {
            edge(a, b);
            edge(b, c);
            edge(c, a);
        }
    }
    return sqrt(best);
}
} // namespace
int main(int argc, char** argv) {
    require(argc == 2);
    auto meshes = read(argv[1]);
    std::vector<Vertex> left, right;
    cockpitGlove(left, -1);
    cockpitGlove(right, 1);
    require(left.size() == right.size() && left.size() % 3 == 0 && left.size() < 6000);
    for (auto* part : {&left, &right})
        for (auto v : *part) {
            require(v.p.GetSquaredLength() < .25);
            require(std::abs(v.n.GetSquaredLength() - 1.) < 1.e-5);
        }
    std::vector<Vertex> jacket;
    cockpitSleeve(jacket);
    require(jacket.size() > 300 && jacket.size() <= 2400);
    for (auto& v : jacket)
        require(v.p.GetSquaredLength() < .64 && std::abs(v.n.GetSquaredLength() - 1.) < 1.e-5);
    double far = 0., step = 0., arm = 0.;
    int poses = 0;
    for (int k = 0; k < MotorSkin::Bike; ++k) {
        Game g;
        MotorSkin skin = MotorSkin{}.fitted(k, V(1.));
        g.coach = skin.model;
        g.traffic.fleet.current = skin;
        V eye = skin.sealed() ? V{} : g.driverEye() - g.car.pos;
        for (int s : {-1, 1}) {
            V before{};
            for (int j = -125; j <= 125; ++j) {
                double steer = .623 * j / 125.;
                auto rim = skin.sealed() ? Steering::utility(skin, steer)
                                         : Steering::road(g.coach, stock(wheels[g.coach]).centre, steer);
                auto h = rim.hold(s);
                auto palm = Quaternion::axis(rim.normal * (-rim.turn)).turn(h.palm - rim.hub);
                require(h.side.Cross(h.along).Dot(h.back) > .99999);
                far = std::max(far, surface(meshes[rim.rim], palm));
                V wrist = h.wrist(s), elbow = Steering::elbow(eye, wrist, s);
                require(std::abs(length(elbow - wrist) - .292) < 1.e-5 && palm.GetSquaredLength() < .065);
                require((h.palm.x - rim.hub.x) * s > .061);
                require(length((wrist - elbow).Cross(eye - wrist)) > .006);
                arm = std::max(arm, length(eye + V(.194 * s, -.194, .081) - elbow));
                if (j > -125)
                    step = std::max(step, length(wrist - before));
                before = wrist;
                ++poses;
            }
        }
    }
    std::cout << std::unitbuf << poses << " grips, max " << far << " m to wheel surface, upper " << arm
              << " m, wrist step " << step << " m, gloves " << left.size() * 2 / 3 << " triangles\n";
    require(far < .024 && step < .022 && arm < .42);
}
