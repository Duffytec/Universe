#pragma once
#include "Workshop.h"
#include <atomic>
#include <future>
namespace tide {
std::shared_ptr<Geometry> designLevels(std::vector<F> points, std::vector<uint32_t> corners, V lower, V size,
                                       bool flip, const std::atomic<bool>& cancel);
struct Conversion {
    Blueprint design;
    std::string error;
    double seconds = 0.;
};
using File = std::filesystem::path;
struct Importer {
    std::atomic<bool> stop{false};
    std::atomic<int> stage{0};
    std::future<Conversion> task;
    bool start(File src, File assets);
    bool busy() const { return task.valid(); }
    bool poll(Conversion&);
    ~Importer() {
        stop = true;
        if (task.valid())
            task.wait();
    }
    Conversion read(const File&, const File&);
    void convert(const File& src, const File& assets, const File& to, bool blender);
};
} // namespace tide
