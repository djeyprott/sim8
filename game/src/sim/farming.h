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
    // Salt tolerance (Maas and Hoffman 1977; USDA Salinity Laboratory table): full yield up to salt_a dS/m of soil
    // salinity (ECe), then salt_b % less per dS/m. Crops the table lacks take wheat's (a guess).
    float salt_a = 6.0f, salt_b = 7.1f;
};

class SpeciesTable {
public:
    explicit SpeciesTable(const World& world);   // matches the world's species by key
    size_t size() const { return info_.size(); }
    const SpeciesInfo& operator[](size_t bit) const { return info_[bit]; }
    uint64_t mask(SpeciesRole r) const { return masks_[r]; }
    uint64_t start_known() const { return start_known_; }
    uint64_t needs_farmers() const { return needs_farmers_; }
    uint64_t mounts() const { return mounts_; }    // animals ridden by herders (horse, camels)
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
    uint64_t mounts_ = 0;
    float lat_lo_[64], lat_hi_[64];
};

struct FarmParams {
    double farm_density = 2.5;       // people per km^2 of farmed arable land, best crop, average soil
    double tropical_burden = 0.5;    // share of that lost in the hot, wet tropics (soils, malaria, tsetse)
    double arable_share = 0.33;      // share of flat, usable land that early farmers could till
    // On river floodplains with basin irrigation, at long-worked yield and Bronze Age skills: Butzer (1976) puts
    // Egypt at 0.87 million in 3000 BCE and 1.6 million in 2500 BCE on some 16,000-17,000 km^2 of valley and delta
    // (55-95 per km^2), 2.9 million under Ramesses II. On the model's floodplain of the Nile (about 24,000 km^2) 45
    // feeds about 1.6 million, and improved basins and canals (to the best-worked land, 1.6) about 2.6 million. (It was
    // 10, unsourced, with no need of irrigation: the Nile held a third of Butzer's people at most.)
    double flood_density = 45.0;
    // ...with irrigation (basins and canals). Without, farmers sow the mud the receding flood leaves: Butzer's Egypt
    // held about 350,000 people before the basins (the Predynastic) against 1.6 million with them, 0.22.
    double flood_bare = 0.22;
    // The cool steppe's sod: a mat of perennial grass roots that the ard cannot break. Farmers with the ard kept to
    // the river valleys and the forest edge; the Black Earth was ploughed up only with heavy ploughs, in the 18th and
    // 19th centuries (as the prairie with the steel plough). Share of rain-fed yield lost on open cool steppe without
    // the heavy plough: a guess.
    double sod_loss = 0.85;
    double flood_share = 0.12;       // share of a big river's cell that is floodplain
    double flood_catchment = 1e5;    // km^2 upstream for a river to have a floodplain worth farming
    // ...if water flows down it: a large catchment in a desert (the Saharan and Arabian wadis) is dry. The smallest
    // rivers that fed early irrigated lands in dry country carry about 150-200 m^3/s (the Helmand of Shahr-i Sokhta,
    // the Zeravshan of Samarkand and Bukhara); 100 is a guess below them. Flow: the bake's runoff model (Holdridge
    // evapotranspiration, Turc-Pike curve, tuned to 20 major rivers), mirrored each year (Simulation::rivers_year).
    double river_min_flow = 100;     // m^3/s
    const float* river_flow = nullptr;   // per cell, m^3/s leaving it this year (set by the simulation; none: any)
    double herd_density = 0.15;      // people per km^2 of good pasture, herding on foot (unsourced: kept as it was)
    // ...and for herders who are horse archers (mounted archery known): full nomadism, a few herdsmen driving and
    // guarding large herds over wide grazing and moving camp far, came with riding warfare in the first millennium BCE
    // (Khazanov 1984; Anthony 2007; the Cimmerians and Scythians). Steppe lands held by
    // mobile pastoralists carry about 1.5 people per km^2 (Masanov 1995, the Kazakh steppe); Mongolia's first census,
    // in 1918, counted 647,500 Mongols, about 0.4 per km^2 over the whole country with the Gobi; the Xiongnu were under
    // 1.5 million. 1.0 lies between. (With 0.15 for all, the Mongolian steppe held 0.1 per km^2 at 1 CE.)
    double herd_density_riders = 1.0;
    double tsetse = 0.85;            // share of pasture lost to sleeping sickness in hot, wet tropical lowlands
    double side_bonus = 0.12;        // per complementary crop
    double animal_bonus = 0.15;      // farm animals kept alongside crops
    // A crop yields less the shorter its season: from its cold limit, where it barely ripens in a short summer, to the
    // warmth at which its season is long enough (SpeciesInfo::topt). Russia's four-to-five-month season against
    // western Europe's eight or nine held its farmers back (Milov, The Great Russian Ploughman); the half is a guess.
    double season_floor = 0.5;
    // Wet rice in paddies (levelled, bunded, flooded fields, dykes and terraces) yields two to three times what dry
    // grain does on the same land once the works are built (Bray, The Rice Economies): rice fields improve this much
    // further than other fields, where the rains water them (population.cpp; a dry flood valley's rice is one flood
    // crop). (A second crop a year came only with early-ripening rice, about 1000 CE: not yet.)
    double paddy_extra = 1.0;
    // Salt on irrigated land (population.cpp). A river fed by winter rain and spring snowmelt floods at harvest, so its
    // water is held in canals and led to the fields all year: the water table rises and leaves salt as it evaporates.
    // One fed by summer rain floods before the cool-season crop is sown and drains away, washing the salt out (basin
    // irrigation: the Nile). Salinity rises by salt_in dS/m a year on a fully worked winter-fed floodplain in a dry
    // land with its canals fully built (fields fully improved: population.cpp) and leaches away at salt_leach of itself
    // a year. Both are fitted, through barley's tolerance, to the falling
    // yields of southern Mesopotamia in Jacobsen and Adams (1958): 2,537 litres a hectare at Girsu about 2400 BCE,
    // 1,460 by 2100 BCE, 897 at Larsa by 1700 BCE (salinity 8 + 8.5 and 8 + 12.9 dS/m), levelling off near 23.
    // (Powell 1985 doubts that salt caused all of the fall.)
    double salt_in = 0.042;
    double salt_leach = 0.0028;
    double salt_summer_full = 0.65;   // a river this much summer-fed is washed each year (no salt) (a guess)
    double salt_summer_span = 0.25;   // ...and fully winter-fed at 0.25 less (a guess: the Euphrates is 0.40)
};

// A river big enough for a floodplain, riverside pasture and a defended crossing: a large catchment with water in it.
inline bool big_river(const World& w, const FarmParams& fp, uint32_t c) {
    return w.upar[c] >= fp.flood_catchment && (!fp.river_flow || fp.river_flow[c] >= fp.river_min_flow);
}

// Annual runoff (mm) from a cell's climate: the bake's runoff_mm (bake_climate.py). PET from the Holdridge
// biotemperature (58.93 x the year's mean of monthly temperature clipped to 0-30 C, months a sinusoid of the mean and
// amplitude), actual evapotranspiration from the Turc-Pike curve with n = 3.
float runoff_mm(float tmea, float tamp, float pann);

// How much of a cell is open, sodded steppe: drier than the forest line (herd_capacity's, by warmth) and cool (the
// Mediterranean's and the Near East's annual grasses make no sod). Full 50 mm below the forest line, none 100 mm above;
// full at 10 C and below, none at 15 C.
float sod_share(float temp, float precip);

// What a group knowing `known` could feed if it had the whole cell (people).
// best_staple returns the bit of the crop that does it (or -1).
// salt: the soil salinity of its irrigated floodplain (dS/m), which only the floodplain's crops feel.
// canals: how far its farmers build and keep a state's canal works (0..1), which bring the floodplain's harvest to rainy
// river plains too (the Wei and the Min under Qin, the Ganges under the Mauryas).
float farm_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_staple = nullptr, float salt = 0.0f,
                    float* flood_part = nullptr, float canals = 0.0f);   // (of which on the floodplain)
// How much of a crop's yield survives this salinity (dS/m).
float salt_yield(const SpeciesInfo& s, float salt);
float herd_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_animal = nullptr, bool riders = false);
// How long a crop's season is here, relative to a full one (1 from its best warmth up).
float season(const SpeciesTable& sp, const FarmParams& fp, size_t bit, float temp);
// How well a herd animal does on riverside pasture in a dry land (temperature and bred-for latitude only).
float herd_river_fit(const SpeciesTable& sp, size_t bit, float temp, float lat);
// The crops and animals in `known` that could be raised in this cell at all (rain-fed, on a floodplain or as
// pasture): seed and stock that are never raised are lost within a few generations.
uint64_t usable_species(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                        float precip, uint64_t known);

}  // namespace sim8
