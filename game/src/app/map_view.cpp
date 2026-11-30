#include "app/map_view.h"

#include <algorithm>
#include <cmath>

#include "core/rng.h"

namespace sim8 {

const char* map_mode_name(MapMode m) {
    switch (m) {
        case MapMode::Terrain: return "Terrain";
        case MapMode::Population: return "Population";
        case MapMode::Cultures: return "Cultures";
        case MapMode::Livelihood: return "Ways of life";
        case MapMode::Crops: return "Crops & herds";
        case MapMode::Food: return "Wild food";
        case MapMode::Temperature: return "Temperature";
        case MapMode::Precipitation: return "Rainfall";
        case MapMode::TempAnomaly: return "Temp anomaly";
        case MapMode::RainAnomaly: return "Rain anomaly";
        case MapMode::Fertility: return "Soil fertility";
        case MapMode::Regions: return "Regions";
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
}  // namespace

void MapView::render(MapMode mode, const MapData& d, std::vector<uint8_t>& rgba) const {
    const World& w = world_;
    std::vector<Rgb> col(w.n);
    static const Rgb land_stops[] = {{0.36f, 0.55f, 0.32f}, {0.62f, 0.66f, 0.40f}, {0.62f, 0.52f, 0.38f},
                                     {0.55f, 0.50f, 0.48f}, {0.78f, 0.76f, 0.74f}};
    static const Rgb temp_stops[] = {{0.19f, 0.21f, 0.58f}, {0.35f, 0.62f, 0.85f}, {0.95f, 0.95f, 0.80f},
                                     {0.96f, 0.60f, 0.30f}, {0.70f, 0.10f, 0.15f}};
    static const Rgb wet_stops[] = {{0.80f, 0.68f, 0.45f}, {0.90f, 0.88f, 0.60f}, {0.45f, 0.75f, 0.45f},
                                    {0.15f, 0.55f, 0.45f}, {0.10f, 0.30f, 0.60f}};
    static const Rgb div_stops[] = {{0.13f, 0.40f, 0.67f}, {0.93f, 0.93f, 0.93f}, {0.70f, 0.09f, 0.17f}};
    static const Rgb rain_stops[] = {{0.55f, 0.35f, 0.12f}, {0.93f, 0.93f, 0.90f}, {0.10f, 0.50f, 0.35f}};
    static const Rgb pop_stops[] = {{0.20f, 0.18f, 0.35f}, {0.40f, 0.25f, 0.50f}, {0.80f, 0.35f, 0.40f},
                                    {0.98f, 0.65f, 0.30f}, {1.00f, 0.95f, 0.60f}};
    static const Rgb fert_stops[] = {{0.85f, 0.80f, 0.65f}, {0.70f, 0.80f, 0.40f}, {0.10f, 0.45f, 0.15f}};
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
                col[c] = dens <= 0 ? Rgb{0.30f, 0.30f, 0.30f}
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
                static const Rgb lv_col[] = {{0.55f, 0.45f, 0.30f}, {0.30f, 0.58f, 0.66f}, {0.90f, 0.78f, 0.25f},
                                             {0.88f, 0.45f, 0.22f}};
                uint8_t lv = c < d.livelihood.size() ? d.livelihood[c] : 255;
                col[c] = lv < 4 ? lv_col[lv] : Rgb{0.32f, 0.32f, 0.30f};
                break;
            }
            case MapMode::Crops: {
                int8_t st = c < d.staple.size() ? d.staple[c] : -1;
                uint8_t lv = c < d.livelihood.size() ? d.livelihood[c] : 255;
                if (st < 0 || (lv != 2 && lv != 3)) {
                    col[c] = lv < 4 ? Rgb{0.42f, 0.40f, 0.36f} : Rgb{0.32f, 0.32f, 0.30f};
                } else {
                    uint64_t h = mix64(uint64_t(st) * 0x9E3779B97F4A7C15ull + 3u);
                    col[c] = {0.30f + 0.65f * ((h & 255) / 255.0f), 0.30f + 0.65f * (((h >> 8) & 255) / 255.0f),
                              0.30f + 0.65f * (((h >> 16) & 255) / 255.0f)};
                }
                break;
            }
            case MapMode::Cultures: {
                uint32_t k = c < d.top_culture.size() ? d.top_culture[c] : 0xFFFFFFFFu;
                if (k == 0xFFFFFFFFu) {
                    col[c] = {0.32f, 0.32f, 0.30f};
                } else {
                    uint64_t h = mix64(uint64_t(k) * 2654435761u + 7u);
                    col[c] = {0.25f + 0.7f * ((h & 255) / 255.0f), 0.25f + 0.7f * (((h >> 8) & 255) / 255.0f),
                              0.25f + 0.7f * (((h >> 16) & 255) / 255.0f)};
                }
                break;
            }
            case MapMode::Fertility: col[c] = ramp(fert_stops, 3, w.soil[2 * c + 1] / 240.0f); break;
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
    rgba.resize(size_t(w_) * h_ * 4);
    for (size_t i = 0; i < lookup_.size(); ++i) {
        Rgb x = lookup_[i] >= 0 ? col[lookup_[i]] : kSea;
        rgba[4 * i + 0] = uint8_t(std::clamp(x.r, 0.0f, 1.0f) * 255);
        rgba[4 * i + 1] = uint8_t(std::clamp(x.g, 0.0f, 1.0f) * 255);
        rgba[4 * i + 2] = uint8_t(std::clamp(x.b, 0.0f, 1.0f) * 255);
        rgba[4 * i + 3] = 255;
    }
}

}  // namespace sim8
