#pragma once
// The chronicle's read side (design doc: "Chronicle data model"): who took part in
// an event, all of its causes, what it led to, and every event an entity appears in.
// The log itself is append-only in SimState; indices are built on demand from it.
#include <cstdint>
#include <string>
#include <vector>

#include "sim/events.h"
#include "sim/language.h"

namespace sim8 {

enum EntityType : uint8_t {
    ET_NONE, ET_CULTURE, ET_LANGUAGE, ET_SETTLEMENT, ET_RELIGION, ET_FAMILY, ET_SPECIES, ET_POLITY, ET_FIGURE, ET_ORG, ET_TECH, ET_COUNT
};
const char* entity_type_name(uint8_t t);

struct EntityRef {
    uint8_t type = ET_NONE;
    uint32_t id = 0;
    bool operator==(const EntityRef& o) const { return type == o.type && id == o.id; }
    bool operator!=(const EntityRef& o) const { return !(*this == o); }
    bool valid() const { return type != ET_NONE; }
};

struct Participant {
    EntityRef who;
    const char* role;     // "people", "new culture", "settlement", "crop"...
};

// The entities an event involves (derived from its type; nothing extra is stored).
int participants(const Event& e, Participant* out, int max);

// The main cause and any further ones, strongest first.
std::vector<CauseLink> causes_of(const Event& e, const std::vector<CauseLink>& pool);

class ChronicleIndex {
public:
    // Rebuild when the log grows (cheap: one pass).
    void build(const std::vector<Event>& events, const std::vector<CauseLink>& pool,
               const std::vector<Language>& languages);
    size_t built_for() const { return built_for_; }
    // Events that list event i among their causes.
    std::vector<uint32_t> consequences(uint32_t i) const;
    // Every event an entity takes part in, oldest first. Language families gather their languages' events.
    const std::vector<uint32_t>& events_of(EntityRef e) const;

private:
    size_t built_for_ = 0;
    std::vector<uint32_t> cons_start_, cons_;           // CSR: consequences per event
    std::vector<std::vector<uint32_t>> by_type_[ET_COUNT];
    std::vector<uint32_t> empty_;
};

}  // namespace sim8
