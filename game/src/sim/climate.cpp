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
}

World::Climate ClimatePalette::at(uint32_t c, float glacial, float monsoon) const {
    const World::Climate pi = w_.snapshot(pi_, c), mh = w_.snapshot(mh_, c);
    const float lp_mh = std::log((mh.precip + 10.0f) / (pi.precip + 10.0f));
    auto anomaly = [&](int i, float& t, float& a, float& lp, float& s) {
        World::Climate x = w_.snapshot(stage_[i], c);
        float k = stage_m_[i];
        t = x.temp - pi.temp - k * (mh.temp - pi.temp);
        a = x.amp - pi.amp - k * (mh.amp - pi.amp);
        lp = std::log((x.precip + 10.0f) / (pi.precip + 10.0f)) - k * lp_mh;
        s = x.seasonality - pi.seasonality - k * (mh.seasonality - pi.seasonality);
    };
    float g = std::clamp(glacial, 0.0f, 1.0f);
    int i = 0;
    while (i < kStages - 2 && g > stage_g_[i + 1]) ++i;
    float f = (g - stage_g_[i]) / (stage_g_[i + 1] - stage_g_[i]);
    float t0, a0, l0, s0, t1, a1, l1, s1;
    anomaly(i, t0, a0, l0, s0);
    anomaly(i + 1, t1, a1, l1, s1);
    World::Climate out;
    out.temp = pi.temp + (1 - f) * t0 + f * t1 + monsoon * (mh.temp - pi.temp);
    out.amp = std::max(0.0f, pi.amp + (1 - f) * a0 + f * a1 + monsoon * (mh.amp - pi.amp));
    out.precip = std::max(0.0f, (pi.precip + 10.0f) * std::exp((1 - f) * l0 + f * l1 + monsoon * lp_mh) - 10.0f);
    out.seasonality = std::clamp(pi.seasonality + (1 - f) * s0 + f * s1 + monsoon * (mh.seasonality - pi.seasonality),
                                 0.0f, 255.0f);
    return out;
}

}  // namespace sim8
