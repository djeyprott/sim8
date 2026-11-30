#pragma once
// Systems run on their own periods, measured in monthly ticks:
// 1 = every month (wars), 12 = yearly (population, polities), 60 = every five years (technology).
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sim8 {

struct SystemEntry {
    std::string name;
    int period = 12;      // ticks between runs
    int phase = 0;        // runs when tick % period == phase
    std::function<void()> run;
    double last_ms = 0, avg_ms = 0, total_ms = 0;
    uint64_t runs = 0;
};

class Scheduler {
public:
    void add(std::string name, int period, int phase, std::function<void()> run) {
        systems_.push_back({std::move(name), period, phase, std::move(run)});
    }
    void tick(int64_t t) {
        for (auto& s : systems_) {
            if (((t % s.period) + s.period) % s.period != s.phase) continue;
            auto t0 = std::chrono::steady_clock::now();
            s.run();
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            s.last_ms = ms;
            s.total_ms += ms;
            s.avg_ms = s.runs ? 0.95 * s.avg_ms + 0.05 * ms : ms;
            ++s.runs;
        }
    }
    const std::vector<SystemEntry>& systems() const { return systems_; }

private:
    std::vector<SystemEntry> systems_;
};

}  // namespace sim8
