#pragma once
// The legends browser (design doc: "What the UI gets"): lists and search, entity pages
// (lineage, names over time, population, timeline), event pages (causes above,
// consequences below, a "Why?" tree), links between everything, back and forward.
#include <cstdint>
#include <string>
#include <vector>

#include "sim/chronicle.h"
#include "sim/names.h"
#include "sim/simulation.h"

namespace sim8 {

struct ChronicleInputs {
    const World& world;
    const NameBook& names;
    const std::vector<Event>& events;
    const std::vector<CauseLink>& pool;
    const std::vector<Culture>& cultures;
    const std::vector<float>& culture_traits;
    const std::vector<Language>& languages;
    const std::vector<SoundChange>& changes;
    const std::vector<Settlement>& settlements;
    const std::vector<Religion>& religions;
    const std::vector<Polity>& polities;
    const std::vector<Figure>& figures;
    const std::vector<Organization>& orgs;
    const std::vector<Relation>& relations;
    const std::vector<uint64_t>& culture_tech;   // per culture: common techs held
    const std::vector<uint8_t>& org_tech;        // per organization x kMaxSpecialTech
    const std::vector<uint32_t>& org_script;
    const std::vector<Script>& scripts;
    const std::vector<uint32_t>& tech_first;
    const std::vector<EntityStat>& entity_stats;
    int32_t now;        // current year
    int day;            // and day of the year
    uint64_t version;   // changes whenever the chronicle data does
    const std::vector<NameLayer>* name_layers = nullptr;   // towns whose names passed into another tongue
};

// Something the user asked to see on the map.
struct MapRequest {
    int32_t cell = -1;    // centre here (-1 = nothing asked)
    int32_t event = -1;   // and mark this event
};

class ChronicleView {
public:
    void draw(const ChronicleInputs& in);   // the window's contents
    void open_event(uint32_t index);
    void open_entity(EntityRef e);
    MapRequest take_map_request() {
        const MapRequest r = map_request_;
        map_request_ = {};
        return r;
    }

private:
    struct Page {
        bool is_event = false;
        uint32_t event = 0;
        EntityRef entity;
        bool operator==(const Page& o) const { return is_event == o.is_event && event == o.event && entity == o.entity; }
    };
    struct ListItem {
        EntityRef ref;
        std::string label;
        float size;
    };
    void go(const Page& p);
    void ensure_index(const ChronicleInputs& in);
    void draw_list(const ChronicleInputs& in);
    void draw_event(const ChronicleInputs& in, uint32_t i);
    void draw_entity(const ChronicleInputs& in, EntityRef e);
    void draw_culture(const ChronicleInputs& in, uint32_t c);
    void draw_language(const ChronicleInputs& in, uint32_t l);
    void draw_family(const ChronicleInputs& in, uint32_t f);
    void draw_settlement(const ChronicleInputs& in, uint32_t s);
    void draw_religion(const ChronicleInputs& in, uint32_t r);
    void draw_polity(const ChronicleInputs& in, uint32_t p);
    void draw_figure(const ChronicleInputs& in, uint32_t f);
    void draw_org(const ChronicleInputs& in, uint32_t o);
    void draw_tech(const ChronicleInputs& in, uint32_t t);
    void knowledge_links(const ChronicleInputs& in, const std::vector<int>& ids);
    void draw_population(const ChronicleInputs& in, EntityRef e, const char* what);
    void draw_timeline(const ChronicleInputs& in, EntityRef e);
    void why_tree(const ChronicleInputs& in, uint32_t i, int depth, float weight);
    bool entity_link(const ChronicleInputs& in, EntityRef e, const char* text = nullptr);
    bool event_link(const ChronicleInputs& in, uint32_t i, bool with_year = true);
    std::string entity_name(const ChronicleInputs& in, EntityRef e) const;

    Page cur_;
    bool has_page_ = false;
    std::vector<Page> back_, fwd_;
    ChronicleIndex index_;
    const void* index_data_ = nullptr;
    uint64_t index_version_ = 0;
    double index_time_ = -1;

    int list_kind_ = 0;
    char search_[64] = {};
    std::string list_query_;
    int list_built_kind_ = -1;
    uint64_t list_version_ = 0;
    double list_time_ = -1;
    std::vector<ListItem> list_;

    // The chart of the page on show (rebuilt when the page or the data changes).
    Page series_page_;
    uint64_t series_version_ = 0;
    std::vector<float> series_;
    int32_t series_y0_ = 0, series_y1_ = 0;
    float series_max_ = 0;

    MapRequest map_request_;
};

}  // namespace sim8
