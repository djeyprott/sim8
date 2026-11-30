#include "core/jobs.h"

namespace sim8 {

JobSystem::JobSystem(int threads) {
    for (int i = 1; i < threads; ++i) workers_.emplace_back([this] { worker_loop(); });
}

JobSystem::~JobSystem() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    wake_.notify_all();
    for (auto& t : workers_) t.join();
}

void JobSystem::run_chunks() {
    for (;;) {
        size_t c = next_.fetch_add(1);
        if (c >= chunks_) break;
        size_t b = c * chunk_, e = b + chunk_ < n_ ? b + chunk_ : n_;
        (*fn_)(b, e, c);
        finished_.fetch_add(1);
    }
}

void JobSystem::worker_loop() {
    uint64_t seen = 0;
    for (;;) {
        {
            std::unique_lock<std::mutex> lk(mu_);
            // Join only a job that is still open: a worker that wakes after the job has
            // closed must not touch the counters, which the next job will reuse.
            wake_.wait(lk, [&] { return stop_ || (active_ && generation_ != seen); });
            if (stop_) return;
            seen = generation_;
            ++busy_;
        }
        run_chunks();
        {
            std::lock_guard<std::mutex> lk(mu_);
            --busy_;
        }
        done_.notify_all();
    }
}

void JobSystem::parallel_for(size_t n, size_t chunk, const std::function<void(size_t, size_t, size_t)>& fn) {
    size_t chunks = chunk_count(n, chunk);
    if (chunks == 0) return;
    if (workers_.empty() || chunks == 1) {
        for (size_t c = 0; c < chunks; ++c) {
            size_t b = c * chunk, e = b + chunk < n ? b + chunk : n;
            fn(b, e, c);
        }
        return;
    }
    {
        std::lock_guard<std::mutex> lk(mu_);
        fn_ = &fn;
        n_ = n;
        chunk_ = chunk;
        chunks_ = chunks;
        next_.store(0);
        finished_.store(0);
        ++generation_;
        active_ = true;
    }
    wake_.notify_all();
    run_chunks();
    std::unique_lock<std::mutex> lk(mu_);
    done_.wait(lk, [&] { return finished_.load() >= chunks_ && busy_ == 0; });
    active_ = false;  // under the lock with busy_ == 0: no worker is inside, none can join
    fn_ = nullptr;
}

}  // namespace sim8
