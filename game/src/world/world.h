#pragma once
// The baked world (.s8w), loaded into parallel arrays. Read-only during a game.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sim8 {

struct World {
    // header
    uint32_t frequency = 0;
    uint32_t n = 0;                 // cells
    std::string baker_version;
    uint64_t file_hash = 0;         // FNV-1a of the file; saves record it
    std::string meta_json;
    std::vector<std::string> species_keys;    // SPCM bit -> key ("wheat", "aurochs"), from META
    std::vector<std::string> species_names;   // what each becomes ("wheat", "taurine cattle")

    // grid
    std::vector<float> pos;          // 3 per cell, unit vectors
    std::vector<float> lon, lat;     // degrees, derived
    std::vector<float> area;         // km^2
    std::vector<int32_t> nbrs;       // 6 per cell, -1 padding for pentagons
    std::vector<int32_t> nedg;       // 6 per cell
    std::vector<float> corners;      // 3 per corner
    std::vector<int32_t> ccrn;       // 6 per cell
    std::vector<int32_t> edges;      // 2 per edge
    std::vector<float> edge_len, edge_border;
    std::vector<uint8_t> eflg;

    // terrain
    std::vector<int16_t> hyps;       // 17 per cell
    std::vector<int16_t> elev;
    std::vector<uint16_t> rugg;
    std::vector<uint8_t> soil;       // 2 per cell: class, fertility
    std::vector<uint32_t> cflg;

    // rivers
    std::vector<int32_t> down, topo;
    std::vector<float> upar;
    std::vector<uint8_t> rord;

    // regions, resources, species
    std::vector<int32_t> rgid, rgmr;
    std::vector<uint32_t> rsrc;      // 3 per deposit
    std::vector<uint64_t> spcm;

    // climate snapshots [K][N]
    std::vector<int32_t> cyrs;
    std::vector<int16_t> tmea, tamp;
    std::vector<uint16_t> pann;
    std::vector<uint8_t> psea;
    std::vector<uint8_t> fsum;   // one layer: the share of a cell's river water from warm-season rain, 0-255 (empty: none)

    // ice and sea level [KI][N]
    std::vector<int32_t> icyr, slyr;
    std::vector<uint8_t> icef;
    std::vector<float> slvl;
    std::vector<uint32_t> ice_by_level;   // derived: ice frames sorted by sea level (lowest first)

    int regions() const;
    int neighbour_count(uint32_t c) const { return nbrs[6 * c + 5] < 0 ? 5 : 6; }

    // Fraction of a cell above the given sea level (m), from its 17 elevation quantiles.
    float land_fraction(uint32_t c, float sea_level) const;
    float sea_level_at(double year) const;          // m, interpolated
    float ice_at(uint32_t c, double year) const;    // 0..1, interpolated
    struct Climate { float temp, amp, precip, seasonality; };
    Climate climate_at(uint32_t c, double year) const;   // blended between snapshots
    Climate snapshot(int k, uint32_t c) const;
    int snapshot_index(int32_t year) const;              // -1 if no snapshot has that year
    // Ice for a given global sea level (m): the ICE-6G frames read as "this much ice looks like this",
    // so a cold era can regrow ice sheets.
    float ice_at_sea_level(uint32_t c, float sea_level) const;

    static World load(const std::string& path);     // throws std::runtime_error
};

// Year helpers: the simulation counts astronomical years (0 = 1 BCE, -9999 = 10,000 BCE).
std::string format_year(int64_t year);
// A day of the year (0..364, a 365-day year) as "14 March"; with a year, "14 March 1203 BCE".
std::string format_day(int day);
std::string format_date(int64_t year, int day);
constexpr int kDaysPerYear = 365;

}  // namespace sim8
