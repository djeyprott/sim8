#include "app/chronicle_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "imgui.h"
#include "sim/language.h"

namespace sim8 {

namespace {

bool contains_ci(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    auto it = std::search(hay.begin(), hay.end(), needle.begin(), needle.end(),
                          [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); });
    return it != hay.end();
}

std::string people(float n) {
    char b[32];
    if (n >= 1e6f) std::snprintf(b, sizeof b, "%.1fM", n / 1e6f);
    else if (n >= 1e4f) std::snprintf(b, sizeof b, "%.0fk", n / 1e3f);
    else std::snprintf(b, sizeof b, "%.0f", n);
    return b;
}

constexpr const char* kListKinds[] = {"Polities", "Rulers", "Notable people", "Organizations", "Cultures", "Settlements",
                                      "Languages", "Families", "Religions", "Technologies"};
constexpr uint8_t kListTypes[] = {ET_POLITY, ET_FIGURE, ET_FIGURE, ET_ORG, ET_CULTURE, ET_SETTLEMENT, ET_LANGUAGE, ET_FAMILY, ET_RELIGION, ET_TECH};
constexpr int kListCount = 10;

// How many living peoples (common knowledge) or realms (specialist knowledge) know each technology.
std::vector<int> tech_counts(const ChronicleInputs& in) {
    const TechTable& T = techs();
    std::vector<int> n(T.size(), 0);
    for (size_t c = 0; c < in.culture_tech.size() && c < in.cultures.size(); ++c) {
        if (in.cultures[c].flags & CF_ENDED) continue;
        for (int s = 0; s < T.common_count(); ++s)
            if (in.culture_tech[c] >> s & 1) n[size_t(T.common(s))]++;
    }
    for (uint32_t p = 0; p < in.polities.size(); ++p) {
        if (in.polities[p].flags & PF_ENDED) continue;
        uint32_t known = 0;
        for (uint32_t o = 0; o < in.orgs.size(); ++o) {
            if (in.orgs[o].ended != kAlive || in.orgs[o].polity != p + 1) continue;
            for (int s = 0; s < T.special_count(); ++s)
                if (size_t(o) * kMaxSpecialTech + s < in.org_tech.size() && in.org_tech[size_t(o) * kMaxSpecialTech + s] >= 64) known |= 1u << s;
        }
        for (int s = 0; s < T.special_count(); ++s)
            if (known >> s & 1) n[size_t(T.special(s))]++;
    }
    return n;
}

}  // namespace

void ChronicleView::go(const Page& p) {
    if (has_page_ && cur_ == p) return;
    if (has_page_) back_.push_back(cur_);
    if (back_.size() > 200) back_.erase(back_.begin());
    fwd_.clear();
    cur_ = p;
    has_page_ = true;
}

void ChronicleView::open_event(uint32_t index) {
    Page p;
    p.is_event = true;
    p.event = index;
    go(p);
}

void ChronicleView::open_entity(EntityRef e) {
    if (!e.valid()) return;
    Page p;
    p.entity = e;
    go(p);
}

void ChronicleView::ensure_index(const ChronicleInputs& in) {
    // The index is a pass over the whole log: rebuild when the data changes, at most every 2 seconds.
    const double t = ImGui::GetTime();
    const bool changed = in.events.data() != index_data_ || in.version != index_version_;
    if (!changed) return;
    if (index_time_ >= 0 && t - index_time_ < 2.0 && index_.built_for() > 0 && in.events.size() >= index_.built_for() &&
        in.events.data() == index_data_)
        return;
    index_.build(in.events, in.pool, in.languages);
    index_data_ = in.events.data();
    index_version_ = in.version;
    index_time_ = t;
}

std::string ChronicleView::entity_name(const ChronicleInputs& in, EntityRef e) const {
    switch (e.type) {
        case ET_CULTURE:
            return e.id < in.cultures.size() ? "the " + in.names.culture(e.id) : "?";
        case ET_LANGUAGE: return e.id < in.languages.size() ? in.names.language(e.id) : "?";
        case ET_FAMILY: return e.id < in.languages.size() ? in.names.family(e.id) + " family" : "?";
        case ET_SETTLEMENT: {
            if (e.id >= in.settlements.size()) return "?";
            const Settlement& s = in.settlements[e.id];
            const uint32_t speaker = s.culture < in.cultures.size() ? in.cultures[s.culture].language : 0xFFFFFFFFu;
            return in.names.settlement(e.id, speaker);
        }
        case ET_RELIGION: return e.id < in.religions.size() ? "the faith of " + in.names.god(e.id) : "?";
        case ET_SPECIES: return species_name(in.world, e.id);
        case ET_POLITY: return e.id < in.polities.size() ? in.names.polity(e.id) : "?";
        case ET_FIGURE: return e.id < in.figures.size() ? in.names.figure(e.id) : "?";
        case ET_ORG: return e.id < in.orgs.size() ? in.names.organization(e.id) : "?";
        case ET_TECH: return e.id < techs().size() ? techs()[e.id].name : "?";
        default: return "?";
    }
}

bool ChronicleView::entity_link(const ChronicleInputs& in, EntityRef e, const char* text) {
    const std::string label = text ? std::string(text) : entity_name(in, e);
    ImGui::PushID(int(e.type) * 0x1000000 + int(e.id & 0xFFFFFF));
    const bool clicked = ImGui::TextLink(label.c_str());
    ImGui::PopID();
    if (clicked) open_entity(e);
    return clicked;
}

bool ChronicleView::event_link(const ChronicleInputs& in, uint32_t i, bool with_year) {
    if (i >= in.events.size()) {
        ImGui::TextDisabled("(event not yet in view)");
        return false;
    }
    const Event& e = in.events[i];
    std::string label = with_year ? format_date(e.year, e.day) + "  " : std::string();
    label += describe_event(e, in.world, &in.names);
    ImGui::PushID(int(i) + 0x40000000);
    const bool clicked = ImGui::TextLink(label.c_str());
    ImGui::PopID();
    if (clicked) open_event(i);
    return clicked;
}

void ChronicleView::draw(const ChronicleInputs& in) {
    ensure_index(in);
    // Navigation bar.
    ImGui::BeginDisabled(back_.empty());
    if (ImGui::ArrowButton("##back", ImGuiDir_Left) && !back_.empty()) {
        fwd_.push_back(cur_);
        cur_ = back_.back();
        back_.pop_back();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(fwd_.empty());
    if (ImGui::ArrowButton("##fwd", ImGuiDir_Right) && !fwd_.empty()) {
        back_.push_back(cur_);
        cur_ = fwd_.back();
        fwd_.pop_back();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu events, %zu cultures, %zu languages, %zu settlements", in.events.size(), in.cultures.size(),
                        in.languages.size(), in.settlements.size());

    const float list_w = std::max(300.0f, ImGui::GetContentRegionAvail().x * 0.3f);
    ImGui::BeginChild("chron_list", ImVec2(list_w, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    draw_list(in);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("chron_page", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (!has_page_) {
        ImGui::TextWrapped("Pick a culture, settlement, language, family or religion on the left, or an event in the "
                           "Events window. Every name on a page is a link; the arrows go back and forward.");
    } else if (cur_.is_event) {
        draw_event(in, cur_.event);
    } else {
        draw_entity(in, cur_.entity);
    }
    ImGui::EndChild();
}

void ChronicleView::draw_list(const ChronicleInputs& in) {
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##kind", &list_kind_, kListKinds, kListCount);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "search names", search_, sizeof search_);
    const double t = ImGui::GetTime();
    const bool stale = in.version != list_version_ && (list_time_ < 0 || t - list_time_ > 3.0);
    if (list_built_kind_ != list_kind_ || list_query_ != search_ || stale) {
        list_.clear();
        list_query_ = search_;
        list_built_kind_ = list_kind_;
        list_version_ = in.version;
        list_time_ = t;
        const uint8_t type = kListTypes[list_kind_];
        auto add = [&](uint32_t id, float size, const std::string& extra) {
            std::string label = entity_name(in, {type, id});
            if (!contains_ci(label, list_query_) && !contains_ci(extra, list_query_)) return;
            list_.push_back({{type, id}, label, size});
        };
        switch (type) {
            case ET_POLITY:
                for (uint32_t p = 0; p < in.polities.size(); ++p) {
                    const Polity& po = in.polities[p];
                    if (po.cause && po.cause - 1 < in.events.size() && in.events[po.cause - 1].type == 0) continue;   // not founded yet
                    add(p, (po.flags & PF_ENDED) ? -po.peak_pop : po.pop, in.names.polity_title(p));
                }
                break;
            case ET_ORG:   // every organization but the ruling families, by members
                for (uint32_t o = 0; o < in.orgs.size(); ++o) {
                    const Organization& og = in.orgs[o];
                    if (og.kind == OK_ROYAL_HOUSE) continue;
                    add(o, og.ended == kAlive ? std::max(og.members, 1.0f) : -std::max(og.members, 1.0f), org_kind_name(og.kind));
                }
                break;
            case ET_FIGURE:   // everyone who ever ruled (or, for "Notable people", the exceptional)
                for (uint32_t f = 0; f < in.figures.size(); ++f) {
                    const Figure& fg = in.figures[f];
                    if (list_kind_ == 2) {
                        if (!fg.exceptional) continue;
                        const float newest = float(fg.born - kStartYear + 1);   // newest first; the dead greyed
                        add(f, fg.died == kAlive ? newest : -newest, exceptional_name(fg.exceptional));
                        continue;
                    }
                    if (fg.role != FR_RULER && fg.role != FR_FORMER_RULER) continue;
                    const float sz = fg.polity && fg.polity - 1 < in.polities.size() ? in.polities[fg.polity - 1].peak_pop : 1.0f;
                    add(f, fg.died == kAlive && fg.role == FR_RULER ? sz : -sz,
                        fg.polity ? in.names.polity_short(fg.polity - 1) : std::string());
                }
                break;
            case ET_CULTURE:
                for (uint32_t c = 0; c < in.cultures.size(); ++c)
                    add(c, (in.cultures[c].flags & CF_ENDED) ? -in.cultures[c].peak : in.cultures[c].pop, in.names.culture_meaning(c));
                break;
            case ET_SETTLEMENT:
                for (uint32_t s = 0; s < in.settlements.size(); ++s)
                    add(s, in.settlements[s].alive ? in.settlements[s].pop : -in.settlements[s].peak, in.names.settlement_meaning(s));
                break;
            case ET_LANGUAGE:
                for (uint32_t l = 0; l < in.languages.size(); ++l)
                    add(l, in.languages[l].peak < 0 ? in.languages[l].peak : in.languages[l].speakers, "");
                break;
            case ET_FAMILY: {
                std::vector<float> total(in.languages.size(), 0.0f);
                for (const Language& l : in.languages)
                    if (l.family < total.size() && l.peak >= 0) total[l.family] += l.speakers;
                for (uint32_t l = 0; l < in.languages.size(); ++l)
                    if (in.languages[l].parent == 0) add(l, total[l], "");
                break;
            }
            case ET_TECH: {   // by how widely known now; those known nowhere greyed, the never-invented left out
                const std::vector<int> n = tech_counts(in);
                for (uint32_t t = 0; t < techs().size(); ++t) {
                    const bool ever = techs()[t].start || (t < in.tech_first.size() && in.tech_first[t]);
                    if (!ever) continue;
                    add(t, n[t] ? float(n[t]) : -1.0f, techs()[t].category);
                }
                break;
            }
            case ET_RELIGION: {
                std::vector<float> followers(in.religions.size(), 0.0f);
                for (const Culture& c : in.cultures)
                    if (!(c.flags & CF_ENDED) && c.religion < followers.size()) followers[c.religion] += c.pop;
                for (uint32_t r = 0; r < in.religions.size(); ++r) add(r, followers[r], in.names.god_meaning(r));
                break;
            }
        }
        // Living ones first, biggest first; then the gone, by their peak.
        std::sort(list_.begin(), list_.end(), [](const ListItem& a, const ListItem& b) {
            const bool la = a.size > 0, lb = b.size > 0;
            if (la != lb) return la;
            return std::fabs(a.size) > std::fabs(b.size);
        });
    }
    ImGui::TextDisabled("%zu found (gone ones greyed)", list_.size());
    ImGui::BeginChild("items");
    ImGuiListClipper clip;
    clip.Begin(int(list_.size()));
    while (clip.Step())
        for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
            const ListItem& it = list_[size_t(r)];
            const bool gone = it.size <= 0;
            if (gone) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::PushID(r);
            const bool sel = has_page_ && !cur_.is_event && cur_.entity == it.ref;
            // The count sits at the right edge, so a long name cannot push it out of view.
            const std::string count = it.size != 0 ? people(std::fabs(it.size)) : std::string();
            const float cw = count.empty() ? 0.0f : ImGui::CalcTextSize(count.c_str()).x;
            const float x0 = ImGui::GetCursorPosX();
            const float right = x0 + ImGui::GetContentRegionAvail().x;
            if (ImGui::Selectable(("##row" + std::to_string(r)).c_str(), sel)) open_entity(it.ref);
            ImGui::SameLine();
            ImGui::SetCursorPosX(x0);
            ImGui::PushClipRect(ImGui::GetCursorScreenPos(),
                                ImVec2(ImGui::GetWindowPos().x + right - cw - 8.0f - ImGui::GetScrollX(), ImGui::GetCursorScreenPos().y + ImGui::GetTextLineHeight()), true);
            ImGui::TextUnformatted(it.label.c_str());
            ImGui::PopClipRect();
            if (!count.empty()) {
                ImGui::SameLine();
                ImGui::SetCursorPosX(right - cw);
                ImGui::TextUnformatted(count.c_str());
            }
            ImGui::PopID();
            if (gone) ImGui::PopStyleColor();
        }
    ImGui::EndChild();
}

void ChronicleView::why_tree(const ChronicleInputs& in, uint32_t i, int depth, float weight) {
    if (i >= in.events.size()) return;
    const Event& e = in.events[i];
    const std::vector<CauseLink> causes = causes_of(e, in.pool);
    char head[64];
    if (weight < 0.999f) std::snprintf(head, sizeof head, "%3.0f%%  ", weight * 100.0f);
    else head[0] = 0;
    std::string label = std::string(head) + format_date(e.year, e.day) + "  " + describe_event(e, in.world, &in.names);
    ImGui::PushID(int(i));
    ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_SpanAvailWidth;
    if (causes.empty() || depth >= 10) fl |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    else if (depth < 2) fl |= ImGuiTreeNodeFlags_DefaultOpen;
    const bool open = ImGui::TreeNodeEx("##n", fl, "%s", label.c_str());
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) open_event(i);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Double-click to open this event");
    if (open && !(fl & ImGuiTreeNodeFlags_NoTreePushOnOpen)) {
        for (const CauseLink& c : causes)
            if (c.event) why_tree(in, c.event - 1, depth + 1, c.weight);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void ChronicleView::draw_event(const ChronicleInputs& in, uint32_t i) {
    if (i >= in.events.size()) {
        ImGui::TextDisabled("This event is not in the chronicle yet (it refreshes every half second).");
        return;
    }
    const Event& e = in.events[i];
    ImGui::TextDisabled("Event #%u  ·  %s", i, event_type_name(e.type));
    ImGui::PushTextWrapPos(0);
    ImGui::Text("%s", format_date(e.year, e.day).c_str());
    ImGui::TextUnformatted(describe_event(e, in.world, &in.names).c_str());
    ImGui::PopTextWrapPos();
    if (e.cell < in.world.n || e.cell2 < in.world.n) {
        if (ImGui::SmallButton("Show on map")) {
            map_request_.cell = int32_t(e.cell < in.world.n ? e.cell : e.cell2);
            map_request_.event = int32_t(i);
        }
    }
    Participant ps[4];
    const int np = participants(e, ps, 4);
    if (np) {
        ImGui::SeparatorText("Who");
        for (int k = 0; k < np; ++k) {
            ImGui::BulletText("%s:", ps[k].role);
            ImGui::SameLine();
            entity_link(in, ps[k].who);
        }
    }
    ImGui::SeparatorText("Caused by");
    const std::vector<CauseLink> causes = causes_of(e, in.pool);
    if (causes.empty()) ImGui::TextDisabled("Nothing recorded: it came about on its own.");
    for (const CauseLink& c : causes) {
        ImGui::Bullet();
        if (causes.size() > 1) {
            ImGui::Text("%3.0f%%", c.weight * 100.0f);
            ImGui::SameLine();
        }
        event_link(in, c.event - 1);
    }
    ImGui::SeparatorText("Led to");
    const std::vector<uint32_t> cons = index_.consequences(i);
    if (cons.empty()) ImGui::TextDisabled("Nothing recorded (yet).");
    for (size_t k = 0; k < cons.size() && k < 300; ++k) {
        ImGui::Bullet();
        event_link(in, cons[k]);
    }
    if (cons.size() > 300) ImGui::TextDisabled("... and %zu more", cons.size() - 300);
    if (!causes.empty()) {
        ImGui::SeparatorText("Why? (each cause, and its causes in turn)");
        why_tree(in, i, 0, 1.0f);
    }
}

void ChronicleView::draw_entity(const ChronicleInputs& in, EntityRef e) {
    switch (e.type) {
        case ET_CULTURE: draw_culture(in, e.id); break;
        case ET_LANGUAGE: draw_language(in, e.id); break;
        case ET_FAMILY: draw_family(in, e.id); break;
        case ET_SETTLEMENT: draw_settlement(in, e.id); break;
        case ET_RELIGION: draw_religion(in, e.id); break;
        case ET_POLITY: draw_polity(in, e.id); break;
        case ET_FIGURE: draw_figure(in, e.id); break;
        case ET_ORG: draw_org(in, e.id); break;
        case ET_TECH: draw_tech(in, e.id); break;
        case ET_SPECIES:
            ImGui::Text("%s", species_name(in.world, e.id));
            ImGui::TextDisabled("domesticated species");
            draw_timeline(in, e);
            break;
        default: break;
    }
}

void ChronicleView::draw_culture(const ChronicleInputs& in, uint32_t c) {
    if (c >= in.cultures.size()) return;
    const Culture& cu = in.cultures[c];
    const bool ended = cu.flags & CF_ENDED;
    ImGui::Text("The %s", in.names.culture(c).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("\"%s\" · culture", in.names.culture_meaning(c).c_str());
    const std::string then = in.names.culture(c, cu.founded);
    if (then != in.names.culture(c)) ImGui::TextDisabled("Called the %s when they began", then.c_str());
    ImGui::Text("Since %s", format_year(cu.founded).c_str());
    if (cu.cause) {
        ImGui::SameLine();
        ImGui::TextUnformatted("·");
        ImGui::SameLine();
        event_link(in, cu.cause - 1, false);
    }
    if (ended) {
        ImGui::Text("Gone; at their height %s people.", people(std::fabs(cu.peak)).c_str());
        if (cu.absorbed_by) {
            ImGui::SameLine();
            ImGui::TextUnformatted("Their last people joined");
            ImGui::SameLine();
            entity_link(in, {ET_CULTURE, cu.absorbed_by - 1});
        }
    } else {
        ImGui::Text("%s people (at most %s)", people(cu.pop).c_str(), people(cu.peak).c_str());
    }
    if (cu.origin_cell < in.world.n && ImGui::SmallButton("Show homeland on map")) map_request_.cell = int32_t(cu.origin_cell);
    {   // What the great peoples about them call them, each in its own tongue.
        std::vector<std::pair<float, uint32_t>> near;
        const float* hp = &in.world.pos[3 * size_t(cu.origin_cell)];
        for (uint32_t o = 0; o < in.cultures.size(); ++o) {
            const Culture& oc = in.cultures[o];
            if (o == c || (oc.flags & CF_ENDED) || oc.pop <= 0 || oc.origin_cell >= in.world.n) continue;
            const float* op = &in.world.pos[3 * size_t(oc.origin_cell)];
            const float d2 = (hp[0] - op[0]) * (hp[0] - op[0]) + (hp[1] - op[1]) * (hp[1] - op[1]) + (hp[2] - op[2]) * (hp[2] - op[2]);
            if (d2 > 0.055f) continue;   // (homelands within about 1,500 km)
            if (in.names.culture_as(c, oc.language) == in.names.culture(c)) continue;
            near.push_back({-oc.pop, o});
        }
        std::sort(near.begin(), near.end());
        std::vector<std::string> seen;
        bool any = false;
        for (const auto& [neg, o] : near) {
            const std::string as = in.names.culture_as(c, in.cultures[o].language);
            if (std::find(seen.begin(), seen.end(), as) != seen.end()) continue;
            seen.push_back(as);
            if (!any) ImGui::SeparatorText("What others call them");
            any = true;
            ImGui::Text("the %s, to", as.c_str());
            ImGui::SameLine();
            entity_link(in, {ET_CULTURE, o});
            if (seen.size() >= 5) break;
        }
    }

    ImGui::SeparatorText("Lineage");
    if (cu.parent) {
        ImGui::TextUnformatted("Branch of");
        ImGui::SameLine();
        entity_link(in, {ET_CULTURE, cu.parent - 1});
    } else {
        ImGui::TextDisabled("One of the first peoples.");
    }
    std::vector<uint32_t> daughters;
    for (uint32_t d = 0; d < in.cultures.size(); ++d)
        if (in.cultures[d].parent == c + 1) daughters.push_back(d);
    if (!daughters.empty()) {
        ImGui::Text("%zu daughter cultures:", daughters.size());
        ImGui::Indent();
        for (size_t k = 0; k < daughters.size() && k < 60; ++k) {
            entity_link(in, {ET_CULTURE, daughters[k]});
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", format_year(in.cultures[daughters[k]].founded).c_str());
        }
        if (daughters.size() > 60) ImGui::TextDisabled("... and %zu more", daughters.size() - 60);
        ImGui::Unindent();
    }

    ImGui::SeparatorText("Ways");
    if (size_t(c + 1) * kTraits <= in.culture_traits.size()) {
        const float* t = &in.culture_traits[size_t(c) * kTraits];
        for (int k = 0; k < kTraits; ++k) {
            if (std::fabs(t[k]) < 0.15f) continue;
            ImGui::BulletText("%s%s", std::fabs(t[k]) > 0.5f ? "very " : "", trait_name(k, t[k] > 0));
        }
    }
    if (cu.first_farming) {
        ImGui::TextUnformatted("First farmed or herded:");
        ImGui::SameLine();
        event_link(in, cu.first_farming - 1);
    }
    ImGui::TextUnformatted("Speaks");
    ImGui::SameLine();
    entity_link(in, {ET_LANGUAGE, cu.language});
    if (cu.language < in.languages.size()) {
        ImGui::SameLine();
        ImGui::TextUnformatted("of the");
        ImGui::SameLine();
        entity_link(in, {ET_FAMILY, in.languages[cu.language].family});
    }
    if (cu.religion < in.religions.size()) {
        ImGui::TextUnformatted("Worships");
        ImGui::SameLine();
        entity_link(in, {ET_RELIGION, cu.religion}, in.names.god(cu.religion).c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", religion_kind_name(in.religions[cu.religion].kind));
    }
    if (c < in.culture_tech.size() && in.culture_tech[c]) {
        ImGui::SeparatorText(ended ? "Knew" : "Knows");
        std::vector<int> ids;
        for (int k = 0; k < techs().common_count(); ++k)
            if (in.culture_tech[c] >> k & 1) ids.push_back(techs().common(k));
        knowledge_links(in, ids);
    }
    std::vector<uint32_t> towns;
    for (uint32_t s = 0; s < in.settlements.size(); ++s)
        if (in.settlements[s].culture == c) towns.push_back(s);
    if (!towns.empty()) {
        ImGui::SeparatorText("Settlements they founded");
        std::sort(towns.begin(), towns.end(), [&](uint32_t a, uint32_t b) { return in.settlements[a].peak > in.settlements[b].peak; });
        for (size_t k = 0; k < towns.size() && k < 40; ++k) {
            entity_link(in, {ET_SETTLEMENT, towns[k]});
            ImGui::SameLine();
            const Settlement& s = in.settlements[towns[k]];
            ImGui::TextDisabled(s.alive ? "%s people" : "abandoned (at most %s)", people(s.alive ? s.pop : s.peak).c_str());
        }
    }
    draw_population(in, {ET_CULTURE, c}, "people");
    draw_timeline(in, {ET_CULTURE, c});
}

void ChronicleView::draw_language(const ChronicleInputs& in, uint32_t l) {
    if (l >= in.languages.size()) return;
    const Language& la = in.languages[l];
    const bool dead = la.peak < 0;
    ImGui::Text("%s", in.names.language(l).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("· language");
    ImGui::TextUnformatted("Of the");
    ImGui::SameLine();
    entity_link(in, {ET_FAMILY, la.family});
    ImGui::Text("Since %s.  %s", format_year(la.founded).c_str(),
                dead ? ("Dead; at most " + people(-la.peak) + " speakers.").c_str()
                     : (people(la.speakers) + " speakers (at most " + people(la.peak) + ")").c_str());
    if (la.culture < in.cultures.size()) {
        ImGui::TextUnformatted("First spoken by");
        ImGui::SameLine();
        entity_link(in, {ET_CULTURE, la.culture});
    }
    ImGui::SeparatorText("Lineage");
    if (la.parent) {
        ImGui::TextUnformatted("Descends from");
        ImGui::SameLine();
        entity_link(in, {ET_LANGUAGE, la.parent - 1});
    } else {
        ImGui::TextDisabled("A proto-language: the root of its family.");
    }
    std::vector<uint32_t> daughters;
    for (uint32_t d = 0; d < in.languages.size(); ++d)
        if (in.languages[d].parent == l + 1) daughters.push_back(d);
    if (!daughters.empty()) {
        ImGui::Text("%zu daughter languages:", daughters.size());
        ImGui::Indent();
        for (size_t k = 0; k < daughters.size() && k < 60; ++k) {
            entity_link(in, {ET_LANGUAGE, daughters[k]});
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", format_year(in.languages[daughters[k]].founded).c_str());
        }
        ImGui::Unindent();
    }

    ImGui::SeparatorText("Words, then and now");
    const uint16_t sample[] = {C_WATER, C_SUN, C_FIRE, C_MOTHER, C_RIVER, C_STONE, C_RED, C_GOD};
    if (ImGui::BeginTable("words", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("meaning");
        ImGui::TableSetupColumn(("in " + format_year(la.founded)).c_str());
        ImGui::TableSetupColumn("now");
        ImGui::TableHeadersRow();
        for (uint16_t w : sample) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(concept_gloss(w));
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(spell(in.names.lexicon().word(l, w, la.founded)).c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(spell(in.names.lexicon().word(l, w)).c_str());
        }
        ImGui::EndTable();
    }

    ImGui::SeparatorText("Sound changes in this language");
    int shown = 0;
    for (const SoundChange& sc : in.changes)
        if (sc.language == l) {
            ImGui::BulletText("%s  %s", format_year(sc.year).c_str(), sound_change_name(sc.rule));
            ++shown;
        }
    if (!shown) ImGui::TextDisabled("None of its own yet.");
    const size_t inherited = in.names.lexicon().rules(l).size() - size_t(shown);
    if (inherited) ImGui::TextDisabled("(and %zu inherited from its ancestors)", inherited);
    draw_population(in, {ET_LANGUAGE, l}, "speakers");
    draw_timeline(in, {ET_LANGUAGE, l});
}

void ChronicleView::draw_family(const ChronicleInputs& in, uint32_t f) {
    if (f >= in.languages.size()) return;
    ImGui::Text("%s", in.names.family(f).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("· language family");
    ImGui::TextUnformatted("Root:");
    ImGui::SameLine();
    entity_link(in, {ET_LANGUAGE, f});
    std::vector<uint32_t> members;
    float speakers = 0;
    int living = 0;
    for (uint32_t l = 0; l < in.languages.size(); ++l)
        if (in.languages[l].family == f) {
            members.push_back(l);
            if (in.languages[l].peak >= 0 && in.languages[l].speakers > 0) {
                speakers += in.languages[l].speakers;
                ++living;
            }
        }
    ImGui::Text("%zu languages ever, %d spoken now by %s people", members.size(), living, people(speakers).c_str());
    ImGui::SeparatorText("Languages, most speakers first");
    std::sort(members.begin(), members.end(), [&](uint32_t a, uint32_t b) {
        return in.languages[a].speakers > in.languages[b].speakers;
    });
    for (size_t k = 0; k < members.size() && k < 80; ++k) {
        const Language& la = in.languages[members[k]];
        entity_link(in, {ET_LANGUAGE, members[k]});
        ImGui::SameLine();
        if (la.peak < 0) ImGui::TextDisabled("dead");
        else ImGui::TextDisabled("%s", people(la.speakers).c_str());
    }
    if (members.size() > 80) ImGui::TextDisabled("... and %zu more", members.size() - 80);
    draw_timeline(in, {ET_FAMILY, f});
}

void ChronicleView::draw_settlement(const ChronicleInputs& in, uint32_t s) {
    if (s >= in.settlements.size()) return;
    const Settlement& st = in.settlements[s];
    ImGui::Text("%s", in.names.settlement(s).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("\"%s\" · settlement", in.names.settlement_meaning(s).c_str());
    const uint32_t speaker = st.culture < in.cultures.size() ? in.cultures[st.culture].language : 0xFFFFFFFFu;
    const std::string now = in.names.settlement(s, speaker);
    if (now != in.names.settlement(s)) ImGui::Text("Now said \"%s\"", now.c_str());
    ImGui::Text("Founded %s", format_year(st.founded).c_str());
    ImGui::SameLine();
    ImGui::TextUnformatted("by");
    ImGui::SameLine();
    entity_link(in, {ET_CULTURE, st.culture});
    ImGui::Text(st.alive ? "About %s people (at most %s)" : "Abandoned; at most %s people%s", people(st.alive ? st.pop : st.peak).c_str(),
                st.alive ? people(st.peak).c_str() : "");
    ImGui::TextUnformatted("Named in");
    ImGui::SameLine();
    entity_link(in, {ET_LANGUAGE, st.name_language});
    ImGui::SameLine();
    ImGui::TextDisabled("in %s", format_year(st.name_year).c_str());
    if (in.name_layers) {   // its name passing into the tongues its people came to speak
        bool any = false;
        for (const NameLayer& nl : *in.name_layers) {
            if (nl.settlement != s) continue;
            if (!any) ImGui::SeparatorText("Its names");
            any = true;
            ImGui::Text("%s: its people now speak", format_year(nl.year).c_str());
            ImGui::SameLine();
            entity_link(in, {ET_LANGUAGE, nl.language});
            ImGui::SameLine();
            ImGui::Text("and call it %s", in.names.settlement(s, 0xFFFFFFFFu, nl.year).c_str());
        }
    }
    if (st.cell < in.world.n && ImGui::SmallButton("Show on map")) map_request_.cell = int32_t(st.cell);
    draw_population(in, {ET_SETTLEMENT, s}, "people");
    draw_timeline(in, {ET_SETTLEMENT, s});
}

void ChronicleView::draw_religion(const ChronicleInputs& in, uint32_t r) {
    if (r >= in.religions.size()) return;
    const Religion& re = in.religions[r];
    ImGui::Text("%s", in.names.god(r).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("\"%s\" · %s · folk religion", in.names.god_meaning(r).c_str(), religion_kind_name(re.kind));
    ImGui::Text("Since %s, among", format_year(re.founded).c_str());
    ImGui::SameLine();
    entity_link(in, {ET_CULTURE, re.culture});
    if (re.parent) {
        ImGui::TextUnformatted("Grew out of the faith of");
        ImGui::SameLine();
        entity_link(in, {ET_RELIGION, re.parent - 1}, in.names.god(re.parent - 1).c_str());
    }
    ImGui::SeparatorText("Worshipped by");
    int n = 0;
    for (uint32_t c = 0; c < in.cultures.size(); ++c)
        if (in.cultures[c].religion == r && !(in.cultures[c].flags & CF_ENDED)) {
            entity_link(in, {ET_CULTURE, c});
            ImGui::SameLine();
            ImGui::TextDisabled("%s", people(in.cultures[c].pop).c_str());
            if (++n >= 60) break;
        }
    if (!n) ImGui::TextDisabled("No one now.");
    std::vector<uint32_t> daughters;
    for (uint32_t d = 0; d < in.religions.size(); ++d)
        if (in.religions[d].parent == r + 1) daughters.push_back(d);
    if (!daughters.empty()) {
        ImGui::SeparatorText("Faiths that grew from it");
        for (size_t k = 0; k < daughters.size() && k < 60; ++k)
            entity_link(in, {ET_RELIGION, daughters[k]}, in.names.god(daughters[k]).c_str());
    }
}

void ChronicleView::draw_polity(const ChronicleInputs& in, uint32_t p) {
    if (p >= in.polities.size()) return;
    const Polity& po = in.polities[p];
    const bool gone = po.flags & PF_ENDED;
    std::string title = in.names.polity(p);
    if (!title.empty()) title[0] = char(std::toupper(uint8_t(title[0])));
    ImGui::Text("%s", title.c_str());
    ImGui::SameLine();
    static const char* tiers[] = {"", "one tier of rule", "two tiers of rule", "three or more tiers of rule"};
    ImGui::TextDisabled("· polity · %s", tiers[std::clamp<int>(po.level, 1, 3)]);
    ImGui::Text("%s %s", gone ? "From" : "Since", format_year(po.founded).c_str());
    if (gone) {
        ImGui::SameLine();
        ImGui::Text("to %s (%d years)", format_year(po.ended).c_str(), po.ended - po.founded);
    }
    if (po.cause) {
        ImGui::SameLine();
        ImGui::TextUnformatted("·");
        ImGui::SameLine();
        event_link(in, po.cause - 1, false);
    }
    ImGui::TextUnformatted("Ruling people:");
    ImGui::SameLine();
    entity_link(in, {ET_CULTURE, po.culture});
    ImGui::SameLine();
    ImGui::TextUnformatted("· capital:");
    ImGui::SameLine();
    entity_link(in, {ET_SETTLEMENT, po.capital});
    if (!gone) {
        ImGui::Text("%s people in %u cells (%.0fk km2); at most %s", people(po.pop).c_str(), po.cells, po.area / 1000.0f,
                    people(po.peak_pop).c_str());
        ImGui::Text("Legitimacy %.2f · %.0f warriors · stores %.0f", po.legitimacy, po.army, po.treasury);
        if (po.level >= 2) {
            const float offices = 20.0f * po.level * (1.0f + po.cells / 10.0f);
            ImGui::Text("%.0f people of rank for %.0f offices%s · taxes %s · administration %.0f%%", po.elites, offices,
                        po.elites > 1.3f * offices ? " (too many: the disappointed turn against the throne)" : "",
                        po.tax > 1.05f ? "heavy" : "customary", po.admin * 100.0f);
        }
        if (po.ruler) {
            ImGui::TextUnformatted("Ruler:");
            ImGui::SameLine();
            entity_link(in, {ET_FIGURE, po.ruler - 1});
        }
        if (po.house) {
            ImGui::SameLine();
            ImGui::TextUnformatted("of");
            ImGui::SameLine();
            entity_link(in, {ET_ORG, po.house - 1});
        }
        if (po.overlord) {
            ImGui::TextUnformatted("Pays tribute to");
            ImGui::SameLine();
            entity_link(in, {ET_POLITY, po.overlord - 1});
        }
    } else {
        ImGui::Text("At its height %s people", people(po.peak_pop).c_str());
    }
    ImGui::Text("Succession: %s", succession_law_name(po.law));
    if (!gone && po.capital_cell < in.world.n && ImGui::SmallButton("Show on map")) map_request_.cell = int32_t(po.capital_cell);
    if (po.parent) {
        ImGui::TextUnformatted("Rose out of");
        ImGui::SameLine();
        entity_link(in, {ET_POLITY, po.parent - 1});
    }
    // Tributaries and offshoots.
    std::vector<uint32_t> tribs, kids;
    for (uint32_t q = 0; q < in.polities.size(); ++q) {
        if (in.polities[q].overlord == p + 1 && !(in.polities[q].flags & PF_ENDED)) tribs.push_back(q);
        if (in.polities[q].parent == p + 1) kids.push_back(q);
    }
    if (!tribs.empty()) {
        ImGui::SeparatorText("Tributaries");
        for (uint32_t q : tribs) entity_link(in, {ET_POLITY, q});
    }
    if (!kids.empty()) {
        ImGui::SeparatorText("Broke away or rose from it");
        for (size_t k = 0; k < kids.size() && k < 40; ++k) {
            entity_link(in, {ET_POLITY, kids[k]});
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", format_year(in.polities[kids[k]].founded).c_str());
        }
    }
    // Rulers, from the chronicle.
    ImGui::SeparatorText("Rulers");
    const auto& evs = index_.events_of({ET_POLITY, p});
    int n = 0;
    for (uint32_t i : evs) {
        const Event& e = in.events[i];
        if (e.type != EV_RULER || e.culture2 != p) continue;
        ImGui::Text("%s", format_date(e.year, e.day).c_str());
        ImGui::SameLine(170);
        entity_link(in, {ET_FIGURE, e.cell});
        static const char* how[] = {"heir", "chosen", "won the fight", "seized power", "founder"};
        ImGui::SameLine();
        ImGui::TextDisabled("%s", how[std::min<int>(e.flags, 4)]);
        if (++n >= 200) break;
    }
    // Its learning: what its priests and scribes keep.
    if (!gone) {
        std::vector<int> ids;
        uint32_t script = 0;
        for (uint32_t o = 0; o < in.orgs.size(); ++o) {
            if (in.orgs[o].polity != p + 1 || in.orgs[o].ended != kAlive) continue;
            for (int k = 0; k < techs().special_count(); ++k)
                if (size_t(o) * kMaxSpecialTech + k < in.org_tech.size() && in.org_tech[size_t(o) * kMaxSpecialTech + k] >= 64 &&
                    std::find(ids.begin(), ids.end(), techs().special(k)) == ids.end())
                    ids.push_back(techs().special(k));
            if (!script && o < in.org_script.size()) script = in.org_script[o];
        }
        if (!ids.empty()) {
            ImGui::SeparatorText("Learning");
            std::sort(ids.begin(), ids.end());
            knowledge_links(in, ids);
            if (script && script - 1 < in.scripts.size())
                ImGui::TextDisabled("Its scribes write %s, %s", script_kind_name(in.scripts[script - 1].kind),
                                    in.scripts[script - 1].parent ? "adapted from another people's script" : "a script of their own people's making");
        }
    }
    // Its bodies.
    bool any = false;
    for (uint32_t o = 0; o < in.orgs.size(); ++o)
        if (in.orgs[o].polity == p + 1 && in.orgs[o].ended == kAlive && in.orgs[o].kind != OK_ROYAL_HOUSE) {
            if (!any) ImGui::SeparatorText("Organizations");
            any = true;
            entity_link(in, {ET_ORG, o});
            ImGui::SameLine();
            ImGui::TextDisabled("power %.2f, loyalty %.2f", in.orgs[o].power, in.orgs[o].loyalty);
        }
    draw_population(in, {ET_POLITY, p}, "people");
    draw_timeline(in, {ET_POLITY, p});
}

void ChronicleView::draw_figure(const ChronicleInputs& in, uint32_t f) {
    if (f >= in.figures.size()) return;
    const Figure& fg = in.figures[f];
    ImGui::Text("%s", in.names.figure_full(f).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("\"%s\" · %s%s%s", in.names.figure_meaning(f).c_str(), fg.sex ? "woman" : "man",
                        fg.exceptional ? " · " : "", fg.exceptional ? exceptional_name(fg.exceptional) : "");
    // Age in whole years, counting the birthday.
    auto age_at = [&](int32_t y, int d) { return int(y - fg.born) - (d < fg.born_day ? 1 : 0); };
    if (fg.died == kAlive)
        ImGui::Text("Born %s, aged %d", format_date(fg.born, fg.born_day).c_str(), std::max(0, age_at(in.now, in.day)));
    else
        ImGui::Text("Born %s, died %s, aged %d", format_date(fg.born, fg.born_day).c_str(),
                    format_date(fg.died, fg.died_day).c_str(), std::max(0, age_at(fg.died, fg.died_day)));
    if (fg.death_event) {
        ImGui::SameLine();
        ImGui::TextUnformatted("·");
        ImGui::SameLine();
        event_link(in, fg.death_event - 1, false);
    }
    ImGui::TextUnformatted("Of");
    ImGui::SameLine();
    entity_link(in, {ET_CULTURE, fg.culture});
    if (fg.house) {
        ImGui::SameLine();
        ImGui::TextUnformatted("·");
        ImGui::SameLine();
        entity_link(in, {ET_ORG, fg.house - 1});
    }
    static const char* roles[] = {"", "ruler of", "governor in", "war leader of", "high priest of", "once ruler of", "scholar of"};
    if (fg.role != FR_NONE && fg.polity) {
        ImGui::Text("%s", roles[std::min<int>(fg.role, 6)]);
        ImGui::SameLine();
        entity_link(in, {ET_POLITY, fg.polity - 1});
    }
    if (fg.org && fg.org - 1 < in.orgs.size()) {
        static const char* ranks[] = {"member of", "officer of", "deputy of", "leader of"};
        ImGui::Text("%s", ranks[std::min<int>(fg.rank, 3)]);
        ImGui::SameLine();
        entity_link(in, {ET_ORG, fg.org - 1});
    }
    // What drives them now (state, not history: it changes as the years pass).
    if (fg.died == kAlive && (fg.frustration > 0.05f || fg.fear > 0.05f)) {
        ImGui::SeparatorText("On their mind");
        if (fg.frustration > 0.05f) {
            ImGui::Text("Thwarted ambition %.0f%%", fg.frustration * 100.0f);
            if (fg.frustration_ev) {
                ImGui::SameLine();
                ImGui::TextUnformatted("since");
                ImGui::SameLine();
                event_link(in, fg.frustration_ev - 1);
            }
        }
        if (fg.fear > 0.05f) {
            ImGui::Text("Fear %.0f%%", fg.fear * 100.0f);
            if (fg.fear_ev) {
                ImGui::SameLine();
                ImGui::TextUnformatted("since");
                ImGui::SameLine();
                event_link(in, fg.fear_ev - 1);
            }
        }
    }
    {   // Relationships, both ways.
        std::vector<const Relation*> mine, theirs;
        for (const Relation& r : in.relations) {
            if (r.from == f) mine.push_back(&r);
            else if (r.to == f) theirs.push_back(&r);
        }
        auto by_strength = [](const Relation* a, const Relation* b) { return std::fabs(a->opinion) > std::fabs(b->opinion); };
        std::sort(mine.begin(), mine.end(), by_strength);
        std::sort(theirs.begin(), theirs.end(), by_strength);
        auto feeling = [](float op) {
            return op >= 60    ? "loves"
                   : op >= 25  ? "likes"
                   : op >= 8   ? "thinks well of"
                   : op > -8   ? "is indifferent to"
                   : op > -25  ? "distrusts"
                   : op > -60  ? "dislikes"
                               : "hates";
        };
        auto faint = [](const Relation* r) { return std::fabs(r->opinion) < 5.0f; };
        mine.erase(std::remove_if(mine.begin(), mine.end(), faint), mine.end());
        theirs.erase(std::remove_if(theirs.begin(), theirs.end(), faint), theirs.end());
        auto row = [&](const Relation* r, uint32_t other, bool outward) {
            if (outward) {
                ImGui::Text("%s", feeling(r->opinion));
                ImGui::SameLine(ImGui::CalcTextSize("is indifferent to").x + 20.0f);
            }
            entity_link(in, {ET_FIGURE, other});
            if (!outward) {
                ImGui::SameLine();
                ImGui::Text("%s them", feeling(r->opinion));
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%+.0f)", r->opinion);
            if (r->cause) {
                ImGui::SameLine();
                ImGui::TextDisabled("because");
                ImGui::SameLine();
                event_link(in, r->cause - 1);
            }
        };
        if (!mine.empty() || !theirs.empty()) ImGui::SeparatorText("Relationships");
        for (size_t k = 0; k < mine.size() && k < 16; ++k) row(mine[k], mine[k]->to, true);
        for (size_t k = 0; k < theirs.size() && k < 16; ++k) row(theirs[k], theirs[k]->from, false);
    }
    std::vector<uint32_t> kids;
    for (uint32_t k = f + 1; k < in.figures.size(); ++k)
        if (in.figures[k].father == f + 1 || in.figures[k].mother == f + 1) kids.push_back(k);
    if (fg.father || fg.mother || fg.spouse || !kids.empty()) ImGui::SeparatorText("Family");
    auto kin = [&](const char* label, uint32_t k1) {
        if (!k1) return;
        ImGui::TextUnformatted(label);
        ImGui::SameLine(90);
        entity_link(in, {ET_FIGURE, k1 - 1});
    };
    kin("Father", fg.father);
    kin("Mother", fg.mother);
    kin(fg.sex ? "Husband" : "Wife", fg.spouse);
    for (uint32_t k : kids) {
        ImGui::TextUnformatted(in.figures[k].sex ? "Daughter" : "Son");
        ImGui::SameLine(90);
        entity_link(in, {ET_FIGURE, k});
        ImGui::SameLine();
        ImGui::TextDisabled("b. %s%s", format_year(in.figures[k].born).c_str(), in.figures[k].died == kAlive ? "" : " (dead)");
    }
    ImGui::SeparatorText("Character");
    std::string traits;
    for (int k = 0; k < kPersonality; ++k) {
        if (std::abs(fg.pers[k]) < 35) continue;
        if (!traits.empty()) traits += ", ";
        traits += std::string(std::abs(fg.pers[k]) > 75 ? "very " : "") + personality_name(k, fg.pers[k] > 0);
    }
    ImGui::TextWrapped("%s", traits.empty() ? "nothing out of the ordinary" : traits.c_str());
    std::string gifts;
    for (int k = 0; k < kTalents; ++k)
        if (fg.talent[k] >= 70) {
            if (!gifts.empty()) gifts += ", ";
            gifts += std::string(fg.talent[k] >= 150 ? "exceptional at " : "gifted at ") + talent_name(k);
        }
    if (!gifts.empty()) ImGui::TextWrapped("%s", gifts.c_str());
    if (fg.victories || fg.defeats) ImGui::Text("%u victories, %u defeats", fg.victories, fg.defeats);
    draw_timeline(in, {ET_FIGURE, f});
}

void ChronicleView::draw_org(const ChronicleInputs& in, uint32_t o) {
    if (o >= in.orgs.size()) return;
    const Organization& og = in.orgs[o];
    std::string title = in.names.organization(o);
    if (!title.empty()) title[0] = char(std::toupper(uint8_t(title[0])));
    ImGui::Text("%s", title.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("· %s", org_kind_name(og.kind));
    ImGui::Text("Since %s%s", format_year(og.founded).c_str(),
                og.ended == kAlive ? "" : (", until " + format_year(og.ended)).c_str());
    if (og.founder) {
        ImGui::TextUnformatted("Founded by");
        ImGui::SameLine();
        entity_link(in, {ET_FIGURE, og.founder - 1});
    }
    if (og.leader && og.kind != OK_ROYAL_HOUSE) {
        ImGui::TextUnformatted("Led by");
        ImGui::SameLine();
        entity_link(in, {ET_FIGURE, og.leader - 1});
    }
    if (og.polity) {
        ImGui::TextUnformatted(og.kind == OK_ROYAL_HOUSE ? "Rules or ruled" : "Serves");
        ImGui::SameLine();
        entity_link(in, {ET_POLITY, og.polity - 1});
    }
    if (og.hq && og.hq - 1 < in.settlements.size()) {
        ImGui::TextUnformatted("Seat:");
        ImGui::SameLine();
        entity_link(in, {ET_SETTLEMENT, og.hq - 1});
    }
    if (og.parent) {
        ImGui::TextUnformatted("Split from");
        ImGui::SameLine();
        entity_link(in, {ET_ORG, og.parent - 1});
    }
    if (og.kind != OK_ROYAL_HOUSE) {
        ImGui::Text("%s · leaders %s · %.0f members · wealth %.0f", org_status_name(og.status), org_rule_name(og.rule), og.members,
                    og.wealth);
        ImGui::Text("Armed men %.0f · income %.0f a year", og.men, og.income);
        ImGui::Text("Power %.2f · loyalty to the ruler %.2f · cohesion %.2f · has served %u ruling houses", og.power, og.loyalty,
                    og.cohesion, og.dynasties);
        if (og.grievance) {
            ImGui::TextUnformatted("Grievance:");
            ImGui::SameLine();
            event_link(in, og.grievance - 1);
        }
        static const char* wants[] = {"wealth", "influence", "piety", "independence"};
        std::string agenda;
        for (int k = 0; k < kAgenda; ++k)
            if (og.agenda[k] > 30) agenda += std::string(agenda.empty() ? "" : ", ") + wants[k];
        if (!agenda.empty()) ImGui::Text("Wants %s", agenda.c_str());
        // Officers.
        bool any = false;
        static const char* ranks[] = {"member", "officer", "deputy", "leader"};
        for (uint32_t f = 0; f < in.figures.size(); ++f) {
            const Figure& x = in.figures[f];
            if (x.org != o + 1 || x.died != kAlive) continue;
            if (!any) ImGui::SeparatorText("Officers");
            any = true;
            ImGui::TextDisabled("%-8s", ranks[std::min<int>(x.rank, 3)]);
            ImGui::SameLine(90);
            entity_link(in, {ET_FIGURE, f});
        }
        std::vector<int> keeps;
        for (int k = 0; k < techs().special_count(); ++k)
            if (size_t(o) * kMaxSpecialTech + k < in.org_tech.size() && in.org_tech[size_t(o) * kMaxSpecialTech + k] >= 64)
                keeps.push_back(techs().special(k));
        if (!keeps.empty()) {
            ImGui::SeparatorText(og.ended == kAlive ? "Keeps the knowledge of" : "Kept the knowledge of");
            knowledge_links(in, keeps);
        }
        std::vector<uint32_t> splinters;
        for (uint32_t x = 0; x < in.orgs.size(); ++x)
            if (in.orgs[x].parent == o + 1) splinters.push_back(x);
        if (!splinters.empty()) {
            ImGui::SeparatorText("Split off from it");
            for (uint32_t x : splinters) entity_link(in, {ET_ORG, x});
        }
    }
    if (og.kind == OK_ROYAL_HOUSE || og.kind == OK_NOBLE_HOUSE) {
        ImGui::SeparatorText("Members");
        int n = 0;
        for (uint32_t f = 0; f < in.figures.size() && n < 120; ++f)
            if (in.figures[f].house == o + 1) {
                entity_link(in, {ET_FIGURE, f});
                ImGui::SameLine();
                ImGui::TextDisabled("%s%s", format_year(in.figures[f].born).c_str(),
                                    in.figures[f].role == FR_RULER || in.figures[f].role == FR_FORMER_RULER ? " · ruled" : "");
                ++n;
            }
    }
    draw_timeline(in, {ET_ORG, o});
}

void ChronicleView::knowledge_links(const ChronicleInputs& in, const std::vector<int>& ids) {
    const float right = ImGui::GetContentRegionAvail().x;
    float x = 0;
    for (size_t k = 0; k < ids.size(); ++k) {
        const std::string label = techs()[size_t(ids[k])].name + (k + 1 < ids.size() ? "," : "");
        const float w = ImGui::CalcTextSize(label.c_str()).x;
        if (k > 0) {
            if (x + w + 8.0f < right) ImGui::SameLine();
            else x = 0;
        }
        entity_link(in, {ET_TECH, uint32_t(ids[k])}, label.c_str());
        x += w + 8.0f;
    }
}

void ChronicleView::draw_tech(const ChronicleInputs& in, uint32_t t) {
    const TechTable& T = techs();
    if (t >= T.size()) return;
    const TechDef& D = T[t];
    std::string title = D.name;
    if (!title.empty()) title[0] = char(std::toupper(uint8_t(title[0])));
    ImGui::Text("%s", title.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("· technology · %s · %s", D.category.c_str(),
                        D.holder == TH_COMMON ? "common knowledge, carried by whole peoples"
                        : D.holder == TH_PRIESTS ? "kept by priests" : "kept by scribes");
    if (D.start) ImGui::TextDisabled("Known to everyone in 10,000 BCE.");
    if (t < in.tech_first.size() && in.tech_first[t]) {
        ImGui::TextUnformatted("First:");
        ImGui::SameLine();
        event_link(in, in.tech_first[t] - 1);
    } else if (!D.start) {
        ImGui::TextDisabled("Not yet invented anywhere.");
    }
    const std::vector<int> n = tech_counts(in);
    ImGui::Text("Known now by %d %s", n[t], D.holder == TH_COMMON ? "peoples" : "realms");
    if (!D.needs.empty()) {
        ImGui::TextUnformatted("Needs:");
        for (size_t a = 0; a < D.needs.size(); ++a) {
            ImGui::SameLine();
            if (a) {
                ImGui::TextDisabled("or");
                ImGui::SameLine();
            }
            for (size_t b = 0; b < D.needs[a].size(); ++b) {
                if (b) {
                    ImGui::SameLine();
                    ImGui::TextUnformatted("+");
                    ImGui::SameLine();
                }
                entity_link(in, {ET_TECH, uint32_t(D.needs[a][b])});
            }
        }
    }
    std::string when;
    for (int c = 0; c < TCN_COUNT; ++c)
        if (D.when >> c & 1) when += std::string(when.empty() ? "" : ", ") + tech_cond_name(c);
    if (!when.empty()) ImGui::TextWrapped("Only where: %s", when.c_str());
    std::string first_where;
    for (int c = 0; c < TCN_COUNT; ++c)
        if (D.invent >> c & 1) first_where += std::string(first_where.empty() ? "" : ", ") + tech_cond_name(c);
    if (!first_where.empty()) ImGui::TextWrapped("First worked out only where also: %s", first_where.c_str());
    std::string boosts;
    for (const auto& [c, f] : D.boosts) boosts += std::string(boosts.empty() ? "" : ", ") + tech_cond_name(c) + " (x" + std::to_string(int(f)) + ")";
    if (D.stimulus) boosts += std::string(boosts.empty() ? "" : ", ") + "word of it elsewhere (x10)";
    if (!boosts.empty()) ImGui::TextWrapped("More likely to be worked out under: %s", boosts.c_str());
    if (!D.effects.empty()) {
        std::string eff;
        for (const TechMod& m : D.effects) {
            char b[96];
            std::snprintf(b, sizeof b, "%s%s %+.0f%%%s%s", eff.empty() ? "" : ", ", tech_effect_name(m.what), m.value * 100.0f,
                          m.where >= 0 ? " where " : "", m.where >= 0 ? tech_cond_name(m.where) : "");
            eff += b;
        }
        ImGui::TextWrapped("Gives: %s", eff.c_str());
    }
    if (D.minpop > 0) ImGui::TextDisabled("Needs about %.0f people in touch with each other to keep it alive.", D.minpop);
    // What it opens.
    std::vector<int> opens;
    for (size_t k = 0; k < T.size(); ++k)
        for (const auto& all : T[k].needs)
            if (std::find(all.begin(), all.end(), int(t)) != all.end()) { opens.push_back(int(k)); break; }
    if (!opens.empty()) {
        ImGui::SeparatorText("Leads to");
        knowledge_links(in, opens);
    }
    // Hearths: every independent invention.
    const auto& evs = index_.events_of({ET_TECH, t});
    int hearths = 0;
    for (uint32_t i : evs)
        if (in.events[i].type == EV_INVENTION) ++hearths;
    if (hearths) {
        ImGui::SeparatorText(hearths == 1 ? "Invented once" : ("Invented " + std::to_string(hearths) + " times").c_str());
        for (uint32_t i : evs)
            if (in.events[i].type == EV_INVENTION) event_link(in, i);
    }
    if (int(t) == T.writing && !in.scripts.empty()) {
        ImGui::SeparatorText("Scripts");
        for (size_t k = 0; k < in.scripts.size() && k < 200; ++k) {
            const Script& sc = in.scripts[k];
            ImGui::Text("%s", format_year(sc.founded).c_str());
            ImGui::SameLine(120);
            entity_link(in, {ET_CULTURE, sc.culture});
            ImGui::SameLine();
            ImGui::TextDisabled("%s%s%s", script_kind_name(sc.kind), sc.parent ? ", adapted" : sc.stimulus ? ", invented on hearing of writing" : ", invented",
                                sc.polity && sc.polity - 1 < in.polities.size() ? (" in " + in.names.polity(sc.polity - 1)).c_str() : "");
        }
    }
    draw_timeline(in, {ET_TECH, t});
}

void ChronicleView::draw_population(const ChronicleInputs& in, EntityRef e, const char* what) {
    Page p;
    p.entity = e;
    if (!(series_page_ == p) || series_version_ != in.version) {
        series_page_ = p;
        series_version_ = in.version;
        series_.clear();
        series_max_ = 0;
        int32_t last = INT32_MIN;
        for (const EntityStat& s : in.entity_stats) {
            if (s.type != e.type || s.id != e.id) continue;
            if (series_.empty()) series_y0_ = s.year;
            // Fill gaps (years it was below the recording threshold) with zero.
            if (last != INT32_MIN)
                for (int32_t y = last + 100; y < s.year; y += 100) series_.push_back(0.0f);
            series_.push_back(s.value);
            series_max_ = std::max(series_max_, s.value);
            last = s.year;
        }
        series_y1_ = last;
    }
    if (series_.size() < 2) return;
    ImGui::SeparatorText("Over time");
    char overlay[128];
    std::snprintf(overlay, sizeof overlay, "%s, %s .. %s (at most %s)", what, format_year(series_y0_).c_str(),
                  format_year(series_y1_).c_str(), people(series_max_).c_str());
    ImGui::PlotLines("##pop", series_.data(), int(series_.size()), 0, overlay, 0.0f, series_max_ * 1.1f,
                     ImVec2(-1, 90));
}

void ChronicleView::draw_timeline(const ChronicleInputs& in, EntityRef e) {
    const std::vector<uint32_t>& evs = index_.events_of(e);
    ImGui::SeparatorText("Timeline");
    if (evs.empty()) {
        ImGui::TextDisabled("Nothing recorded.");
        return;
    }
    ImGui::TextDisabled("%zu events", evs.size());
    // In order of date (the yearly systems log a year's events in no particular order of day).
    std::vector<uint32_t> sorted = evs;
    std::stable_sort(sorted.begin(), sorted.end(), [&](uint32_t a, uint32_t b) {
        const Event& x = in.events[a];
        const Event& y = in.events[b];
        return x.year != y.year ? x.year < y.year : x.day < y.day;
    });
    ImGui::BeginChild("timeline", ImVec2(0, std::min(400.0f, 22.0f * float(evs.size()) + 10.0f)), ImGuiChildFlags_Borders);
    ImGuiListClipper clip;
    clip.Begin(int(evs.size()));
    while (clip.Step())
        for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) event_link(in, sorted[size_t(r)]);
    ImGui::EndChild();
}

}  // namespace sim8
