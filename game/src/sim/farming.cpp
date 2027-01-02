#include "core/dmath.h"
#include "sim/farming.h"

#include <algorithm>
#include <tuple>
#include <bit>
#include <cmath>

namespace sim8 {

namespace {
// Difficulty is years of ideal conditions (rich, settled, crowded land in a stable warm climate).
// Real conditions are rarely ideal, so real-world timings are roughly twice these.
struct Row {
    const char* key;
    SpeciesRole role;
    float tmin, tmax, pmin, pmax, elev_min, yield, difficulty;
    bool irrigable, start_known;
};
constexpr float kAny = 1e9f, kNo = -1e9f;
const Row kRows[] = {
    // plants: staples
    {"wheat", ROLE_STAPLE, 0, 24, 320, 1100, kNo, 1.00f, 700, false, false},
    {"barley", ROLE_STAPLE, -2, 24, 280, 1100, kNo, 0.90f, 600, false, false},
    {"rice", ROLE_STAPLE, 12, 30, 1000, 4000, kNo, 1.30f, 1500, true, false},
    {"millet", ROLE_STAPLE, 0, 20, 320, 1100, kNo, 0.80f, 1200, false, false},
    {"maize", ROLE_STAPLE, 12, 30, 500, 2000, kNo, 1.00f, 1600, false, false},
    {"potato", ROLE_STAPLE, 2, 16, 400, 1600, 1500, 0.90f, 2000, false, false},
    {"manioc", ROLE_STAPLE, 20, 30, 1000, 3500, kNo, 0.90f, 2000, false, false},
    {"sorghum", ROLE_STAPLE, 18, 32, 250, 1200, kNo, 0.85f, 5000, false, false},
    {"pearl millet", ROLE_STAPLE, 20, 32, 150, 900, kNo, 0.70f, 3700, false, false},
    {"african rice", ROLE_STAPLE, 22, 32, 800, 2500, kNo, 0.90f, 4200, true, false},
    {"yams", ROLE_STAPLE, 21, 30, 1000, 3500, kNo, 0.80f, 4500, false, false},
    {"taro & banana", ROLE_STAPLE, 20, 30, 1200, 5000, kNo, 0.80f, 1500, false, false},
    {"sunflower", ROLE_STAPLE, 6, 20, 600, 1500, kNo, 0.50f, 3500, false, false},
    // plants: side crops
    {"legumes", ROLE_SIDE, 2, 24, 250, 1100, kNo, 0, 800, false, false},
    {"soybean", ROLE_SIDE, 4, 22, 500, 1800, kNo, 0, 2500, false, false},
    {"squash", ROLE_SIDE, 8, 30, 400, 2500, kNo, 0, 1000, false, false},
    {"beans", ROLE_SIDE, 10, 28, 500, 2000, kNo, 0, 2500, false, false},
    {"quinoa", ROLE_SIDE, 0, 16, 200, 1200, 1500, 0, 3500, false, false},
    // plants: no effect yet
    {"flax", ROLE_OTHER, 0, 24, 250, 1200, kNo, 0, 1500, false, false},
    {"sugarcane", ROLE_OTHER, 20, 30, 1200, 4000, kNo, 0, 3000, false, false},
    {"cotton", ROLE_OTHER, 18, 32, 400, 2000, kNo, 0, 3000, false, false},
    {"grape", ROLE_OTHER, 8, 20, 300, 1200, kNo, 0, 3000, false, false},
    {"olive", ROLE_OTHER, 12, 21, 300, 900, kNo, 0, 3000, false, false},
    {"date palm", ROLE_OTHER, 18, 32, 0, 500, kNo, 0, 3000, false, false},
    // animals: herds
    {"aurochs", ROLE_HERD, -5, 31, 250, 3000, kNo, 0, 1000, false, false},   // taurine cattle thrive in the Sahel too
    {"zebu", ROLE_HERD, 16, 32, 200, 4000, kNo, 0, 1750, false, false},
    {"goat", ROLE_HERD, -5, 33, 100, 2000, kNo, 0, 700, false, false},
    {"sheep", ROLE_HERD, -8, 30, 100, 1500, kNo, 0, 700, false, false},
    {"horse", ROLE_HERD, -10, 18, 150, 800, kNo, 0, 3200, false, false},
    {"bactrian camel", ROLE_HERD, -5, 18, 0, 500, kNo, 0, 3700, false, false},
    {"dromedary", ROLE_HERD, 15, 35, 0, 500, kNo, 0, 3700, false, false},
    {"llama & alpaca", ROLE_HERD, -5, 15, 100, 1500, 2000, 0, 3000, false, false},
    {"yak", ROLE_HERD, -10, 8, 100, 1500, 3000, 0, 3700, false, false},
    {"reindeer", ROLE_HERD, -20, 2, 100, 1500, kNo, 0, 5500, false, false},
    // animals: kept by farmers
    {"pig", ROLE_FARM_ANIMAL, -8, 30, 300, 4000, kNo, 0, 1000, false, false},
    {"donkey", ROLE_FARM_ANIMAL, 10, 32, 50, 900, kNo, 0, 3000, false, false},
    {"water buffalo", ROLE_FARM_ANIMAL, 15, 32, 800, 4000, kNo, 0, 3500, false, false},
    {"chicken", ROLE_FARM_ANIMAL, 14, 32, 300, 4000, kNo, 0, 2000, false, false},
    {"turkey", ROLE_FARM_ANIMAL, 4, 26, 300, 2000, kNo, 0, 4500, false, false},
    {"guinea pig", ROLE_FARM_ANIMAL, 0, 20, 200, 2000, 1500, 0, 2500, false, false},
    {"banteng & gaur", ROLE_FARM_ANIMAL, 18, 32, 1000, 4000, kNo, 0, 3500, false, false},
    {"muscovy duck", ROLE_FARM_ANIMAL, 18, 30, 500, 3000, kNo, 0, 3000, false, false},
    // animals: no effect yet, or already domesticated
    {"dog", ROLE_OTHER, -50, 50, 0, kAny, kNo, 0, 0, false, true},
    {"silkworm", ROLE_OTHER, 8, 22, 600, 2000, kNo, 0, 3500, false, false},
    {"honeybee", ROLE_OTHER, -5, 30, 200, 3000, kNo, 0, 4000, false, false},
};

float soft(float x, float lo, float hi, float edge) {
    if (x < lo) return std::max(0.0f, 1.0f - (lo - x) / edge);
    if (x > hi) return std::max(0.0f, 1.0f - (x - hi) / edge);
    return 1.0f;
}
}  // namespace

SpeciesTable::SpeciesTable(const World& world) {
    info_.resize(world.species_keys.size());
    names_ = world.species_names;
    names_.resize(info_.size());
    for (size_t b = 0; b < info_.size() && b < 64; ++b) {
        info_[b].key = world.species_keys[b];
        for (const Row& r : kRows) {
            if (world.species_keys[b] != r.key) continue;
            SpeciesInfo& s = info_[b];
            s.role = r.role;
            s.tmin = r.tmin;
            s.tmax = r.tmax;
            s.pmin = r.pmin;
            s.pmax = r.pmax;
            s.elev_min = r.elev_min;
            s.yield = r.yield;
            s.difficulty = r.difficulty;
            s.irrigable = r.irrigable;
            s.start_known = r.start_known;
            if (std::string(r.key) == "horse" || std::string(r.key) == "dromedary" || std::string(r.key) == "bactrian camel")
                mounts_ |= uint64_t(1) << b;
            {   // Near Eastern winter crops: their rain comes in the cool season.
                const std::string k = r.key;
                s.cool_season = k == "wheat" || k == "barley" || k == "legumes" || k == "flax";
                // The warmth from which a staple's season is long enough to yield fully (mean annual C): temperate
                // grains ripen in a few warm months, tropical roots and grains want warmth all year.
                static const std::pair<const char*, float> kFull[] = {
                    {"wheat", 12}, {"barley", 10}, {"rice", 16}, {"millet", 12}, {"maize", 18}, {"potato", 8},
                    {"manioc", 24}, {"sorghum", 24}, {"pearl millet", 25}, {"african rice", 25}, {"yams", 24},
                    {"taro & banana", 24}, {"sunflower", 12}};
                s.topt = r.tmin;
                for (const auto& [key, t] : kFull)
                    if (k == key) s.topt = t;
                // Tree and vine crops of the Mediterranean, grown on slopes and terraces where grain will not grow.
                s.hill = k == "olive" ? 0.5f : k == "grape" ? 0.35f : 0.0f;
                // Salt tolerance: threshold dS/m and % lost per dS/m above it (USDA Salinity Laboratory; Maas and
                // Hoffman 1977). The rest keep wheat's (a guess).
                static const std::tuple<const char*, float, float> kSalt[] = {
                    {"wheat", 6.0f, 7.1f}, {"barley", 8.0f, 5.0f}, {"rice", 3.0f, 12.0f}, {"african rice", 3.0f, 12.0f},
                    {"maize", 1.7f, 12.0f}, {"sorghum", 6.8f, 16.0f}, {"rye", 11.4f, 10.8f}};
                for (const auto& [key, a, b] : kSalt)
                    if (k == key) { s.salt_a = a; s.salt_b = b; }
            }
            // Livestock was tamed by people who already farmed; horse and reindeer are the exceptions.
            s.needs_farmers = (r.role == ROLE_HERD || r.role == ROLE_FARM_ANIMAL) &&
                              std::string(r.key) != "horse" && std::string(r.key) != "reindeer";
        }
        masks_[info_[b].role] |= 1ull << b;
        if (info_[b].start_known) start_known_ |= 1ull << b;
        if (info_[b].needs_farmers) needs_farmers_ |= 1ull << b;
        if (names_[b].empty()) names_[b] = info_[b].key;
    }
    std::fill(std::begin(lat_lo_), std::end(lat_lo_), -90.0f);
    std::fill(std::begin(lat_hi_), std::end(lat_hi_), 90.0f);
}

float SpeciesTable::adapted(size_t b, float lat) const { return b < 64 ? soft(lat, lat_lo_[b], lat_hi_[b], 3.0f) : 1.0f; }

const char* SpeciesTable::name(size_t bit) const { return bit < names_.size() ? names_[bit].c_str() : "?"; }

namespace {
// 1 in the lowland tropics, where summer rain and heat ruin cool-season crops; 0 outside them or high up.
float lowland_tropics(float lat, float elev) {
    return std::clamp((24.0f - std::fabs(lat)) / 6.0f, 0.0f, 1.0f) * std::clamp((2200.0f - elev) / 600.0f, 0.0f, 1.0f);
}
}  // namespace

float SpeciesTable::fit(size_t b, float temp, float precip, float elev, float lat) const {
    const SpeciesInfo& s = info_[b];
    float f = soft(temp, s.tmin, s.tmax, 3.0f);
    if (s.cool_season) f *= 1.0f - lowland_tropics(lat, elev);
    f *= adapted(b, lat);
    // Too dry fails fast (a crop needs its rain every year); too wet fades more slowly.
    if (precip < s.pmin) f *= std::max(0.0f, 1.0f - (s.pmin - precip) / (0.15f * std::max(200.0f, s.pmin)));
    else if (s.pmax < 1e8f) f *= soft(precip, s.pmin, s.pmax, 0.25f * std::max(200.0f, s.pmin));
    if (s.elev_min > -1e8f) f *= soft(elev, s.elev_min, 1e9f, 800.0f);
    return f;
}

float season(const SpeciesTable& sp, const FarmParams& fp, size_t bit, float temp) {
    const SpeciesInfo& s = sp[bit];
    if (s.topt <= s.tmin) return 1.0f;
    const float f = std::clamp((temp - s.tmin) / (s.topt - s.tmin), 0.0f, 1.0f);
    return float(fp.season_floor) + (1.0f - float(fp.season_floor)) * f;
}

float salt_yield(const SpeciesInfo& s, float salt) {
    return std::clamp(1.0f - s.salt_b / 100.0f * std::max(0.0f, salt - s.salt_a), 0.0f, 1.0f);
}

// A rain-fed crop over good years and bad: rain varies from year to year, the more so the drier the land (Nicholls and
// Wong 1990: relative variability rises as mean rainfall falls), and a crop fails in the years its rain falls short.
// Its yield is averaged over the years (five-point Gauss-Hermite over a normal spread of annual rain). The spread,
// 0.25 * (500 mm / rain)^0.35 between 0.10 and 0.50 (0.31 at 250 mm, 0.20 at 1,000 mm), is a guess at that relation's
// shape (Odessa and Volgograd, about 0.25).
static float rain_fed_fit(const SpeciesTable& sp, size_t b, float temp, float precip, float elev, float lat) {
    const float f = sp.fit(b, temp, precip, elev, lat);
    const float cv = std::clamp(0.25f * dm::pow(500.0f / std::max(precip, 20.0f), 0.35f), 0.10f, 0.50f);
    if (precip * (1.0f - 2.02f * cv) >= sp[b].pmin) return f;   // (even a dry year brings enough rain)
    static const float z[5] = {-2.020f, -0.959f, 0.0f, 0.959f, 2.020f};
    static const float wt[5] = {0.0113f, 0.2221f, 0.5333f, 0.2221f, 0.0113f};
    float sum = 0;
    for (int i = 0; i < 5; ++i) sum += wt[i] * sp.fit(b, temp, std::max(0.0f, precip * (1.0f + z[i] * cv)), elev, lat);
    return sum;
}

float runoff_mm(float tmea, float tamp, float pann) {
    static const float phase[12] = {
        float(dm::cos(2 * 3.14159265358979323846 * 0.5 / 12)), float(dm::cos(2 * 3.14159265358979323846 * 1.5 / 12)),
        float(dm::cos(2 * 3.14159265358979323846 * 2.5 / 12)), float(dm::cos(2 * 3.14159265358979323846 * 3.5 / 12)),
        float(dm::cos(2 * 3.14159265358979323846 * 4.5 / 12)), float(dm::cos(2 * 3.14159265358979323846 * 5.5 / 12)),
        float(dm::cos(2 * 3.14159265358979323846 * 6.5 / 12)), float(dm::cos(2 * 3.14159265358979323846 * 7.5 / 12)),
        float(dm::cos(2 * 3.14159265358979323846 * 8.5 / 12)), float(dm::cos(2 * 3.14159265358979323846 * 9.5 / 12)),
        float(dm::cos(2 * 3.14159265358979323846 * 10.5 / 12)), float(dm::cos(2 * 3.14159265358979323846 * 11.5 / 12))};
    if (pann <= 0) return 0.0f;
    float bio = 0;
    for (int m = 0; m < 12; ++m) bio += std::clamp(tmea + tamp * phase[m], 0.0f, 30.0f);
    const float pet = 58.93f * bio / 12.0f;
    if (pet <= 0) return pann;   // nothing evaporates (ice and snow melt away downstream)
    const float r = pann / pet;
    const float aet = pann / float(dm::pow(1.0 + double(r) * r * r, 1.0 / 3.0));
    return std::max(pann - aet, 0.0f);
}

float sod_share(float temp, float precip) {
    const float wood_from = std::clamp(200.0f + 30.0f * temp, 300.0f, 600.0f);
    const float open = std::clamp((wood_from + 100.0f - precip) / 150.0f, 0.0f, 1.0f);
    const float cool = std::clamp((15.0f - temp) / 5.0f, 0.0f, 1.0f);
    return open * cool;
}

float farm_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_staple, float salt, float* flood_part, float canals) {
    if (best_staple) *best_staple = -1;
    if (flood_part) *flood_part = 0.0f;
    const uint64_t staples = known & sp.mask(ROLE_STAPLE);
    if (!staples) return 0.0f;
    const float usable = land * (1.0f - ice);
    if (usable < 0.02f || ice > 0.5f) return 0.0f;
    const float elev = float(w.elev[c]), lat = float(w.lat[c]);
    const bool flood_plain = big_river(w, fp, c);
    float best = 0, flood = 0;
    for (uint64_t m = staples; m; m &= m - 1) {
        const int b = std::countr_zero(m);
        const float f = rain_fed_fit(sp, size_t(b), temp, precip, elev, lat) * sp[size_t(b)].yield * season(sp, fp, size_t(b), temp);
        if (f > best) { best = f; if (best_staple) *best_staple = b; }
        if (flood_plain) {   // floodplains are farmed whatever the rain, if it is warm enough
            const SpeciesInfo& s = sp[size_t(b)];
            // Flood farming belongs to warm valleys (Nile, Mesopotamia, Indus); cold steppe rivers give little.
            // It is sown on the falling flood and grows in the cool season (Egypt's and Sumer's barley, emmer and
            // wheat): a summer crop needs water through the heat, which only canal works bring (Egypt's rice and
            // summer crops came with perennial irrigation, Mesopotamia's rice in the Persian era).
            const float summer = s.cool_season ? 1.0f : std::clamp(canals, 0.0f, 1.0f);
            float fl = summer * soft(temp, s.tmin, s.tmax, 3.0f) * s.yield * (s.irrigable ? 1.3f : 1.0f) * sp.adapted(size_t(b), lat) *
                       season(sp, fp, size_t(b), temp) *
                       (s.cool_season ? 1.0f - lowland_tropics(lat, elev) : 1.0f) *
                       std::clamp((temp - 6.0f) / 8.0f, 0.0f, 1.0f) * salt_yield(s, salt);
            if (fl > flood) { flood = fl; if (best_staple && best <= 0) *best_staple = b; }
        }
    }
    if (best <= 0 && flood <= 0) return 0.0f;
    float bonus = 1.0f;
    for (uint64_t m = known & sp.mask(ROLE_SIDE); m; m &= m - 1)
        if (sp.fit(size_t(std::countr_zero(m)), temp, precip, elev, lat) > 0.5f) bonus += float(fp.side_bonus);
    bonus = std::min(bonus, 1.0f + 3 * float(fp.side_bonus));
    for (uint64_t m = known & (sp.mask(ROLE_FARM_ANIMAL) | sp.mask(ROLE_HERD)); m; m &= m - 1)
        if (sp.fit(size_t(std::countr_zero(m)), temp, precip, elev, lat) > 0.5f) { bonus += float(fp.animal_bonus); break; }
    float flat = std::clamp(1.0f - float(w.rugg[c]) / 600.0f, 0.05f, 1.0f);
    {   // Olives and vines bring slopes into use that grain cannot (terraced hillsides of the Mediterranean).
        float hill = 0;
        for (uint64_t m = known & ~(sp.mask(ROLE_STAPLE) | sp.mask(ROLE_SIDE) | sp.mask(ROLE_HERD) | sp.mask(ROLE_FARM_ANIMAL)); m; m &= m - 1) {
            const int hb = std::countr_zero(m);
            if (sp[size_t(hb)].hill > 0 && sp.fit(size_t(hb), temp, precip, elev, lat) > 0.5f) hill = std::max(hill, sp[size_t(hb)].hill);
        }
        flat += (1.0f - flat) * hill;
    }
    const float arable = flat * usable * float(fp.arable_share);
    const float soil = std::clamp(float(w.soil[2 * c + 1]) / 150.0f, 0.4f, 1.6f);   // (to the map's best, 240: loess, alluvium)
    // The wet tropics feed fewer farmers than their warmth promises: leached soils, malaria, tsetse.
    const float wet_tropics = std::clamp((temp - 21.0f) / 4.0f, 0.0f, 1.0f) * std::clamp((precip - 600.0f) / 600.0f, 0.0f, 1.0f);
    float cap = w.area[c] * arable * float(fp.farm_density) * best * bonus * soil * (1.0f - float(fp.tropical_burden) * wet_tropics);
    if (flood > 0) {
        const float plain = std::min(float(fp.flood_share), usable) *
                            std::clamp(dm::log10(w.upar[c] / float(fp.flood_catchment)) + 0.5f, 0.5f, 1.5f);
        // Flood farming is what makes a desert valley rich (Nile, Mesopotamia, the lower Indus, the Oxus): where the
        // rain fails the crops, the river's water is the harvest; where the rains feed the fields, people farm the
        // uplands as much as the river and a floodplain adds little. Full below about 250 mm, the limit of dry farming
        // in the Near East (the 200-300 mm "zone of uncertainty" of Mesopotamia's rain-fed north), none by 500 mm (a
        // guess). (It was full below 300 mm and gone at 1000, which, with the Nile's density, filled the Niger, the
        // Senegal, the Don and the Volga as densely as Egypt.)
        // Canals (the tech "canals", design doc "Canals") carry it to rainy plains: a state's works lead a great river
        // to fields the rains already water, for a second crop, for wet rice where the rains alone fall short, and
        // against the drought years (the Zhengguo canal, 246 BCE, watered some 40,000 qing of the Wei valley, about
        // 1,800 km^2, and the Shiji says it made Guanzhong rich; Dujiangyan, about 256 BCE, the Chengdu plain).
        // They matter as far as the rains fall short of what the crops need: fully at 500 mm, not at all by 1,500 mm,
        // where the monsoon alone floods the paddies (a guess, about the top of the 900-2,250 mm a season of paddy rice
        // takes; so the Yellow River plain gains most, the Ganges less, the Yangtze little).
        float dry = std::clamp((500.0f - precip) / 250.0f, 0.0f, 1.0f);
        dry += (1.0f - dry) * std::clamp(canals, 0.0f, 1.0f) * std::clamp((1500.0f - precip) / 1000.0f, 0.0f, 1.0f);
        const float fcap = w.area[c] * plain * float(fp.flood_density) * flood * bonus * dry;
        cap += fcap;
        if (flood_part) *flood_part = fcap;
    }
    return cap;
}

float herd_capacity(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                    float precip, float land, float ice, uint64_t known, int* best_animal, bool riders) {
    if (best_animal) *best_animal = -1;
    const uint64_t herds = known & sp.mask(ROLE_HERD);
    if (!herds) return 0.0f;
    const float usable = land * (1.0f - ice);
    if (usable < 0.02f || ice > 0.5f) return 0.0f;
    const float elev = float(w.elev[c]), lat = float(w.lat[c]);
    const bool river = big_river(w, fp, c);   // riverside grazing in a dry land (the Nile, the Indus)
    float best = 0;
    for (uint64_t m = herds; m; m &= m - 1) {
        const int b = std::countr_zero(m);
        float f = sp.fit(size_t(b), temp, precip, elev, lat);
        if (river) f = std::max(f, herd_river_fit(sp, size_t(b), temp, lat));
        if (f > best) { best = f; if (best_animal) *best_animal = b; }
    }
    if (best <= 0) return 0.0f;
    // Grass: dense forest and true desert make poor pasture. Open grassland is a dry-climate thing: above some rain
    // the land is mostly forest (cleared later by farmers). How much rain depends on warmth, as less of it evaporates in
    // the cold: 200 mm + 30 mm per degree of mean temperature, between 300 and 600 mm, forest full 400 mm above that (a
    // guess fitted to the Mongolian steppe at -2 C and 250 mm, the forest round Moscow at 5 C and 600 mm, the steppe of
    // southern Ukraine at 10 C and 450 mm, and the savanna at 25 C, as before; it was 500 mm everywhere, with full
    // forest 600 mm above, which made the taiga pasture).
    const float wood_from = std::clamp(200.0f + 30.0f * temp, 300.0f, 600.0f);
    const float forest = std::clamp((precip - wood_from) / 400.0f, 0.0f, 0.85f);
    float grass = std::clamp(precip / 350.0f, 0.15f, 1.0f);
    if (river) grass = std::max(grass, 0.6f);
    // The tsetse fly: sleeping sickness kills cattle in the hot, wet tropical lowlands.
    const float tsetse = std::clamp((temp - 21.0f) / 4.0f, 0.0f, 1.0f) * std::clamp((precip - 700.0f) / 500.0f, 0.0f, 1.0f) *
                         std::clamp((1800.0f - elev) / 600.0f, 0.0f, 1.0f);
    const float density = float(riders ? fp.herd_density_riders : fp.herd_density);
    return w.area[c] * usable * (1.0f - forest) * grass * density * best * (1.0f - float(fp.tsetse) * tsetse);
}

float herd_river_fit(const SpeciesTable& sp, size_t b, float temp, float lat) {
    const SpeciesInfo& s = sp[b];
    return soft(temp, s.tmin, s.tmax, 3.0f) * sp.adapted(b, lat);
}

uint64_t usable_species(const World& w, const SpeciesTable& sp, const FarmParams& fp, uint32_t c, float temp,
                        float precip, uint64_t known) {
    const uint64_t raised = sp.mask(ROLE_STAPLE) | sp.mask(ROLE_SIDE) | sp.mask(ROLE_HERD) | sp.mask(ROLE_FARM_ANIMAL);
    uint64_t keep = known & ~raised;   // the dog, and species with no effect yet
    const float elev = float(w.elev[c]), lat = float(w.lat[c]);
    const bool river = big_river(w, fp, c);
    for (uint64_t m = known & raised; m; m &= m - 1) {
        const int b = std::countr_zero(m);
        const SpeciesInfo& s = sp[size_t(b)];
        bool ok = sp.fit(size_t(b), temp, precip, elev, lat) > 0.2f;   // worth the trouble of keeping
        if (!ok && river && s.role == ROLE_HERD) ok = herd_river_fit(sp, size_t(b), temp, lat) > 0.2f;   // river pasture
        if (!ok && river && s.role == ROLE_STAPLE && s.cool_season)   // a floodplain crop, as in farm_capacity (without canals)
            ok = soft(temp, s.tmin, s.tmax, 3.0f) * sp.adapted(size_t(b), lat) * (s.cool_season ? 1.0f - lowland_tropics(lat, elev) : 1.0f) > 0.2f &&
                 temp > 6.0f;
        if (ok) keep |= 1ull << b;
    }
    return keep;
}

}  // namespace sim8
