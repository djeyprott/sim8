#pragma once
// Entity ids with generations: an id stays unique forever even after its slot
// is reused. Allocate and free only in the serial (apply) phase of a tick.
#include <cstdint>
#include <vector>

namespace sim8 {

struct Id {
    uint32_t index = UINT32_MAX;
    uint32_t gen = 0;
    bool valid() const { return index != UINT32_MAX; }
    bool operator==(const Id& o) const { return index == o.index && gen == o.gen; }
};

class IdAllocator {
public:
    Id alloc() {
        if (!free_.empty()) {
            uint32_t i = free_.back();
            free_.pop_back();
            alive_[i] = 1;
            return {i, gen_[i]};
        }
        gen_.push_back(0);
        alive_.push_back(1);
        return {uint32_t(gen_.size() - 1), 0};
    }
    void release(Id id) {
        if (!alive(id)) return;
        alive_[id.index] = 0;
        ++gen_[id.index];
        free_.push_back(id.index);
    }
    bool alive(Id id) const { return id.index < gen_.size() && alive_[id.index] && gen_[id.index] == id.gen; }
    uint32_t capacity() const { return uint32_t(gen_.size()); }   // size parallel columns to this

    // for hashing and saves
    const std::vector<uint32_t>& generations() const { return gen_; }
    const std::vector<uint8_t>& alive_flags() const { return alive_; }
    const std::vector<uint32_t>& free_list() const { return free_; }
    void restore(std::vector<uint32_t> gen, std::vector<uint8_t> alive, std::vector<uint32_t> fr) {
        gen_ = std::move(gen); alive_ = std::move(alive); free_ = std::move(fr);
    }

private:
    std::vector<uint32_t> gen_;
    std::vector<uint8_t> alive_;
    std::vector<uint32_t> free_;
};

}  // namespace sim8
