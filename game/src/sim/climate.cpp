#include "core/dmath.h"
#include "sim/climate.h"

#include <algorithm>
#include <cmath>

namespace sim8 {

namespace {
struct Pt { double x, y; };
template <size_t N>
float piecewise(const Pt (&p)[N], double x) {
    if (x <= p[0].x) return float(p[0].y);
    for (size_t i = 1; i < N; ++i)
        if (x <= p[i].x) return float(p[i - 1].y + (p[i].y - p[i - 1].y) * (x - p[i - 1].x) / (p[i].x - p[i - 1].x));
    return float(p[N - 1].y);
}
}  // namespace

float earth_glacial(double year) {
    // Last Glacial Maximum, Heinrich Stadial 1, the Bolling-Allerod warming, the
    // Younger Dryas and its abrupt end, then the Holocene.
    static const Pt p[] = {{-19050, 0.00}, {-14800, 0.30}, {-14600, 0.70}, {-12900, 0.65}, {-12700, 0.50},
                           {-9800, 0.50},  {-9600, 0.88},  {-8063, 0.92},  {-6500, 1.00}};
    return piecewise(p, year);
}

float earth_monsoon(double year) {
    // The African Humid Period: strong monsoons from the early Holocene, a Green
    // Sahara peaking around 6000 BCE, then drying toward today.
    static const Pt p[] = {{-10000, 0.10}, {-9000, 0.60}, {-8063, 0.80}, {-5500, 1.00}, {-4313, 0.90},
                           {-2500, 0.50},  {-300, 0.25},  {1996, 0.00}};
    return piecewise(p, year);
}

float equilibrium_sea_level(float glacial) {
    static const Pt p[] = {{0.0, -130}, {0.3, -110}, {0.5, -80}, {0.7, -62}, {0.8, -30}, {0.88, 0}};
    return piecewise(p, glacial);
}

ClimatePalette::ClimatePalette(const World& world) : w_(world) {
    // Glacial stages, coldest first: their snapshot year, their place on the dial,
    // and how much Green-Sahara monsoon is already inside the snapshot.
    const int32_t years[kStages] = {-19050, -13900, -10350, -11850, -8063, 0};
    const float g[kStages] = {0.0f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f};
    const float m[kStages] = {0, 0, 0, 0, 0.75f, 0};
    pi_ = int(w_.cyrs.size()) - 1;
    mh_ = w_.snapshot_index(-4313);
    if (mh_ < 0) { mh_ = pi_; complete_ = false; }
    int yds = w_.snapshot_index(-10350);
    if (yds < 0) { yds = 0; complete_ = false; }
    for (int i = 0; i < kStages; ++i) {
        stage_g_[i] = g[i];
        stage_m_[i] = m[i];
        stage_[i] = i == kStages - 1 ? pi_ : w_.snapshot_index(years[i]);
        if (stage_[i] < 0) { stage_[i] = yds; stage_m_[i] = 0; complete_ = false; }
    }
    // Anomalies against today, once per cell. A stage's own monsoon share is removed,
    // so the monsoon dial alone decides how green the Sahara is.
    anom_.resize(size_t(w_.n) * kVals);
    for (uint32_t c = 0; c < w_.n; ++c) {
        const World::Climate pi = w_.snapshot(pi_, c), mh = w_.snapshot(mh_, c);
        float* v = &anom_[size_t(c) * kVals];
        const float mt = mh.temp - pi.temp, ma = mh.amp - pi.amp, ms = mh.seasonality - pi.seasonality;
        const float ml = dm::log((mh.precip + 10.0f) / (pi.precip + 10.0f));
        for (int i = 0; i < kStages; ++i) {
            const World::Climate x = w_.snapshot(stage_[i], c);
            const float k = stage_m_[i];
            v[4 * i + 0] = x.temp - pi.temp - k * mt;
            v[4 * i + 1] = x.amp - pi.amp - k * ma;
            v[4 * i + 2] = dm::log((x.precip + 10.0f) / (pi.precip + 10.0f)) - k * ml;
            v[4 * i + 3] = x.seasonality - pi.seasonality - k * ms;
        }
        v[4 * kStages + 0] = mt;
        v[4 * kStages + 1] = ma;
        v[4 * kStages + 2] = ml;
        v[4 * kStages + 3] = ms;
    }
}

World::Climate ClimatePalette::at(uint32_t c, float glacial, float monsoon) const {
    const float* v = &anom_[size_t(c) * kVals];
    const World::Climate pi = w_.snapshot(pi_, c);
    const float g = std::clamp(glacial, 0.0f, 1.0f);
    int i = 0;
    while (i < kStages - 2 && g > stage_g_[i + 1]) ++i;
    const float f = (g - stage_g_[i]) / (stage_g_[i + 1] - stage_g_[i]);
    const float* a = v + 4 * i;
    const float* b = v + 4 * (i + 1);
    const float* m = v + 4 * kStages;
    World::Climate out;
    out.temp = pi.temp + (1 - f) * a[0] + f * b[0] + monsoon * m[0];
    out.amp = std::max(0.0f, pi.amp + (1 - f) * a[1] + f * b[1] + monsoon * m[1]);
    out.precip = std::max(0.0f, (pi.precip + 10.0f) * dm::exp((1 - f) * a[2] + f * b[2] + monsoon * m[2]) - 10.0f);
    out.seasonality = std::clamp(pi.seasonality + (1 - f) * a[3] + f * b[3] + monsoon * m[3], 0.0f, 255.0f);
    return out;
}

}  // namespace sim8
