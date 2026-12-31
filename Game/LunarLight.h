#pragma once
#include <array>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace tide {
// The offline encoder and the streaming decoder share the same integer
// predictor. Each step produces a pair of BC4 strips, first east then north.
class LunarNormals {
    struct Rows;
    std::unique_ptr<Rows> lines;

  public:
    static constexpr int width = 4096, height = 2048, stride = 128;
    static constexpr size_t bytes = width * stride; // both strips at 4 bits/texel
    explicit LunarNormals(const uint8_t* elevation);
    ~LunarNormals();
    void next(uint8_t* out);
};

// Bounded single-producer queue. A render frame never waits for disk or
// normal reconstruction. Only blocking deterministic capture uses wait.
class LunarLight {
  public:
    static constexpr size_t prefix = 8388664, full = 16777272;
    static constexpr char magic[] = "UNSELN02";
    static constexpr size_t budget = 512 * 1024;
    // Accidental damage check on whole BC4 words, after prediction/patching.
    static uint64_t checksum(const uint8_t* pixels, size_t size);
    static constexpr size_t blockBytes(int w, int h) { return size_t((w + 3) / 4) * ((h + 3) / 4) * 8; }
    struct Strip {
        int level, layer, w, h, y, rows;
        size_t offset, size;
    };
    struct Packet {
        std::array<uint8_t, budget> pixels;
        std::array<Strip, 48> spans;
        int count = 0;
        size_t size = 0;
        uint8_t* append(int level, int layer, int y, int n, size_t bytes);
    };
    LunarLight(const std::filesystem::path& path, const uint8_t* elevation);
    ~LunarLight();
    const Packet* poll(bool wait);
    void consume();
    void cancel();
    bool cancelled() const;
    bool exhausted() const;

  private:
    // One upload, one in progress and one in reserve.
    using Pool = std::array<Packet, 3>;
    std::unique_ptr<Pool> slots;
    mutable std::mutex lock;
    std::condition_variable ready;
    int taken = 0, produced = 0;
    bool closing = false, done = false;
    std::thread worker;
    void read(const std::filesystem::path& path, const uint8_t* elevation);
    bool publish();
};
} // namespace tide
