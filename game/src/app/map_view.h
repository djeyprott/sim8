#pragma once
// Flat equirectangular map of the cell grid, drawn as one texture.
//
// A pixel -> cell lookup is built once; each map mode is a per-cell colour,
// spread to pixels and uploaded when the data changes (roughly once a
// simulated year), so drawing costs nothing per frame.
#include <cstdint>
#include <string>
#include <vector>

#include "sim/climate.h"
#include "world/world.h"

namespace sim8 {

enum class MapMode {
    Terrain, Population, Polities, Technology, Cultures, Languages, Families, Livelihood, Crops, Food, Temperature, Precipitation, TempAnomaly, RainAnomaly, Fertility, Regions, Trade, Slavery, Tribes, Holdings, Serfdom, Disease, Religion, Count
};
// A realm's colour on the Polities map (0..1).
void realm_colour(uint32_t polity, float& r, float& g, float& b);
// A trade good's colour on the Trade map (0..1).
void good_colour(int good, float& r, float& g, float& b);
const char* map_mode_name(MapMode m);

struct MapData {             // the per-cell values a map mode may need (a snapshot of the simulation)
    int64_t year = 0;
    int day = 0;   // of the year
    float sea_level = 0;
    float glacial = 1, monsoon = 0;          // the global dials, for the anomaly modes
    bool replay = false;                     // "Earth as it was": anomalies against the real snapshots
    std::vector<float> temp, precip, land, ice;
    std::vector<float> pop, capacity;        // people per cell, and how many the land could feed
    std::vector<float> bond;                 // enslaved people per cell
    std::vector<uint32_t> tribe;             // the tribe (+1) of a cell's largest tribal group, 0 = none
    std::vector<uint32_t> province;          // province + 1 a cell belongs to (0: a capital's domain, or none)
    std::vector<uint8_t> tenure;             // per province: its tenure (filled by the app from the provinces)
    std::vector<uint8_t> client;             // per polity: 1 if a client kingdom
    std::vector<float> fees;                 // per cell: share of its land held by knights
    std::vector<uint8_t> castle;             // per cell: 0 none, 1 timber, 2 stone
    std::vector<uint8_t> feud;               // per province: 1 if its lord is at private war
    std::vector<float> serf;                 // per cell: share of its free farmers bound to the soil
    std::vector<float> farm;                 // per cell: free farmers
    std::vector<uint64_t> endemic, raging;   // per cell: masks of diseases endemic there, raging this year
    std::vector<int32_t> sick_year;          // per cell: last year a disease raged there
    std::vector<uint32_t> faith;             // per cell: the faith of most of its people + 1
    std::vector<uint8_t> faith_founded;      // per religion: 1 a founded faith, 0 a folk religion
    std::vector<uint32_t> top_culture;       // largest culture per cell (0xFFFFFFFF = nobody)
    std::vector<uint8_t> livelihood;         // way of life of most people per cell (255 = nobody)
    std::vector<int8_t> staple;              // main crop (or herd animal) per cell, -1 none
    std::vector<uint32_t> top_language, top_family;   // of the largest group (0xFFFFFFFF = nobody)
    std::vector<uint32_t> owner;             // polity + 1 holding the cell (0 = no one)
    std::vector<float> control;              // how firmly
    std::vector<uint32_t> overlord;          // per polity: polity + 1 it pays tribute to
    std::vector<uint8_t> nomad;              // per polity: 1 for a confederation of herding clans
    std::vector<float> polity_pop;           // per polity: people held (0 = gone)
    std::vector<uint8_t> age;                // per cell: 0 stone, 1 copper, 2 bronze, 3 iron (of the largest group; 255 = nobody)
    std::vector<uint8_t> literate;           // per polity: 1 if its scribes or priests can write
};

// What a map mode's colours mean, for the legend.
struct LegendEntry {
    float r, g, b;
    std::string label;      // for a gradient: the value at this stop ("" = unlabelled stop)
};
struct Legend {
    std::string title;
    std::vector<LegendEntry> gradient;   // colour bar, evenly spaced stops (empty if none)
    std::vector<LegendEntry> swatches;   // categories
    std::string note;
};
// Crops needs the current map data, to list the crops and herds actually present.
// With a NameBook, the language-family legend names the largest families.
class NameBook;
Legend map_legend(MapMode mode, const MapData& d, const World& world, const NameBook* names = nullptr);

class MapView {
public:
    MapView(const World& world, int width, int height);
    int width() const { return w_; }
    int height() const { return h_; }
    int32_t cell_at(int px, int py) const;               // -1 outside
    const std::vector<int32_t>& coarse_lookup() const { return lookup_; }
    void map_xy(uint32_t cell, float& x, float& y) const; // cell centre in pixels
    // Recolour into rgba (w*h*4).
    void render(MapMode mode, const MapData& d, std::vector<uint8_t>& rgba) const;
    // One RGBA colour per cell (packed as bytes r,g,b,a in memory), for any view of the map.
    void cell_colours(MapMode mode, const MapData& d, std::vector<uint32_t>& out) const;
    // The cell under each pixel of a view of size out_w x out_h whose top-left pixel centre is at map
    // pixel (x0, y0) and whose pixels are `step` map pixels apart (east-west wraps; -1 off the map's
    // top or bottom). Uses the nearest cell centre, so cell borders come out sharp at any zoom.
    void lookup_view(double x0, double y0, double step, int out_w, int out_h, std::vector<int32_t>& out) const;
    // Fill rgba (out_w*out_h*4) from a view lookup and cell colours; off the map is transparent.
    static void fill(const std::vector<int32_t>& lookup, const std::vector<uint32_t>& colours, std::vector<uint8_t>& rgba);
    // Hard lines where neighbouring pixels belong to different polities (or a polity and no one).
    // owner: per cell, polity + 1. width: pixels of line on each polity's side; wrap: the image wraps east-west.
    static void outline(const std::vector<int32_t>& lookup, int w, int h, const std::vector<uint32_t>& owner,
                        std::vector<uint8_t>& rgba, int width, bool wrap);

private:
    double spacing_ = 0;   // between neighbouring cell centres (unit sphere), for the wandering borders
    const World& world_;
    ClimatePalette palette_;
    int w_, h_;
    std::vector<int32_t> lookup_;
};

}  // namespace sim8
