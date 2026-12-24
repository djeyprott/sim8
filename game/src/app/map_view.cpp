#include <bit>
#include "app/map_view.h"
#include "sim/names.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/rng.h"

namespace sim8 {

constexpr double kWanderAmp = 0.45;    // how far a pixel is pushed, in cell spacings
constexpr double kWanderFreq = 1.2;    // bends per cell spacing

namespace {
// Borders that wander: each pixel's place on the sphere is pushed about by smooth noise before its nearest cell is
// found, so cell edges (and the coasts and realm borders drawn along them) bend instead of running straight. The
// push is the same for every pixel at the same place, so both sides of an edge agree and a click picks the cell drawn.
// (Drawing only: the simulation never sees it.)
double grad3(int h, double x, double y, double z) {
    switch (h & 15) {
        case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
        case 4: return x + z; case 5: return -x + z; case 6: return x - z; case 7: return -x - z;
        case 8: return y + z; case 9: return -y + z; case 10: return y - z; case 11: return -y - z;
        case 12: return x + y; case 13: return -y + z; case 14: return -x + y; default: return -y - z;
    }
}
struct Perlin {
    uint8_t p[512];
    explicit Perlin(uint64_t seed) {
        uint8_t q[256];
        for (int i = 0; i < 256; ++i) q[i] = uint8_t(i);
        uint64_t st = seed;
        for (int i = 255; i > 0; --i) {
            st = st * 6364136223846793005ull + 1442695040888963407ull;
            const int j = int((st >> 33) % uint64_t(i + 1));
            std::swap(q[i], q[j]);
        }
        for (int i = 0; i < 512; ++i) p[i] = q[i & 255];
    }
    double operator()(double x, double y, double z) const {   // about -1..1
        const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
        const int X = int(fx) & 255, Y = int(fy) & 255, Z = int(fz) & 255;
        x -= fx; y -= fy; z -= fz;
        auto fade = [](double t) { return t * t * t * (t * (t * 6 - 15) + 10); };
        const double u = fade(x), v = fade(y), w = fade(z);
        const int A = p[X] + Y, AA = p[A] + Z, AB = p[A + 1] + Z, B = p[X + 1] + Y, BA = p[B] + Z, BB = p[B + 1] + Z;
        auto L = [](double t, double a, double b) { return a + t * (b - a); };
        return L(w, L(v, L(u, grad3(p[AA], x, y, z), grad3(p[BA], x - 1, y, z)), L(u, grad3(p[AB], x, y - 1, z), grad3(p[BB], x - 1, y - 1, z))),
                 L(v, L(u, grad3(p[AA + 1], x, y, z - 1), grad3(p[BA + 1], x - 1, y, z - 1)),
                   L(u, grad3(p[AB + 1], x, y - 1, z - 1), grad3(p[BB + 1], x - 1, y - 1, z - 1))));
    }
};
const Perlin& wander_noise(int axis) {
    static const Perlin n[3] = {Perlin(0x5EED0001), Perlin(0x5EED0002), Perlin(0x5EED0003)};
    return n[axis];
}
// spacing: the distance between neighbouring cell centres on the unit sphere.
void wander(double& x, double& y, double& z, double spacing) {
    const double f1 = kWanderFreq / spacing, f2 = 2.7 * f1, a1 = kWanderAmp * spacing, a2 = 0.35 * a1;
    double d[3];
    for (int k = 0; k < 3; ++k)
        d[k] = a1 * wander_noise(k)(x * f1, y * f1, z * f1) + a2 * wander_noise(k)(x * f2 + 17.3, y * f2 - 5.1, z * f2 + 9.7);
    x += d[0]; y += d[1]; z += d[2];
}
}  // namespace

const char* map_mode_name(MapMode m) {
    switch (m) {
        case MapMode::Terrain: return "Terrain";
        case MapMode::Population: return "Population";
        case MapMode::Polities: return "Polities";
        case MapMode::Technology: return "Technology";
        case MapMode::Cultures: return "Cultures";
        case MapMode::Languages: return "Languages";
        case MapMode::Families: return "Language families";
        case MapMode::Livelihood: return "Ways of life";
        case MapMode::Crops: return "Crops & herds";
        case MapMode::Food: return "Wild food";
        case MapMode::Temperature: return "Temperature";
        case MapMode::Precipitation: return "Rainfall";
        case MapMode::TempAnomaly: return "Temp anomaly";
        case MapMode::RainAnomaly: return "Rain anomaly";
        case MapMode::Fertility: return "Soil fertility";
        case MapMode::Regions: return "Regions";
        case MapMode::Trade: return "Trade";
        case MapMode::Slavery: return "Slavery";
        case MapMode::Tribes: return "Tribes";
        case MapMode::Holdings: return "Holdings";
        case MapMode::Serfdom: return "Serfdom";
        case MapMode::Disease: return "Disease";
        case MapMode::Religion: return "Religion";
        default: return "?";
    }
}

MapView::MapView(const World& world, int width, int height)
    : world_(world), palette_(world), w_(width), h_(height) {
    // bucket cells by 2-degree lat/lon so each pixel checks only nearby cells
    const int bl = 90, bw = 180;
    std::vector<std::vector<uint32_t>> bucket(size_t(bl) * bw);
    for (uint32_t c = 0; c < world.n; ++c) {
        int by = std::clamp(int((world.lat[c] + 90.0f) / 2.0f), 0, bl - 1);
        int bx = std::clamp(int((world.lon[c] + 180.0f) / 2.0f), 0, bw - 1);
        bucket[size_t(by) * bw + bx].push_back(c);
    }
    lookup_.assign(size_t(w_) * h_, -1);
    spacing_ = std::sqrt(4.0 * 3.141592653589793 / std::max<double>(world.n, 1)) * 1.07;   // (hexagons: centre to centre)
    for (int py = 0; py < h_; ++py) {
        double lat = 90.0 - (py + 0.5) * 180.0 / h_;
        double cl = std::cos(lat * 0.017453292519943295), sl = std::sin(lat * 0.017453292519943295);
        int by = std::clamp(int((lat + 90.0) / 2.0), 0, bl - 1);
        // near the poles cells are spread across many longitude buckets
        const bool all_lon = std::abs(lat) > 80;
        const int span = std::abs(lat) > 60 ? 6 : 2;
        for (int px = 0; px < w_; ++px) {
            double lon = -180.0 + (px + 0.5) * 360.0 / w_;
            double x = cl * std::cos(lon * 0.017453292519943295), y = cl * std::sin(lon * 0.017453292519943295),
                   z = sl;
            wander(x, y, z, spacing_);
            int bx = std::clamp(int((lon + 180.0) / 2.0), 0, bw - 1);
            double best = 1e9;
            int32_t bc = -1;
            for (int dy = -2; dy <= 2; ++dy) {
                int yy = by + dy;
                if (yy < 0 || yy >= bl) continue;
                const int x0 = all_lon ? 0 : bx - span, x1 = all_lon ? bw - 1 : bx + span;
                for (int xr = x0; xr <= x1; ++xr) {
                    int xx = (xr % bw + bw) % bw;
                    for (uint32_t c : bucket[size_t(yy) * bw + xx]) {
                        const float* p = &world.pos[3 * c];
                        double d = (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y) + (p[2] - z) * (p[2] - z);
                        if (d < best) { best = d; bc = int32_t(c); }
                    }
                }
            }
            lookup_[size_t(py) * w_ + px] = bc;
        }
    }
}

int32_t MapView::cell_at(int px, int py) const {
    if (px < 0 || py < 0 || px >= w_ || py >= h_) return -1;
    return lookup_[size_t(py) * w_ + px];
}

void MapView::map_xy(uint32_t c, float& x, float& y) const {
    x = (world_.lon[c] + 180.0f) / 360.0f * w_;
    y = (90.0f - world_.lat[c]) / 180.0f * h_;
}

namespace {
struct Rgb { float r, g, b; };
Rgb lerp(Rgb a, Rgb b, float t) { t = std::clamp(t, 0.0f, 1.0f); return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
Rgb ramp(const Rgb* stops, int n, float t) {
    t = std::clamp(t, 0.0f, 1.0f) * (n - 1);
    int i = std::min(int(t), n - 2);
    return lerp(stops[i], stops[i + 1], t - i);
}
const Rgb kSea = {0.16f, 0.22f, 0.30f};
// Colour scales, shared by the map and its legend.
const Rgb land_stops[] = {{0.36f, 0.55f, 0.32f}, {0.62f, 0.66f, 0.40f}, {0.62f, 0.52f, 0.38f},
                          {0.55f, 0.50f, 0.48f}, {0.78f, 0.76f, 0.74f}};
const Rgb temp_stops[] = {{0.19f, 0.21f, 0.58f}, {0.35f, 0.62f, 0.85f}, {0.95f, 0.95f, 0.80f},
                          {0.96f, 0.60f, 0.30f}, {0.70f, 0.10f, 0.15f}};
const Rgb wet_stops[] = {{0.80f, 0.68f, 0.45f}, {0.90f, 0.88f, 0.60f}, {0.45f, 0.75f, 0.45f},
                         {0.15f, 0.55f, 0.45f}, {0.10f, 0.30f, 0.60f}};
const Rgb div_stops[] = {{0.13f, 0.40f, 0.67f}, {0.93f, 0.93f, 0.93f}, {0.70f, 0.09f, 0.17f}};
const Rgb rain_stops[] = {{0.55f, 0.35f, 0.12f}, {0.93f, 0.93f, 0.90f}, {0.10f, 0.50f, 0.35f}};
const Rgb pop_stops[] = {{0.20f, 0.18f, 0.35f}, {0.40f, 0.25f, 0.50f}, {0.80f, 0.35f, 0.40f},
                         {0.98f, 0.65f, 0.30f}, {1.00f, 0.95f, 0.60f}};
const Rgb fert_stops[] = {{0.85f, 0.80f, 0.65f}, {0.70f, 0.80f, 0.40f}, {0.10f, 0.45f, 0.15f}};
const Rgb lv_col[] = {{0.55f, 0.45f, 0.30f}, {0.30f, 0.58f, 0.66f}, {0.90f, 0.78f, 0.25f}, {0.88f, 0.45f, 0.22f}};
const Rgb kNobody = {0.32f, 0.32f, 0.30f};
const Rgb serf_stops[] = {{0.80f, 0.80f, 0.55f}, {0.62f, 0.62f, 0.30f}, {0.45f, 0.35f, 0.18f}, {0.25f, 0.15f, 0.08f}};
const Rgb slave_stops[] = {{0.85f, 0.75f, 0.55f}, {0.88f, 0.50f, 0.25f}, {0.75f, 0.20f, 0.15f}, {0.40f, 0.05f, 0.10f}};
const Rgb kOtherLife = {0.42f, 0.40f, 0.36f};
// Fixed, distinct colours for the crops and herds people live on; anything else gets a hashed colour.
struct KeyColour { const char* key; Rgb c; };
const KeyColour kCropColours[] = {
    {"wheat", {0.93f, 0.76f, 0.22f}},        {"barley", {0.80f, 0.62f, 0.30f}},
    {"millet", {0.98f, 0.90f, 0.45f}},       {"rice", {0.55f, 0.85f, 0.45f}},
    {"african rice", {0.30f, 0.70f, 0.35f}}, {"maize", {0.98f, 0.55f, 0.10f}},
    {"sorghum", {0.75f, 0.35f, 0.15f}},      {"pearl millet", {0.90f, 0.45f, 0.40f}},
    {"potato", {0.70f, 0.55f, 0.85f}},       {"manioc", {0.95f, 0.40f, 0.65f}},
    {"yams", {0.85f, 0.25f, 0.45f}},         {"taro & banana", {0.30f, 0.80f, 0.75f}},
    {"sunflower", {1.00f, 0.95f, 0.20f}},    {"aurochs", {0.55f, 0.30f, 0.20f}},
    {"zebu", {0.70f, 0.42f, 0.30f}},         {"goat", {0.60f, 0.60f, 0.65f}},
    {"sheep", {0.92f, 0.92f, 0.88f}},        {"horse", {0.45f, 0.25f, 0.55f}},
    {"bactrian camel", {0.80f, 0.70f, 0.50f}}, {"dromedary", {0.90f, 0.80f, 0.55f}},
    {"llama & alpaca", {0.95f, 0.70f, 0.85f}}, {"yak", {0.25f, 0.25f, 0.35f}},
    {"reindeer", {0.55f, 0.75f, 0.95f}},
};
Rgb id_colour(uint32_t id, uint64_t salt, float lo) {
    uint64_t h = mix64(uint64_t(id) * 0x9E3779B97F4A7C15ull + salt);
    const float span = 0.95f - lo;
    return {lo + span * ((h & 255) / 255.0f), lo + span * (((h >> 8) & 255) / 255.0f), lo + span * (((h >> 16) & 255) / 255.0f)};
}
const World* g_colour_world = nullptr;   // set by render/legend, for key lookups
Rgb crop_colour(int staple) {
    if (g_colour_world && staple >= 0 && size_t(staple) < g_colour_world->species_keys.size()) {
        const std::string& key = g_colour_world->species_keys[size_t(staple)];
        for (const KeyColour& k : kCropColours)
            if (key == k.key) return k.c;
    }
    uint64_t h = mix64(uint64_t(staple) * 0x9E3779B97F4A7C15ull + 3u);
    return {0.30f + 0.65f * ((h & 255) / 255.0f), 0.30f + 0.65f * (((h >> 8) & 255) / 255.0f),
            0.30f + 0.65f * (((h >> 16) & 255) / 255.0f)};
}
}  // namespace

void good_colour(int good, float& r, float& g, float& b) {
    static const Rgb k[kGoods] = {{0.95f, 0.85f, 0.35f}, {0.70f, 0.45f, 0.25f}, {0.95f, 0.95f, 0.95f}, {0.90f, 0.45f, 0.20f},
                                  {0.55f, 0.75f, 0.90f}, {0.45f, 0.50f, 0.60f}, {0.85f, 0.35f, 0.85f}, {0.40f, 0.80f, 0.50f},
                                  {0.80f, 0.60f, 0.20f}};
    const Rgb c = good >= 0 && good < kGoods ? k[good] : Rgb{1, 1, 1};
    r = c.r; g = c.g; b = c.b;
}
void realm_colour(uint32_t polity, float& r, float& g, float& b) {
    const Rgb c = id_colour(polity, 43, 0.3f);
    r = c.r; g = c.g; b = c.b;
}

void MapView::render(MapMode mode, const MapData& d, std::vector<uint8_t>& rgba) const {
    std::vector<uint32_t> colours;
    cell_colours(mode, d, colours);
    fill(lookup_, colours, rgba);
}

void MapView::fill(const std::vector<int32_t>& lookup, const std::vector<uint32_t>& colours, std::vector<uint8_t>& rgba) {
    rgba.resize(lookup.size() * 4);
    uint32_t* px = reinterpret_cast<uint32_t*>(rgba.data());
    const uint32_t sea = colours.empty() ? 0u : colours.back();   // the last entry is the sea
    for (size_t i = 0; i < lookup.size(); ++i) {
        const int32_t c = lookup[i];
        px[i] = c >= 0 ? colours[size_t(c)] : c == -1 ? sea : 0u;
    }
}

void MapView::outline(const std::vector<int32_t>& lookup, int w, int h, const std::vector<uint32_t>& owner,
                      std::vector<uint8_t>& rgba, int width, bool wrap) {
    if (owner.empty() || lookup.size() != size_t(w) * h || rgba.size() < lookup.size() * 4) return;
    auto own = [&](size_t i) -> int64_t {
        const int32_t c = lookup[i];
        if (c == -2) return -1;                                         // off the map
        return c >= 0 && size_t(c) < owner.size() ? int64_t(owner[size_t(c)]) : 0;
    };
    std::vector<uint8_t> mark(lookup.size(), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            const int64_t a = own(i);
            if (a < 0) continue;
            auto check = [&](size_t j) {
                const int64_t b = own(j);
                if (b < 0 || a == b || (a == 0 && b == 0)) return;
                // Mark each ruled side.
                if (a) mark[i] = 1;
                if (b) mark[j] = 1;
            };
            if (x + 1 < w) check(i + 1);
            else if (wrap) check(size_t(y) * w);
            if (y + 1 < h) check(i + size_t(w));
        }
    // Widen the line inward, staying inside the same polity.
    for (int pass = 1; pass < width; ++pass) {
        std::vector<uint8_t> next = mark;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * w + x;
                if (mark[i] || own(i) <= 0) continue;
                const int64_t a = own(i);
                auto lit = [&](int xx, int yy) {
                    if (yy < 0 || yy >= h) return false;
                    if (xx < 0 || xx >= w) {
                        if (!wrap) return false;
                        xx = (xx + w) % w;
                    }
                    const size_t j = size_t(yy) * w + xx;
                    return mark[j] && own(j) == a;
                };
                if (lit(x - 1, y) || lit(x + 1, y) || lit(x, y - 1) || lit(x, y + 1)) next[i] = 1;
            }
        mark.swap(next);
    }
    // Widen the line inward, staying inside the same polity.
    for (int pass = 1; pass < width; ++pass) {
        std::vector<uint8_t> next = mark;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * w + x;
                if (mark[i] || own(i) <= 0) continue;
                const int64_t a = own(i);
                auto lit = [&](int xx, int yy) {
                    if (yy < 0 || yy >= h) return false;
                    if (xx < 0 || xx >= w) {
                        if (!wrap) return false;
                        xx = (xx + w) % w;
                    }
                    const size_t j = size_t(yy) * w + xx;
                    return mark[j] && own(j) == a;
                };
                if (lit(x - 1, y) || lit(x + 1, y) || lit(x, y - 1) || lit(x, y + 1)) next[i] = 1;
            }
        mark.swap(next);
    }
    uint32_t* px = reinterpret_cast<uint32_t*>(rgba.data());
    const uint8_t line[4] = {20, 18, 16, 255};
    uint32_t v;
    std::memcpy(&v, line, 4);
    for (size_t i = 0; i < mark.size(); ++i)
        if (mark[i]) px[i] = v;
}

void MapView::cell_colours(MapMode mode, const MapData& d, std::vector<uint32_t>& out) const {
    const World& w = world_;
    g_colour_world = &world_;
    std::vector<Rgb> col(w.n);
    for (uint32_t c = 0; c < w.n; ++c) {
        bool land = d.land[c] >= 0.5f;
        bool iced = d.ice[c] >= 0.5f;
        if (iced && mode == MapMode::Terrain) {        // grounded ice, also where it fills a sea (Hudson Bay)
            col[c] = {0.96f, 0.97f, 1.0f};
            continue;
        }
        if (!land) {
            if (iced) { col[c] = {0.82f, 0.85f, 0.92f}; continue; }   // ice filling a sea
            float depth = std::clamp(-float(w.elev[c]) / 6000.0f, 0.0f, 1.0f);
            col[c] = mode == MapMode::Terrain ? lerp({0.35f, 0.55f, 0.75f}, {0.08f, 0.15f, 0.35f}, depth) : kSea;
            if (w.cflg[c] & 8u) col[c] = {0.30f, 0.45f, 0.60f};      // inland water body
            continue;
        }
        switch (mode) {
            case MapMode::Terrain:
                col[c] = ramp(land_stops, 5, float(w.elev[c] - d.sea_level) / 4500.0f);
                break;
            case MapMode::Temperature: col[c] = ramp(temp_stops, 5, (d.temp[c] + 30.0f) / 60.0f); break;
            case MapMode::Precipitation:
                col[c] = ramp(wet_stops, 5, std::log10(std::max(d.precip[c], 10.0f) / 10.0f) / std::log10(400.0f));
                break;
            case MapMode::TempAnomaly: {
                float a = d.temp[c] - (d.replay ? w.climate_at(c, double(d.year)) : palette_.at(c, d.glacial, d.monsoon)).temp;
                col[c] = ramp(div_stops, 3, (a + 3.0f) / 6.0f);
                break;
            }
            case MapMode::RainAnomaly: {
                float base = (d.replay ? w.climate_at(c, double(d.year)) : palette_.at(c, d.glacial, d.monsoon)).precip;
                float a = base > 0 ? std::log(std::max(d.precip[c], 1e-3f) / base) : 0.0f;
                col[c] = ramp(rain_stops, 3, (a + 0.45f) / 0.9f);
                break;
            }
            case MapMode::Population: {
                float area = w.area[c] * std::max(d.land[c], 0.05f);
                float dens = c < d.pop.size() ? d.pop[c] / area : 0.0f;
                col[c] = dens <= 0 ? kNobody
                                   : ramp(pop_stops, 5, (std::log10(dens) + 3.0f) / 3.0f);   // 0.001 .. 1 per km2
                break;
            }
            case MapMode::Food: {
                float area = w.area[c] * std::max(d.land[c], 0.05f);
                float dens = c < d.capacity.size() ? d.capacity[c] / area : 0.0f;
                col[c] = dens <= 0 ? Rgb{0.30f, 0.30f, 0.30f} : ramp(fert_stops, 3, (std::log10(dens) + 3.0f) / 3.0f);
                break;
            }
            case MapMode::Livelihood: {
                uint8_t lv = c < d.livelihood.size() ? d.livelihood[c] : 255;
                col[c] = lv < 4 ? lv_col[lv] : kNobody;
                break;
            }
            case MapMode::Crops: {
                int8_t st = c < d.staple.size() ? d.staple[c] : -1;
                uint8_t lv = c < d.livelihood.size() ? d.livelihood[c] : 255;
                if (st < 0 || (lv != 2 && lv != 3)) {
                    col[c] = lv < 4 ? kOtherLife : kNobody;
                } else {
                    col[c] = crop_colour(st);
                }
                break;
            }
            case MapMode::Languages:
            case MapMode::Families: {
                const std::vector<uint32_t>& v = mode == MapMode::Languages ? d.top_language : d.top_family;
                uint32_t k = c < v.size() ? v[c] : 0xFFFFFFFFu;
                col[c] = k == 0xFFFFFFFFu ? kNobody : id_colour(k, mode == MapMode::Languages ? 17 : 29, 0.25f);
                break;
            }
            case MapMode::Polities: {
                const uint32_t o = c < d.owner.size() ? d.owner[c] : 0;
                const bool people = c < d.pop.size() && d.pop[c] > 0;
                if (!o) {
                    col[c] = people ? Rgb{0.42f, 0.42f, 0.40f} : kNobody;
                    break;
                }
                Rgb own = id_colour(o - 1, 43, 0.3f);
                // A tributary carries its overlord's colour in part.
                const uint32_t ov = o - 1 < d.overlord.size() ? d.overlord[o - 1] : 0;
                if (ov) own = lerp(own, id_colour(ov - 1, 43, 0.3f), 0.45f);
                const float ctl = c < d.control.size() ? d.control[c] : 0.0f;
                // Core full strength; provinces and the fringe paler.
                col[c] = ctl >= 0.55f ? own : ctl >= 0.3f ? lerp(own, {0.85f, 0.85f, 0.8f}, 0.3f) : lerp(own, {0.85f, 0.85f, 0.8f}, 0.55f);
                // A confederation rules people who move, not fixed land: dappled with the grassland's colour.
                if (o - 1 < d.nomad.size() && d.nomad[o - 1])
                    col[c] = lerp(col[c], {0.62f, 0.58f, 0.44f}, (mix64(uint64_t(c) * 0x9E3779B97F4A7C15ull + 7) & 1) ? 0.55f : 0.12f);
                break;
            }
            case MapMode::Technology: {
                static const Rgb ages[4] = {{0.50f, 0.46f, 0.40f}, {0.78f, 0.42f, 0.22f}, {0.88f, 0.70f, 0.25f}, {0.38f, 0.48f, 0.62f}};
                const uint8_t a = c < d.age.size() ? d.age[c] : 255;
                if (a > 3) { col[c] = kNobody; break; }
                col[c] = ages[a];
                // Lands where a realm keeps writing: lighter.
                const uint32_t o = c < d.owner.size() ? d.owner[c] : 0;
                if (o && o - 1 < d.literate.size() && d.literate[o - 1]) col[c] = lerp(col[c], {1.0f, 1.0f, 0.95f}, 0.45f);
                break;
            }
            case MapMode::Cultures: {
                uint32_t k = c < d.top_culture.size() ? d.top_culture[c] : 0xFFFFFFFFu;
                if (k == 0xFFFFFFFFu) {
                    col[c] = kNobody;
                } else {
                    uint64_t h = mix64(uint64_t(k) * 2654435761u + 7u);
                    col[c] = {0.25f + 0.7f * ((h & 255) / 255.0f), 0.25f + 0.7f * (((h >> 8) & 255) / 255.0f),
                              0.25f + 0.7f * (((h >> 16) & 255) / 255.0f)};
                }
                break;
            }
            case MapMode::Fertility: col[c] = ramp(fert_stops, 3, w.soil[2 * c + 1] / 240.0f); break;
            case MapMode::Trade: {   // the land dimmed, so the routes stand out
                const bool people = c < d.pop.size() && d.pop[c] > 0;
                col[c] = people ? Rgb{0.40f, 0.40f, 0.38f} : kNobody;
                break;
            }
            case MapMode::Slavery: {   // the share of a cell's people held as slaves
                const float p = c < d.pop.size() ? d.pop[c] : 0.0f;
                const float s = p > 0 && c < d.bond.size() ? d.bond[c] / p : 0.0f;
                col[c] = p <= 0 ? kNobody : s <= 0.005f ? Rgb{0.42f, 0.42f, 0.40f} : ramp(slave_stops, 4, std::min(1.0f, s / 0.5f));
                break;
            }
            case MapMode::Serfdom: {   // the share of a cell's free farmers bound to the soil
                const float p = c < d.pop.size() ? d.pop[c] : 0.0f;
                const float s = c < d.serf.size() ? d.serf[c] : 0.0f;
                col[c] = p <= 0 ? kNobody : s <= 0.01f ? Rgb{0.42f, 0.42f, 0.40f} : ramp(serf_stops, 4, std::min(1.0f, s / 0.8f));
                break;
            }
            case MapMode::Religion: {   // founded faiths in bright colours; folk religions dim, each its own
                const uint32_t f = c < d.faith.size() ? d.faith[c] : 0;
                if (!f) { col[c] = kNobody; break; }
                const bool founded = f - 1 < d.faith_founded.size() && d.faith_founded[f - 1];
                const Rgb k = id_colour(f - 1, 11u, founded ? 0.15f : 0.35f);
                if (founded) {   // (saturate: push away from grey)
                    const float m = (k.r + k.g + k.b) / 3.0f;
                    col[c] = {std::clamp(m + 1.6f * (k.r - m), 0.0f, 1.0f), std::clamp(m + 1.6f * (k.g - m), 0.0f, 1.0f),
                              std::clamp(m + 1.6f * (k.b - m), 0.0f, 1.0f)};
                } else {
                    const float m = (k.r + k.g + k.b) / 3.0f;
                    col[c] = {0.30f + 0.25f * (m + 0.3f * (k.r - m)), 0.30f + 0.25f * (m + 0.3f * (k.g - m)), 0.30f + 0.25f * (m + 0.3f * (k.b - m))};
                }
                break;
            }
            case MapMode::Disease: {   // raging now (red), struck lately (orange), and how many diseases are endemic (blue)
                const float p = c < d.pop.size() ? d.pop[c] : 0.0f;
                if (p <= 0) { col[c] = kNobody; break; }
                const uint64_t rg = c < d.raging.size() ? d.raging[c] : 0, en = c < d.endemic.size() ? d.endemic[c] : 0;
                const int32_t sy = c < d.sick_year.size() ? d.sick_year[c] : INT32_MIN;
                if (rg & ~en) col[c] = Rgb{0.85f, 0.10f, 0.10f};
                else if (sy != INT32_MIN && d.year - sy <= 10) col[c] = Rgb{0.90f, 0.55f, 0.20f};
                else if (en) {
                    const float k = std::min(1.0f, float(std::popcount(en)) / 8.0f);
                    col[c] = Rgb{0.55f - 0.35f * k, 0.60f - 0.30f * k, 0.70f};
                } else col[c] = Rgb{0.42f, 0.42f, 0.40f};
                break;
            }
            case MapMode::Holdings: {   // how the land is held: the crown's domain, governors, grants, fiefs; client kingdoms
                const uint32_t o = c < d.owner.size() ? d.owner[c] : 0;
                const uint32_t pk = c < d.province.size() ? d.province[c] : 0;
                if (!o) col[c] = Rgb{0.30f, 0.30f, 0.28f};
                else if (o - 1 < d.client.size() && d.client[o - 1]) col[c] = Rgb{0.55f, 0.35f, 0.70f};
                else if (pk && pk - 1 < d.feud.size() && d.feud[pk - 1]) col[c] = Rgb{0.95f, 0.30f, 0.75f};
                else if (pk && pk - 1 < d.tenure.size())
                    col[c] = d.tenure[pk - 1] == 0 ? Rgb{0.30f, 0.50f, 0.80f} : d.tenure[pk - 1] == 1 ? Rgb{0.90f, 0.65f, 0.20f} : Rgb{0.80f, 0.25f, 0.20f};
                else col[c] = Rgb{0.85f, 0.80f, 0.45f};
                if (o && c < d.fees.size() && d.fees[c] > 0) {   // knights' fees darken the land
                    const float k = 1.0f - 0.8f * d.fees[c];
                    col[c] = Rgb{col[c].r * k, col[c].g * k, col[c].b * k};
                }
                if (c < d.castle.size() && d.castle[c]) col[c] = d.castle[c] >= 2 ? Rgb{0.97f, 0.97f, 0.95f} : Rgb{0.72f, 0.72f, 0.68f};
                break;
            }
            case MapMode::Tribes: {   // each tribe its own colour; herders of no tribe pale, others dim
                const uint32_t t = c < d.tribe.size() ? d.tribe[c] : 0;
                if (t) {
                    uint32_t h = t * 2654435761u;
                    h ^= h >> 15;
                    col[c] = Rgb{0.30f + 0.6f * float(h & 255) / 255.0f, 0.30f + 0.6f * float((h >> 8) & 255) / 255.0f,
                                 0.30f + 0.6f * float((h >> 16) & 255) / 255.0f};
                } else {
                    const bool herd = c < d.livelihood.size() && d.livelihood[c] == LV_HERDING && c < d.pop.size() && d.pop[c] > 0;
                    col[c] = herd ? Rgb{0.55f, 0.53f, 0.48f} : Rgb{0.30f, 0.30f, 0.28f};
                }
                break;
            }
            case MapMode::Regions: {
                int32_t r = w.rgid[c];
                uint64_t h = mix64(uint64_t(r) * 7919u + 13u);
                col[c] = {0.45f + 0.5f * ((h & 255) / 255.0f), 0.45f + 0.5f * (((h >> 8) & 255) / 255.0f),
                          0.45f + 0.5f * (((h >> 16) & 255) / 255.0f)};
                break;
            }
            default: break;
        }
        if (iced && mode != MapMode::Terrain) col[c] = lerp(col[c], {1, 1, 1}, 0.6f);
    }
    auto pack = [](Rgb x) {
        uint8_t b[4] = {uint8_t(std::clamp(x.r, 0.0f, 1.0f) * 255), uint8_t(std::clamp(x.g, 0.0f, 1.0f) * 255),
                        uint8_t(std::clamp(x.b, 0.0f, 1.0f) * 255), 255};
        uint32_t v;
        std::memcpy(&v, b, 4);
        return v;
    };
    out.resize(size_t(w.n) + 1);
    for (uint32_t c = 0; c < w.n; ++c) out[c] = pack(col[c]);
    out[w.n] = pack(kSea);
}

void MapView::lookup_view(double x0, double y0, double step, int out_w, int out_h, std::vector<int32_t>& out) const {
    // Each pixel starts from its left neighbour's cell (or, at a row's start, the coarse lookup) and walks to
    // whichever neighbouring cell centre is nearer until none is: cells are small and pixels close, so it
    // takes a step or two.
    const World& w = world_;
    out.assign(size_t(out_w) * out_h, -2);
    constexpr double kDeg = 0.017453292519943295;
    for (int py = 0; py < out_h; ++py) {
        const double my = y0 + py * step;
        if (my < 0 || my >= h_) continue;   // off the map: transparent
        const double lat = 90.0 - my * 180.0 / h_;
        const double cl = std::cos(lat * kDeg), sl = std::sin(lat * kDeg);
        int32_t cur = -1;
        for (int px = 0; px < out_w; ++px) {
            double mx = std::fmod(x0 + px * step, double(w_));
            if (mx < 0) mx += w_;
            const double lon = -180.0 + mx * 360.0 / w_;
            double x = cl * std::cos(lon * kDeg), y = cl * std::sin(lon * kDeg), z = sl;
            wander(x, y, z, spacing_);
            if (cur < 0) cur = lookup_[size_t(std::min(int(my), h_ - 1)) * w_ + std::min(int(mx), w_ - 1)];
            if (cur < 0) {
                out[size_t(py) * out_w + px] = -1;
                continue;
            }
            auto d2 = [&](int32_t c) {
                const float* p = &w.pos[3 * size_t(c)];
                return (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y) + (p[2] - z) * (p[2] - z);
            };
            double best = d2(cur);
            for (int guard = 0; guard < 64; ++guard) {
                int32_t next = -1;
                for (int k = 0; k < w.neighbour_count(uint32_t(cur)); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(cur) + k];
                    if (m < 0) continue;
                    const double dm = d2(m);
                    if (dm < best) { best = dm; next = m; }
                }
                if (next < 0) break;
                cur = next;
            }
            out[size_t(py) * out_w + px] = cur;
        }
    }
}

Legend map_legend(MapMode mode, const MapData& d, const World& w, const NameBook* names) {
    Legend L;
    g_colour_world = &w;
    auto grad = [&](const Rgb* stops, int n, std::initializer_list<const char*> labels) {
        int i = 0;
        for (const char* l : labels) {
            if (i >= n) break;
            L.gradient.push_back({stops[i].r, stops[i].g, stops[i].b, l});
            ++i;
        }
    };
    auto sw = [&](Rgb c, std::string label) { L.swatches.push_back({c.r, c.g, c.b, std::move(label)}); };
    const char* pale = "Paler land is under ice.";
    switch (mode) {
        case MapMode::Terrain:
            L.title = "Height above today's sea level";
            grad(land_stops, 5, {"0 m", "1100", "2250", "3400", "4500+"});
            sw({0.96f, 0.97f, 1.0f}, "ice sheet");
            sw({0.35f, 0.55f, 0.75f}, "shallow sea");
            sw({0.08f, 0.15f, 0.35f}, "deep sea");
            sw({0.30f, 0.45f, 0.60f}, "lake or inland sea");
            break;
        case MapMode::Population:
            L.title = "People per km\xc2\xb2 of land (log scale)";
            grad(pop_stops, 5, {"0.001", "0.006", "0.03", "0.2", "1+"});
            sw(kNobody, "nobody");
            L.note = pale;
            break;
        case MapMode::Languages:
            L.title = "Languages";
            L.note = "Each colour is one language (of the largest group).";
            sw(kNobody, "nobody");
            break;
        case MapMode::Families: {
            L.title = "Language families";
            std::vector<std::pair<int, uint32_t>> count;   // (cells, family)
            for (uint32_t f : d.top_family) {
                if (f == 0xFFFFFFFFu) continue;
                auto it = std::find_if(count.begin(), count.end(), [&](auto& p) { return p.second == f; });
                if (it == count.end()) count.push_back({1, f});
                else ++it->first;
            }
            std::sort(count.begin(), count.end(), [](auto& a, auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
            const size_t shown = std::min<size_t>(count.size(), 12);
            for (size_t i = 0; i < shown; ++i)
                sw(id_colour(count[i].second, 29, 0.25f),
                   names ? names->family(count[i].second) + " (" + std::to_string(count[i].first) + " cells)"
                         : "family " + std::to_string(count[i].second));
            if (count.size() > shown) L.note = std::to_string(count.size() - shown) + " smaller families not listed.";
            sw(kNobody, "nobody");
            break;
        }
        case MapMode::Polities: {
            L.title = "Polities";
            std::vector<std::pair<float, uint32_t>> big;
            for (uint32_t p = 0; p < d.polity_pop.size(); ++p)
                if (d.polity_pop[p] > 0) big.push_back({d.polity_pop[p], p});
            std::sort(big.begin(), big.end(), [](auto& a, auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
            const size_t shown = std::min<size_t>(big.size(), 10);
            for (size_t i = 0; i < shown; ++i) {
                Rgb own = id_colour(big[i].second, 43, 0.3f);
                const uint32_t ov = big[i].second < d.overlord.size() ? d.overlord[big[i].second] : 0;
                if (ov) own = lerp(own, id_colour(ov - 1, 43, 0.3f), 0.45f);
                char n[32];
                std::snprintf(n, sizeof n, " (%.0fk)", big[i].first / 1000.0f);
                sw(own, (names ? names->polity(big[i].second) : "polity " + std::to_string(big[i].second)) + n);
            }
            sw({0.42f, 0.42f, 0.40f}, "people under no ruler");
            L.note = "Paler: provinces and the fringe of a polity's reach. Tributaries are tinted toward their overlord. "
                     "Dappled: a confederation of herding clans.";
            if (big.size() > shown) L.note += " " + std::to_string(big.size() - shown) + " smaller polities not listed.";
            break;
        }
        case MapMode::Technology:
            L.title = "Metals in use by the largest group in each cell";
            sw({0.50f, 0.46f, 0.40f}, "stone");
            sw({0.78f, 0.42f, 0.22f}, "copper");
            sw({0.88f, 0.70f, 0.25f}, "bronze");
            sw({0.38f, 0.48f, 0.62f}, "iron");
            sw(lerp({0.88f, 0.70f, 0.25f}, {1.0f, 1.0f, 0.95f}, 0.45f), "lighter: held by a realm that writes");
            sw(kNobody, "nobody");
            L.note = "Ages are regional: they show what people know, not a date.";
            break;
        case MapMode::Cultures:
            L.title = "Cultures";
            L.note = "Each colour is one culture (the largest in the cell).";
            sw(kNobody, "nobody");
            break;
        case MapMode::Livelihood:
            L.title = "Way of life of most people in the cell";
            sw(lv_col[0], "foragers");
            sw(lv_col[1], "fishers and foragers (coasts, rivers)");
            sw(lv_col[2], "farmers");
            sw(lv_col[3], "herders");
            sw(kNobody, "nobody");
            L.note = pale;
            break;
        case MapMode::Crops: {
            L.title = "Main crop or herd (farmers and herders)";
            // The crops and herds on the map now, most widespread first.
            std::vector<std::pair<int, int>> count;   // (cells, staple)
            for (size_t c = 0; c < d.staple.size() && c < d.livelihood.size(); ++c) {
                int8_t st = d.staple[c];
                if (st < 0 || (d.livelihood[c] != 2 && d.livelihood[c] != 3)) continue;
                auto it = std::find_if(count.begin(), count.end(), [&](auto& p) { return p.second == st; });
                if (it == count.end()) count.push_back({1, st});
                else ++it->first;
            }
            std::sort(count.begin(), count.end(), [](auto& a, auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
            const size_t shown = std::min<size_t>(count.size(), 14);
            for (size_t i = 0; i < shown; ++i) {
                const int st = count[i].second;
                std::string name = st < int(w.species_names.size()) && !w.species_names[size_t(st)].empty()
                                       ? w.species_names[size_t(st)]
                                       : st < int(w.species_keys.size()) ? w.species_keys[size_t(st)] : "?";
                sw(crop_colour(st), name);
            }
            if (count.size() > shown) L.note = std::to_string(count.size() - shown) + " more not listed.";
            if (count.empty()) L.note = "Nobody farms or herds yet.";
            sw(kOtherLife, "foragers and fishers");
            sw(kNobody, "nobody");
            break;
        }
        case MapMode::Food:
            L.title = "Wild food: foragers it could feed per km\xc2\xb2 (log)";
            grad(fert_stops, 3, {"0.001", "0.03", "1"});
            sw(kNobody, "none (ice, bare rock)");
            break;
        case MapMode::Temperature:
            L.title = "Mean annual temperature";
            grad(temp_stops, 5, {"-30 C", "-15", "0", "15", "30+"});
            break;
        case MapMode::Precipitation:
            L.title = "Annual rainfall (log scale)";
            grad(wet_stops, 5, {"10 mm", "45", "200", "900", "4000+"});
            break;
        case MapMode::TempAnomaly:
            L.title = "Temperature against the climate's normal";
            grad(div_stops, 3, {"-3 C", "0", "+3 C"});
            L.note = "Regional drift, weather, droughts, eruptions.";
            break;
        case MapMode::RainAnomaly:
            L.title = "Rainfall against the climate's normal";
            grad(rain_stops, 3, {"-36%", "0", "+57%"});
            L.note = "Megadroughts and wet eras show up here.";
            break;
        case MapMode::Fertility:
            L.title = "Soil fertility";
            grad(fert_stops, 3, {"poor", "average", "rich"});
            break;
        case MapMode::Holdings:
            L.title = "How the land is held";
            sw({0.85f, 0.80f, 0.45f}, "the crown's own domain (and realms without provinces)");
            sw({0.30f, 0.50f, 0.80f}, "provinces under appointed governors");
            sw({0.90f, 0.65f, 0.20f}, "provinces granted for service");
            sw({0.80f, 0.25f, 0.20f}, "provinces held by right of birth");
            sw({0.55f, 0.35f, 0.70f}, "client kingdoms");
            sw({0.95f, 0.30f, 0.75f}, "provinces whose lords are at private war");
            sw({0.40f, 0.20f, 0.15f}, "darker: land granted to knights as fees");
            sw({0.72f, 0.72f, 0.68f}, "a castle of earth and timber");
            sw({0.97f, 0.97f, 0.95f}, "a keep of stone");
            break;
        case MapMode::Tribes:
            L.title = "Tribes of the herders";
            sw({0.55f, 0.53f, 0.48f}, "herders of no tribe");
            sw({0.30f, 0.30f, 0.28f}, "others");
            L.note = "Each colour is one tribe. Herders join tribes in a confederation's land; a tribe outlives its confederation.";
            break;
        case MapMode::Religion:
            L.title = "Faith of most of the people";
            sw({0.85f, 0.30f, 0.20f}, "bright: faiths founded by prophets (each its own colour)");
            sw({0.42f, 0.40f, 0.38f}, "dim: the folk religions of their peoples");
            L.note = "Founded faiths spread by presence, missionaries along trade, rulers who convert, and in hard times.";
            break;
        case MapMode::Disease:
            L.title = "Disease";
            sw({0.85f, 0.10f, 0.10f}, "an epidemic raging this year");
            sw({0.90f, 0.55f, 0.20f}, "struck in the last ten years");
            sw({0.48f, 0.53f, 0.70f}, "diseases endemic (darker: more of them)");
            sw({0.42f, 0.42f, 0.40f}, "none");
            L.note = "Crowd diseases stay endemic where people are many; elsewhere they come back in waves, once a new generation has no defence.";
            break;
        case MapMode::Serfdom:
            L.title = "Share of the farmers bound to the soil as serfs";
            grad(serf_stops, 4, {"a few", "", "", "four in five"});
            sw({0.42f, 0.42f, 0.40f}, "none: free peasants");
            L.note = "Serfdom spreads where lords hold the land, danger drives free men to them, and hands are scarce; towns and markets loosen it.";
            break;
        case MapMode::Slavery:
            L.title = "Share of the people held as slaves";
            grad(slave_stops, 4, {"a few", "", "", "half or more"});
            sw({0.42f, 0.42f, 0.40f}, "none");
            L.note = "Slaves keep their own people and tongue until they take up their masters'.";
            break;
        case MapMode::Trade: {
            L.title = "Trade routes (this year)";
            for (int g = 0; g < kGoods; ++g) {
                float r, gg, b;
                good_colour(g, r, gg, b);
                sw({r, gg, b}, good_name(g));
            }
            sw({0.9f, 0.1f, 0.25f}, "a merchant house's own route");
            L.note = "Each route is coloured by what it carries most; thicker carries more.";
            break;
        }
        case MapMode::Regions:
            L.title = "Regions";
            L.note = "Each colour is one baked region (the units of climate drift).";
            break;
        default: break;
    }
    return L;
}

}  // namespace sim8
