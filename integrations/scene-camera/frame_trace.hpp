// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace flvr::timing {
using Ns=std::uint64_t;
inline Ns now_ns() noexcept {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}
enum class Kind {offered,accepted,gpu,skipped,theatre,error,present};
struct FrameId {
    Ns rig{},profile{},present{},update{},eye{},renderer{},width{},height{};
};
struct Event {
    Kind kind{};
    Ns ns{};
    FrameId id{};
    std::array<Ns,5> values{};
};

// Producers only claim an existing array element. File creation, formatting,
// waiting for the fixed deadline and draining writers all stay off the render
// and compositor threads. The recorder outlives all producers.
class Recorder {
    enum class Phase {idle,recording,writing,saved,failed};
    const std::filesystem::path directory;
    const Ns length;
    std::vector<Event> buffer;
    std::atomic<Phase> phase{Phase::idle};
    std::atomic<Ns> count{},start{},writers{};
    std::mutex control;
    std::condition_variable wake;
    bool quit{};
    std::thread writer;
    void run() noexcept;
    void save(Ns from,Ns until,bool complete);
public:
    explicit Recorder(std::filesystem::path folder,Ns durationNs=30'000'000'000ull,
                      size_t capacity=49152);
    ~Recorder();
    Recorder(const Recorder&)=delete;
    bool request() noexcept;
    bool active() const noexcept {return start.load(std::memory_order_relaxed)!=0;}
    const char* status() const noexcept;
    void push(const Event& e) noexcept;
};
} // namespace flvr::timing
