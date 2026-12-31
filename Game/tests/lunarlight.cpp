#include "LunarLight.h"
#include "Regolith.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<uint8_t>;
namespace {
void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Lunar atlas stream regression");
}
struct Temporary {
    fs::path file;
    Temporary()
        : file(fs::temp_directory_path() /
               ("universe-luna-" + std::to_string(Clock::now().time_since_epoch().count()) + ".bin")) {}
    void save(const Bytes& data) const {
        std::ofstream f(file, std::ios::binary);
        f.write(reinterpret_cast<const char*>(data.data()), data.size());
        f.close();
        require(bool(f));
    }
    ~Temporary() {
        std::error_code ec;
        fs::remove(file, ec);
    }
};
Bytes verify(const fs::path& path, const uint8_t* elevation) {
    auto start = Clock::now();
    LunarLight stream(path, elevation);
    // Rebuild the historical layer-major file by the actual GL destinations,
    // not by the new order of the packets.
    std::array<size_t, 13> levelOffset{};
    std::array<std::array<int, 3>, 13> rows{};
    size_t all = 0;
    for (int l = 12; l >= 0; --l) {
        levelOffset[l] = all;
        all += 3 * LunarLight::blockBytes(4096 >> l, std::max(1, 2048 >> l));
    }
    require(all == LunarLight::full);
    Bytes atlas(all);
    size_t uploaded = 0, peak = 0;
    int count = 0, l = 12;
    while (auto packet = stream.poll(true)) {
        require(stream.poll(false) == packet);
        peak = std::max(peak, packet->size);
        require(packet->size > 0 && packet->size <= LunarLight::budget);
        ++count;
        size_t bytes = 0;
        for (int i = 0; i < packet->count; ++i) {
            auto& s = packet->spans[i];
            require(l >= 0 && s.level == l && s.layer >= 0 && s.layer < 3);
            require(s.w == (4096 >> l) && s.h == std::max(1, 2048 >> l));
            require(s.y == rows[l][s.layer] && s.rows == std::min(s.h - s.y, 128) && s.rows > 0);
            require(s.offset == bytes && s.size == LunarLight::blockBytes(s.w, s.rows));
            bytes += s.size;
            require(bytes <= packet->size);
            size_t dst =
                levelOffset[l] + s.layer * LunarLight::blockBytes(s.w, s.h) + LunarLight::blockBytes(s.w, s.y);
            require(dst + s.size <= all);
            std::memcpy(atlas.data() + dst, packet->pixels.data() + s.offset, s.size);
            rows[l][s.layer] += s.rows;
            if (s.layer == 2 && s.y + s.rows == s.h) {
                require(rows[l][0] == s.h && rows[l][1] == s.h);
                --l;
            }
        }
        require(bytes == packet->size);
        uploaded += bytes;
        stream.consume();
    }
    require(l == -1 && stream.exhausted() && uploaded == all && count == 33);
    auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    // Golden raw data, SHA-256 32196e9b...45d5899. FNV-1a over every byte.
    uint64_t hash = 14695981039346656037ull;
    for (uint8_t v : atlas)
        hash = (hash ^ v) * 1099511628211ull;
    require(hash == 0x0ff3a022f2863b22ull);
    std::cout << count << " packets, peak " << peak << ", exact " << uploaded << " bytes in " << elapsed
              << " ms\n";
    return atlas;
}
size_t partial(const fs::path& file, const uint8_t* map) {
    LunarLight stream(file, map);
    size_t bytes = 0;
    while (auto p = stream.poll(true)) {
        bytes += p->size;
        stream.consume();
    }
    require(stream.exhausted());
    return bytes;
}
} // namespace
int main(int argc, char** argv) try {
    require(argc == 2);
    fs::path root(argv[1]);
    auto path = root / "selene.bin";
    mapAltimeter(root);
    auto map = lolaBlocks();
    auto atlas = verify(path, map);
    Temporary temp;
    temp.save(atlas);
    require(verify(temp.file, nullptr) == atlas);
    if (fs::file_size(path) == LunarLight::full)
        return 0;
    require(fs::file_size(path) < 10u * 1024u * 1024u);
    require(partial(path, nullptr) == 0);
    Bytes packed(fs::file_size(path));
    std::ifstream f(path, std::ios::binary);
    require(bool(f.read(reinterpret_cast<char*>(packed.data()), packed.size())));
    for (size_t offset : {size_t(0), size_t(9), packed.size() / 2, packed.size() - 1}) {
        packed[offset] ^= 1;
        temp.save(packed);
        packed[offset] ^= 1;
        auto n = partial(temp.file, map);
        require(n < LunarLight::full && (offset > 9 || n == 0));
    }
    packed.resize(packed.size() - 7);
    temp.save(packed);
    require(partial(temp.file, map) == LunarLight::full - LunarLight::budget);
    packed.resize(9);
    temp.save(packed);
    require(partial(temp.file, map) == 0);
    int cancellations = 0;
    for (int round = 0; round < 3; ++round) {
        for (int n : {0, 1, 3, 12, 17, 22, 32}) {
            LunarLight stream(path, map);
            for (int k = 0; k < n; ++k) {
                require(stream.poll(true) != nullptr);
                stream.consume();
            }
            if (n == 1) {
                // Hold the front buffer, allow the producer to fill the
                // ring and block, then cancel without releasing that slot.
                auto front = stream.poll(true);
                require(front != nullptr);
                auto sum = LunarLight::checksum(front->pixels.data(), front->size);
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                require(sum == LunarLight::checksum(front->pixels.data(), front->size));
            }
            stream.cancel();
            require(stream.cancelled() && !stream.poll(true) && !stream.poll(false));
            ++cancellations;
        }
    }
    require(verify(path, map) == atlas);
    std::cout << "Rejected six malformed inputs and missing terrain, cancelled " << cancellations
              << " visits and recovered\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
