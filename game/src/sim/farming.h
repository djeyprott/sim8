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
    bool cool_season = false;       // grows in the cool, wet season (wheat, barley): fails in the lowland tropics
    float topt = -50;               // mean annual temperature from which its season is long enough to yield fully
    float hill = 0;                 // share of rough ground it brings into use, on terraces and slopes (olive, vine)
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
    // lat: in the tropics, cool-season crops need height (Ethiopia's wheat) or fail.
    // Also 0 outside the band of latitude the species has been bred for so far (see set_adapted).
    float fit(size_t bit, float temp, float precip, float elev, float lat) const;
    // The latitudes a domesticated species' varieties suit by now: they start near where it was tamed and widen
    // as farmers breed it for other day lengths and seasons (why crops spread east-west faster than north-south).
    void set_adapted(size_t bit, float lo, float hi) { lat_lo_[bit] = lo; lat_hi_[bit] = hi; }
    float adapted(size_t bit, float lat) const;   // 0..1 (soft edges)

private:
    std::vector<SpeciesInfo> info_;
    std::vector<std::string> names_;
    uint64_t masks_[5] = {};
    uint64_t start_known_ = 0;
    uint64_t needs_farmers_ = 0;
    float lat_lo_[64], lat_hi_[64];
};

struct FarmParams {
    double farm_density = 2.5;       // people per km^2 of farmed arable land, best crop, average soil
    double tropical_burden = 0.5;    // share of that lost in the hot, wet tropics (soils, malaria, tsetse)
    double arable_share = 0.33;      // share of flat, usable land that early farmers could till
    double flood_density = 10.0;     // on river floodplains (flood-recession and simple irrigation)
    double flood_share = 0.12;       // share of a big river's cell that is floodplain
    double flood_catchment = 1e5;    // km^2 upstream for a river to have a floodplain worth farming
    double herd_density = 0.15;      // people per km^2 of good pasture
    double tsetse = 0.85;            // share of pasture lost to sleeping sickness in hot, wet tropical lowlands
    double side_bonus = 0.12;        // per complementary crop
    double animal_bonus = 0.15;      // farm animals kept alongside crops
    // A crop yields less the shorter its season: from its cold limit, where it barely ripens in a short summer, to the
    // warmth at which its season is long enough (SpeciesInfo::topt). Russia's four-to-five-month season against
    // western Europe's eight or nine held its farmers to about half the harvest (Milov).
    double season_floor = 0.5;
    // Wet rice in paddies (levelled, bunded, flooded fields, dykes and terraces) yields two to three times what dry
    // grain does on the same land once the works are built (Bray, The Rice Economies): rice fields improve this much
    // further than other fields (population.cpp).
    double paddy_extra = 1.0;
    // A second rice crop a year where the monsoon waters it and the warm season is long enough (early-ripening rice
    // in southern China, the Ganges, Bengal), from a mean of 18C to full at 22C. Paddies too are of the rain-watered
    // lands: a dry flood valley (the Nile) gives one crop a year on the flood.
    double double_crop = 0.8;
};

// What a group knowing `known` could feed if it had the whole cell (people).
// best_staple returns the bit of the crop that does it (or -1).
float farm_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_staple = nullptr);
float herd_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_animal = nullptr);
// How long a crop's season is here, relative to a full one (1 from its best warmth up).
float season(const SpeciesTable& sp, const FarmParams& fp, size_t bit, float temp);
// How well a herd animal does on riverside pasture in a dry land (temperature and bred-for latitude only).
float herd_river_fit(const SpeciesTable& sp, size_t bit, float temp, float lat);
// The crops and animals in `known` that could be raised in this cell at all (rain-fed, on a floodplain or as
// pasture): seed and stock that are never raised are lost within a few generations.
uint64_t usable_species(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                        float precip, uint64_t known);

}  // namespace sim8
