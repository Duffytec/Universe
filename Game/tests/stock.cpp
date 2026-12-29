#include "ArtInput.h"
#include "Stock.h"
#include "Scene.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace tide;
namespace {
bool rejects(const std::string& record) {
    std::istringstream input(record, std::ios::binary);
    stockmesh::Reader r;
    try {
        r.open(input);
        r.next(input);
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}
} // namespace
int main(int argc, char** argv) {
    auto path =
        (argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("Game/data")) / "vehicles.bin";
    ArtInput in(path);
    stockmesh::Reader r;
    auto start = std::chrono::steady_clock::now();
    r.open(in);
    if (!r.file.packed() || r.file.count != FirstDesign - firstVehicle)
        return 1;
    size_t vertices = 0, faces = 0, far = 0, maximum = 0, first = 0;
    for (int i = firstVehicle; i < FirstDesign; ++i) {
        r.next(in);
        if (i == firstVehicle)
            first = size_t(in.tellg());
        auto m = r.current;
        if (std::strcmp(m.name, vehicleInfo[i - firstVehicle].name))
            return 2;
        if (i >= StreetShop && i <= StreetDepot) {
            if (m.far < 30 || m.medium < m.far || m.medium > m.close * .2)
                return 3;
            far += m.far / 3;
        }
        vertices += m.count;
        faces += m.close / 3;
        maximum = std::max(maximum, r.vertices.capacity() + r.indices.capacity() * 2 + r.scratch.capacity());
    }
    auto time = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
    if (!in.ignore(std::streamsize(r.file.textureBytes())) || size_t(in.gcount()) != r.file.textureBytes() ||
        in.peek() != EOF)
        return 4;
    ArtInput records(path);
    std::string bytes(first, '\0');
    records.read(bytes.data(), std::streamsize(first));
    for (size_t i : {size_t(0), sizeof(stockmesh::Header), first - 1})
        if (!rejects(bytes.substr(0, i)))
            return 5;
    for (size_t at : {size_t(0), size_t(4), sizeof(stockmesh::Header) + 24,
                      sizeof(stockmesh::Header) + sizeof(stockmesh::Record)}) {
        auto bad = bytes;
        std::memset(bad.data() + at, 255, 4);
        if (!rejects(bad))
            return 6;
    }
    std::cout << r.file.count << " objects, " << vertices << " vertices, " << faces << " close triangles, "
              << far << " distant building triangles, " << maximum << " working bytes, " << time.count()
              << " ms\n";
    return 0;
}
