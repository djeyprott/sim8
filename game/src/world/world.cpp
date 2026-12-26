#include "core/dmath.h"
#include "world/world.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>

#include "core/hash.h"

namespace sim8 {

namespace {

constexpr uint32_t kHeaderSize = 128;
constexpr uint32_t kEntrySize = 48;

#pragma pack(push, 1)
struct Header {
    char magic[8];
    uint16_t vmaj, vmin;
    uint32_t header_size, section_count, flags;
    uint64_t table_offset;
    uint32_t frequency, cell_count;
    double rotation[4];
    char baker[56];
};
struct Entry {
    char id[4];
    uint8_t dtype, comps, compression, reserved;
    uint64_t count, offset, stored, raw;
    uint32_t crc, reserved2;
};
#pragma pack(pop)
static_assert(sizeof(Header) == kHeaderSize, "header layout");
static_assert(sizeof(Entry) == kEntrySize, "entry layout");

size_t dtype_size(uint8_t t) {
    switch (t) {
        case 1: case 2: case 11: return 1;
        case 3: case 4: return 2;
        case 5: case 6: case 9: return 4;
        case 7: case 8: case 10: return 8;
        default: return 0;
    }
}

struct Sections {
    std::vector<char> buf;
    std::map<std::string, Entry> entries;

    template <class T>
    std::vector<T> get(const char* id, uint8_t want_dtype, bool required = true) const {
        auto it = entries.find(std::string(id, 4));
        if (it == entries.end()) {
            if (required) throw std::runtime_error(std::string("world file is missing section ") + id);
            return {};
        }
        const Entry& e = it->second;
        if (e.dtype != want_dtype || dtype_size(e.dtype) != sizeof(T))
            throw std::runtime_error(std::string("section ") + id + " has an unexpected type");
        std::vector<T> v(e.raw / sizeof(T));
        std::memcpy(v.data(), buf.data() + e.offset, e.raw);
        return v;
    }
};

}  // namespace

World World::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot open world file " + path);
    Sections s;
    s.buf.resize(size_t(f.tellg()));
    f.seekg(0);
    f.read(s.buf.data(), std::streamsize(s.buf.size()));
    if (s.buf.size() < kHeaderSize) throw std::runtime_error("world file too small");

    Header h;
    std::memcpy(&h, s.buf.data(), sizeof h);
    if (std::memcmp(h.magic, "SIM8WRLD", 8) != 0) throw std::runtime_error(path + " is not a sim8 world file");
    if (h.vmaj != 1) throw std::runtime_error("unsupported world file version");
    for (uint32_t i = 0; i < h.section_count; ++i) {
        Entry e;
        std::memcpy(&e, s.buf.data() + h.table_offset + size_t(i) * kEntrySize, sizeof e);
        if (e.compression != 0) throw std::runtime_error("compressed sections are not supported");
        if (e.offset + e.raw > s.buf.size()) throw std::runtime_error("world file is truncated");
        if (crc32(s.buf.data() + e.offset, e.raw) != e.crc)
            throw std::runtime_error("world file section " + std::string(e.id, 4) + " failed its checksum");
        s.entries[std::string(e.id, 4)] = e;
    }

    World w;
    w.frequency = h.frequency;
    w.n = h.cell_count;
    w.baker_version = std::string(h.baker, strnlen(h.baker, sizeof h.baker));
    Hasher fh;
    fh.bytes(s.buf.data(), s.buf.size());
    w.file_hash = fh.h;

    w.pos = s.get<float>("CPOS", 9);
    w.area = s.get<float>("AREA", 9);
    w.nbrs = s.get<int32_t>("NBRS", 6);
    w.nedg = s.get<int32_t>("NEDG", 6);
    w.ccrn = s.get<int32_t>("CCRN", 6);
    w.corners = s.get<float>("CORN", 9);
    w.edges = s.get<int32_t>("EDGC", 6);
    w.edge_len = s.get<float>("EDGL", 9);
    w.edge_border = s.get<float>("EDGB", 9);
    w.eflg = s.get<uint8_t>("EFLG", 1);
    w.hyps = s.get<int16_t>("HYPS", 4);
    w.elev = s.get<int16_t>("ELEV", 4);
    w.rugg = s.get<uint16_t>("RUGG", 3);
    w.soil = s.get<uint8_t>("SOIL", 1);
    w.cflg = s.get<uint32_t>("CFLG", 5);
    w.down = s.get<int32_t>("DOWN", 6);
    w.topo = s.get<int32_t>("TOPO", 6);
    w.upar = s.get<float>("UPAR", 9);
    w.rord = s.get<uint8_t>("RORD", 1);
    w.rgid = s.get<int32_t>("RGID", 6);
    w.rgmr = s.get<int32_t>("RGMR", 6);
    w.rsrc = s.get<uint32_t>("RSRC", 5);
    w.spcm = s.get<uint64_t>("SPCM", 7);
    w.cyrs = s.get<int32_t>("CYRS", 6);
    w.tmea = s.get<int16_t>("TMEA", 4);
    w.tamp = s.get<int16_t>("TAMP", 4);
    w.pann = s.get<uint16_t>("PANN", 3);
    w.psea = s.get<uint8_t>("PSEA", 1);
    w.fsum = s.get<uint8_t>("FSUM", 1, false);
    w.icyr = s.get<int32_t>("ICYR", 6, false);
    w.icef = s.get<uint8_t>("ICEF", 1, false);
    w.slyr = s.get<int32_t>("SLYR", 6, false);
    w.slvl = s.get<float>("SLVL", 9, false);
    auto meta = s.get<uint8_t>("META", 11, false);
    w.meta_json.assign(meta.begin(), meta.end());

    if (w.pos.size() != size_t(w.n) * 3 || w.nbrs.size() != size_t(w.n) * 6 || w.hyps.size() != size_t(w.n) * 17)
        throw std::runtime_error("world file sections disagree on the cell count");
    if (w.tmea.size() != w.cyrs.size() * w.n) throw std::runtime_error("climate sections have the wrong size");
    if (!w.fsum.empty() && w.fsum.size() != w.n) throw std::runtime_error("FSUM has the wrong size");

    w.lon.resize(w.n);
    w.lat.resize(w.n);
    for (uint32_t c = 0; c < w.n; ++c) {
        const float* p = &w.pos[3 * c];
        w.lon[c] = float(dm::atan2(p[1], p[0]) * 57.29577951308232);
        w.lat[c] = float(dm::asin(std::clamp(p[2], -1.0f, 1.0f)) * 57.29577951308232);
    }
    // Species names from META: {"bit": N, "key": "...", "wild": "...", "becomes": "...", ...} in bit order.
    {
        const std::string& m = w.meta_json;
        size_t at = m.find("\"species\": [");
        size_t end = at == std::string::npos ? at : m.find("\n ]", at);
        auto field = [&](const char* name, size_t from, size_t to) -> std::string {
            std::string tag = std::string("\"") + name + "\": \"";
            size_t k = m.find(tag, from);
            if (k == std::string::npos || k > to) return {};
            k += tag.size();
            return m.substr(k, m.find('"', k) - k);
        };
        while (at != std::string::npos && at < end) {
            size_t open = m.find('{', at);
            if (open == std::string::npos || open > end) break;
            size_t close = m.find('}', open);
            w.species_keys.push_back(field("key", open, close));
            w.species_names.push_back(field("becomes", open, close));
            at = close;
        }
    }
    // Ice frames ordered by sea level, so ice can be looked up by "how much ice" as well as by year.
    w.ice_by_level.resize(w.slvl.size());
    for (size_t k = 0; k < w.ice_by_level.size(); ++k) w.ice_by_level[k] = uint32_t(k);
    std::stable_sort(w.ice_by_level.begin(), w.ice_by_level.end(),
                     [&](uint32_t a, uint32_t b) { return w.slvl[a] < w.slvl[b]; });
    return w;
}

int World::regions() const {
    int m = -1;
    for (int32_t r : rgid) m = std::max(m, r);
    return m + 1;
}

float World::land_fraction(uint32_t c, float sea_level) const {
    const int16_t* h = &hyps[size_t(c) * 17];
    int i = 0;
    while (i < 17 && h[i] <= sea_level) ++i;
    if (i == 0) return 1.0f;
    if (i == 17) return 0.0f;
    float t = (sea_level - h[i - 1]) / float(h[i] - h[i - 1]);
    float below = (i - 1 + t) / 16.0f;
    return 1.0f - below;
}

namespace {
// index k and weight t such that the value at `year` = (1-t)*v[k] + t*v[k+1]
void bracket(const std::vector<int32_t>& years, double year, size_t& k, double& t) {
    if (years.size() < 2 || year <= years.front()) { k = 0; t = 0; return; }
    if (year >= years.back()) { k = years.size() - 2; t = 1; return; }
    k = size_t(std::upper_bound(years.begin(), years.end(), year) - years.begin()) - 1;
    t = (year - years[k]) / double(years[k + 1] - years[k]);
}
}  // namespace

float World::sea_level_at(double year) const {
    if (slvl.empty()) return 0.0f;
    size_t k; double t;
    bracket(slyr, year, k, t);
    if (slvl.size() == 1) return slvl[0];
    return float((1 - t) * slvl[k] + t * slvl[k + 1]);
}

float World::ice_at(uint32_t c, double year) const {
    if (icef.empty()) return 0.0f;
    size_t k; double t;
    bracket(icyr, year, k, t);
    float a = icef[k * n + c] / 255.0f, b = icef[(k + 1) * n + c] / 255.0f;
    return float((1 - t) * a + t * b);
}

World::Climate World::climate_at(uint32_t c, double year) const {
    size_t k; double t;
    bracket(cyrs, year, k, t);
    size_t a = k * n + c, b = (k + 1) * n + c;
    auto lerp = [t](double x, double y) { return float((1 - t) * x + t * y); };
    return {lerp(tmea[a] / 100.0, tmea[b] / 100.0), lerp(tamp[a] / 100.0, tamp[b] / 100.0),
            lerp(pann[a], pann[b]), lerp(psea[a], psea[b])};
}

float World::ice_at_sea_level(uint32_t c, float sea_level) const {
    const size_t k = ice_by_level.size();
    if (k == 0 || icef.empty()) return 0.0f;
    auto ice = [&](size_t i) { return icef[size_t(ice_by_level[i]) * n + c] / 255.0f; };
    if (sea_level <= slvl[ice_by_level[0]]) return ice(0);
    if (sea_level >= slvl[ice_by_level[k - 1]]) return ice(k - 1);
    size_t lo = 0, hi = k - 1;   // binary search: slvl[order[lo]] <= sea_level < slvl[order[hi]]
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        (slvl[ice_by_level[mid]] <= sea_level ? lo : hi) = mid;
    }
    size_t i = lo;
    float a = slvl[ice_by_level[i]], b = slvl[ice_by_level[i + 1]];
    float t = b > a ? (sea_level - a) / (b - a) : 1.0f;
    return (1 - t) * ice(i) + t * ice(i + 1);
}

int World::snapshot_index(int32_t year) const {
    for (size_t k = 0; k < cyrs.size(); ++k)
        if (cyrs[k] == year) return int(k);
    return -1;
}

World::Climate World::snapshot(int k, uint32_t c) const {
    size_t a = size_t(k) * n + c;
    return {tmea[a] / 100.0f, tamp[a] / 100.0f, float(pann[a]), float(psea[a])};
}

std::string format_day(int day) {
    static const char* names[] = {"January", "February", "March", "April", "May", "June", "July",
                                  "August", "September", "October", "November", "December"};
    static const int len[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    day = ((day % 365) + 365) % 365;
    int m = 0;
    while (day >= len[m]) day -= len[m++];
    return std::to_string(day + 1) + " " + names[m];
}

std::string format_date(int64_t year, int day) { return format_day(day) + " " + format_year(year); }

std::string format_year(int64_t year) {
    if (year <= 0) return std::to_string(1 - year) + " BCE";
    return std::to_string(year) + " CE";
}

}  // namespace sim8
