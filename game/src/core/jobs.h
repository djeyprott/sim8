#pragma once
// Fixed-chunk parallel_for.
//
// Work is always cut into the same chunks (chunk size is chosen by the caller,
// never from the thread count), and each chunk has an index. Code that writes
// per-element results, or per-chunk intent lists merged in chunk order, gives
// bit-identical results on 1 thread or 64.
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace sim8 {

class JobSystem {
public:
    explicit JobSystem(int threads);
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    int threads() const { return int(workers_.size()) + 1; }

    static size_t chunk_count(size_t n, size_t chunk) { return chunk ? (n + chunk - 1) / chunk : 0; }

    // fn(begin, end, chunk_index) for every chunk of [0, n). Blocks until all are done.
    void parallel_for(size_t n, size_t chunk, const std::function<void(size_t, size_t, size_t)>& fn);

private:
    void worker_loop();
    void run_chunks();

    std::vector<std::thread> workers_;
    std::mutex mu_;
    std::condition_variable wake_, done_;
    const std::function<void(size_t, size_t, size_t)>* fn_ = nullptr;
    size_t n_ = 0, chunk_ = 0, chunks_ = 0;
    std::atomic<size_t> next_{0};
    std::atomic<size_t> finished_{0};
    uint64_t generation_ = 0;
    int busy_ = 0;
    bool stop_ = false;
    bool active_ = false;
};

// Per-chunk intent buffers: fill in parallel, then apply serially in chunk order.
template <class T>
struct Intents {
    std::vector<std::vector<T>> chunks;
    void reset(size_t n_chunks) {
        chunks.resize(n_chunks);
        for (auto& c : chunks) c.clear();
    }
    template <class F> void apply(F&& f) {
        for (auto& c : chunks)
            for (auto& x : c) f(x);
    }
    size_t size() const {
        size_t s = 0;
        for (auto& c : chunks) s += c.size();
        return s;
    }
};

}  // namespace sim8
