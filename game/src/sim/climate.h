#pragma once
// The global climate: two slow dials with momentum, and the ice they grow or melt.
//
//   glacial  0 = full ice age (Last Glacial Maximum) ... 1 = warm interglacial (today)
//   monsoon  0 = today's monsoons ... 1 = Mid-Holocene "Green Sahara" (can go a little past either end)
//
// The baked snapshots are a palette: each glacial stage is a real period's
// pattern of temperature and rainfall (as an anomaly against today), and the
// monsoon dial adds the Mid-Holocene pattern. So any combination of the dials
// gives a physically shaped climate, not just the real sequence of years.
//
// Ice volume (as global sea level) relaxes toward what the glacial dial
// supports: fast melting, slow growth. The ice map for a sea level comes from
// the ICE-6G frames read as "this much ice looks like this", so ice can return.
#include <cstdint>
#include <vector>

#include "world/world.h"

namespace sim8 {

struct GlobalClimate {           // 40 bytes, no padding (saved and hashed raw)
    float glacial = 1, monsoon = 0;
    float random_glacial = 0, random_monsoon = 0;   // slow random departures/targets (used as Earth-likeness drops)
    float shift = 0;             // abrupt shift in progress (added to the glacial target)
    int32_t shift_end = 0;
    uint32_t shift_event = 0;
    float sea_level = 0;         // m relative to today; follows ice volume
    float logged_sea_level = 0;  // last 10 m step written to the event log
    uint32_t pad = 0;
};
static_assert(sizeof(GlobalClimate) == 40, "GlobalClimate must stay 40 bytes with no padding");

// Earth's real path, for the "Earth-like" end of the setting and for replays.
float earth_glacial(double year);
float earth_monsoon(double year);
// The sea level the ice would settle at if the glacial dial stayed put.
float equilibrium_sea_level(float glacial);

class ClimatePalette {
public:
    explicit ClimatePalette(const World& world);
    World::Climate at(uint32_t cell, float glacial, float monsoon) const;
    bool complete() const { return complete_; }   // false for worlds baked before the ice-age snapshots

private:
    const World& w_;
    static constexpr int kStages = 6;
    int stage_[kStages];
    float stage_g_[kStages];
    float stage_m_[kStages];   // monsoon already inside a stage's snapshot (removed from its anomaly)
    int mh_ = -1, pi_ = -1;
    bool complete_ = true;
    // Precomputed per cell (cell-major, 4 values per stage + 4 for the monsoon pattern):
    // temperature, amplitude, log rainfall and seasonality anomalies against today.
    static constexpr int kVals = 4 * (kStages + 1);
    std::vector<float> anom_;
};

}  // namespace sim8
