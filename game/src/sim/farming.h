#pragma once
// Domesticable species and what farming and herding can feed (design doc:
// "Domestication and the spread of farming", "Livelihoods", "Carrying capacity").
//
// The world file says where each wild species lives (SPCM, one bit per species,
// names in META). This table says what each becomes once domesticated: a staple
// crop, a side crop, a herd animal or a farm animal, the climate it grows in, and
// how hard it is to domesticate.
#include <cstdint>
#include <string>
#include <vector>

#include "world/world.h"

namespace sim8 {

enum SpeciesRole : uint8_t {
    ROLE_OTHER = 0,     // no effect yet (fibres, fruit, silk, honey: later economy)
    ROLE_STAPLE,        // a calorie crop: farming needs at least one that grows here
    ROLE_SIDE,          // a complementary crop (pulses, squash, beans): raises farm yields
    ROLE_HERD,          // a herd animal: makes herding possible, and helps farmers
    ROLE_FARM_ANIMAL,   // kept by farmers (pig, chicken...): raises farm yields
};

struct SpeciesInfo {
    std::string key;            // as in the world file
    SpeciesRole role = ROLE_OTHER;
    float tmin = -50, tmax = 50;    // mean annual temperature where it does well (C)
    float pmin = 0, pmax = 1e9;     // annual rainfall (mm)
    float elev_min = -1e9;          // highland species
    float yield = 1.0f;             // staple calories relative to wheat
    float difficulty = 3000;        // years of ideal conditions to domesticate
    bool irrigable = false;         // grows on river floodplains whatever the rain (rice)
    bool start_known = false;       // already domesticated in 10,000 BCE (dog)
    bool needs_farmers = false;     // only people who already farm or herd tame it (most livestock)
};

class SpeciesTable {
public:
    explicit SpeciesTable(const World& world);   // matches the world's species by key
    size_t size() const { return info_.size(); }
    const SpeciesInfo& operator[](size_t bit) const { return info_[bit]; }
    uint64_t mask(SpeciesRole r) const { return masks_[r]; }
    uint64_t start_known() const { return start_known_; }
    uint64_t needs_farmers() const { return needs_farmers_; }
    const char* name(size_t bit) const;           // what it becomes ("wheat", "taurine cattle")

    // 0..1: how well a domesticated species does in this climate (soft edges).
    float fit(size_t bit, float temp, float precip, float elev) const;

private:
    std::vector<SpeciesInfo> info_;
    std::vector<std::string> names_;
    uint64_t masks_[5] = {};
    uint64_t start_known_ = 0;
    uint64_t needs_farmers_ = 0;
};

struct FarmParams {
    double farm_density = 2.5;       // people per km^2 of farmed arable land, best crop, average soil
    double tropical_burden = 0.5;    // share of that lost in the hot, wet tropics (soils, malaria, tsetse)
    double arable_share = 0.33;      // share of flat, usable land that early farmers could till
    double flood_density = 10.0;     // on river floodplains (flood-recession and simple irrigation)
    double flood_share = 0.12;       // share of a big river's cell that is floodplain
    double flood_catchment = 1e5;    // km^2 upstream for a river to have a floodplain worth farming
    double herd_density = 0.15;      // people per km^2 of good pasture
    double side_bonus = 0.12;        // per complementary crop
    double animal_bonus = 0.15;      // farm animals kept alongside crops
};

// What a group knowing `known` could feed if it had the whole cell (people).
// best_staple returns the bit of the crop that does it (or -1).
float farm_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_staple = nullptr);
float herd_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_animal = nullptr);

}  // namespace sim8
