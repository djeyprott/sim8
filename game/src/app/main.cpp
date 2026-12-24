// sim8: the observer app: map modes, time controls, cell inspector, events, profiler.
//
// The simulation runs on its own thread and publishes a snapshot after every
// simulated year; the UI only ever reads the latest snapshot, so it stays at
// full frame rate whatever the simulation speed.
#include <GLFW/glfw3.h>

#include <algorithm>
#include <map>
#include <atomic>
#include <bit>
#include <iterator>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/chronicle_view.h"
#include "app/map_view.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "sim/disease_names.h"
#include "sim/simulation.h"
#include "sim/names.h"
#include "sim/stats.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

using namespace sim8;

namespace {

struct GroupRow { uint32_t cell, culture; float pop, stores, stress; uint8_t livelihood; int8_t staple; uint64_t known; uint32_t language; uint64_t tech; uint8_t bond; uint32_t tribe; uint32_t faith; };

// The chronicle grows to megabytes; it is shared between snapshots and refreshed at most twice a second.
struct ChronicleData {
    std::vector<Event> events;
    std::vector<CauseLink> pool;
    std::vector<EntityStat> entity_stats;
    uint64_t version = 0;
};

struct Snapshot {
    MapData map;
    PopStats stats;
    std::vector<GroupRow> groups;
    std::shared_ptr<const ChronicleData> chron;
    std::vector<Settlement> settlements;
    std::vector<NameLayer> name_layers;   // towns whose names passed into another tongue
    std::vector<Culture> culture_list;
    std::vector<float> culture_traits;
    std::vector<Language> languages;
    std::vector<SoundChange> changes;
    std::vector<Religion> religions;
    std::vector<Polity> polities;
    std::vector<War> wars;
    std::vector<ArmyStep> army_steps;
    std::vector<TradeLink> trade_links;
    std::vector<float> market_stock, market_through;
    std::vector<int32_t> cell_market;
    std::vector<TradePost> trade_posts;
    std::vector<float> toll_income;
    std::vector<uint8_t> slave_law;
    std::vector<float> slave_income;
    std::vector<Company> companies;
    std::vector<Tribe> tribes;
    std::vector<Province> provinces;
    std::vector<Fee> fees;
    std::vector<PrivateWar> private_wars;
    std::vector<float> feudal_custom;
    std::vector<uint8_t> serf_law;
    std::vector<Disease> diseases;
    std::vector<uint32_t> polity_faith;
    std::vector<float> realm_faith_share, cell_church, cell_fields;
    std::vector<uint8_t> faith_policy;
    std::vector<uint32_t> cell_church_faith;
    std::vector<uint32_t> disease_slot;
    std::vector<Figure> figures;
    std::vector<Organization> orgs;
    std::vector<Relation> relations;
    std::vector<uint64_t> culture_tech;
    std::vector<uint8_t> org_tech;
    std::vector<uint32_t> org_script;
    std::vector<Script> scripts;
    std::vector<uint32_t> tech_first;
    uint64_t seed = 0;
    size_t cultures = 0;
    GlobalClimate global;
    std::vector<float> hist_glacial, hist_monsoon, hist_sea;
    double earth_likeness = 0.5;
    std::vector<SystemEntry> systems;
    double years_per_second = 0;
    uint64_t hash = 0;
    uint64_t version = 0;
};

// Owns the Simulation; runs it on a background thread.
class Runner {
public:
    Runner(const World& world, uint64_t seed, int threads, ClimateParams climate)
        : world_n_(world.n), sim_(world, seed, threads, climate) { publish(0); }
    ~Runner() { stop(); }

    void start() { thread_ = std::thread([this] { loop(); }); }
    void stop() {
        quit_ = true;
        if (thread_.joinable()) thread_.join();
    }

    std::atomic<bool> playing{false};
    std::atomic<float> years_per_second{20.0f};   // target speed
    std::atomic<int64_t> step_days{0};

    void request_save(const std::string& p) { std::lock_guard<std::mutex> l(cmd_mu_); save_ = p; }
    void request_load(const std::string& p) { std::lock_guard<std::mutex> l(cmd_mu_); load_ = p; }
    std::string message() { std::lock_guard<std::mutex> l(cmd_mu_); return message_; }

    std::shared_ptr<const Snapshot> snapshot() {
        std::lock_guard<std::mutex> l(snap_mu_);
        return snap_;
    }

private:
    void loop() {
        auto last = std::chrono::steady_clock::now();
        double owed = 0, measured = 0;
        while (!quit_) {
            handle_commands();
            auto now = std::chrono::steady_clock::now();
            double dt = std::chrono::duration<double>(now - last).count();
            last = now;
            int64_t days = 0;
            if (playing) {
                owed = std::min(owed + dt * years_per_second.load() * kDaysPerYear, 50.0 * kDaysPerYear);
                days = int64_t(owed);
                owed -= double(days);
            } else {
                owed = 0;
            }
            days += step_days.exchange(0);
            if (days == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
            auto t0 = std::chrono::steady_clock::now();
            const int64_t total = days;
            // A year at a time (checking for quit), then what remains.
            while (days >= kDaysPerYear && !quit_) {
                sim_.run_days(kDaysPerYear);
                days -= kDaysPerYear;
            }
            if (!quit_) sim_.run_days(days);
            double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (took > 0) measured = 0.8 * measured + 0.2 * (double(total) / kDaysPerYear / took);
            // At high speed, publish at most ~30 times a second: a snapshot copies every group.
            auto pub_now = std::chrono::steady_clock::now();
            if (!playing || pub_now - last_publish_ >= std::chrono::milliseconds(33)) {
                publish(measured);
                last_publish_ = pub_now;
            }
        }
    }
    void handle_commands() {
        std::string save, load;
        {
            std::lock_guard<std::mutex> l(cmd_mu_);
            save.swap(save_);
            load.swap(load_);
        }
        try {
            if (!save.empty()) { sim_.save(save); set_message("Saved " + save); }
            if (!load.empty()) {
                sim_.load(load);
                set_message("Loaded " + load);
                last_chronicle_ = {};   // a fresh chronicle
                publish(0);
            }
        } catch (const std::exception& e) {
            set_message(std::string("Error: ") + e.what());
        }
    }
    void set_message(const std::string& m) { std::lock_guard<std::mutex> l(cmd_mu_); message_ = m; }
    void publish(double yps) {
        auto s = std::make_shared<Snapshot>();
        const SimState& st = sim_.state();
        s->map.year = sim_.year();
        s->map.day = sim_.day();
        s->map.sea_level = st.sea_level;
        s->map.temp = st.temp;
        s->map.precip = st.precip;
        s->map.land = st.land;
        s->map.ice = st.ice;
        s->map.capacity = st.capacity;
        sim_.cell_totals(s->map.pop, s->map.top_culture);
        s->stats = population_stats(sim_);
        const Groups& g = st.groups;
        s->groups.reserve(s->stats.groups);
        for (size_t i = 0; i < g.slots(); ++i)
            if (g.pop[i] > 0) {
                uint64_t tm = 0;   // what the group knows (well enough to count)
                for (int k = 0; k < kMaxCommonTech && i * kMaxCommonTech + k < g.tech.size(); ++k)
                    if (g.tech[i * kMaxCommonTech + k] >= 64) tm |= 1ull << k;
                s->groups.push_back({g.cell[i], g.culture[i], g.pop[i], g.stores[i], g.stress[i], g.livelihood[i],
                                     g.staple[i], g.known[i], g.language[i], tm, g.bond[i], g.tribe[i], i < g.faith.size() ? g.faith[i] : 0});
            }
        // Way of life and main crop of the most people in each cell.
        s->map.livelihood.assign(world_n_, 255);
        s->map.staple.assign(world_n_, -1);
        s->map.top_language.assign(world_n_, 0xFFFFFFFFu);
        s->map.top_family.assign(world_n_, 0xFFFFFFFFu);
        {
            std::vector<float> most(world_n_, 0.0f);
            s->map.bond.assign(world_n_, 0.0f);
            s->map.farm.assign(world_n_, 0.0f);
            s->map.tribe.assign(world_n_, 0);
            std::vector<float> tribe_most(world_n_, 0.0f);
            {   // The faith of most of each cell's people.
                s->map.faith.assign(world_n_, 0);
                std::vector<std::pair<uint64_t, float>> v;
                v.reserve(s->groups.size());
                for (const GroupRow& r : s->groups) v.push_back({uint64_t(r.cell) << 32 | r.faith, r.pop});
                std::sort(v.begin(), v.end());
                std::vector<float> fmost(world_n_, 0.0f);
                for (size_t i = 0; i < v.size();) {
                    size_t j = i;
                    float sum = 0;
                    while (j < v.size() && v[j].first == v[i].first) sum += v[j++].second;
                    const uint32_t cell = uint32_t(v[i].first >> 32);
                    if (sum > fmost[cell]) { fmost[cell] = sum; s->map.faith[cell] = uint32_t(v[i].first & 0xFFFFFFFFu) + 1; }
                    i = j;
                }
                s->map.faith_founded.resize(st.religions.size());
                for (size_t k = 0; k < st.religions.size(); ++k) s->map.faith_founded[k] = (st.religions[k].flags & RF_FOUNDED) ? 1 : 0;
            }
            for (const GroupRow& r : s->groups) {
                if (!r.bond && r.livelihood == LV_FARMING) s->map.farm[r.cell] += r.pop;
                if (r.bond) s->map.bond[r.cell] += r.pop;
                else if (r.tribe && r.pop > tribe_most[r.cell] && r.tribe - 1 < st.tribes.size() &&
                         st.orgs[st.tribes[r.tribe - 1].org].ended == kAlive) {   // (read from the state: copied below)
                    tribe_most[r.cell] = r.pop;
                    s->map.tribe[r.cell] = r.tribe;
                }
            }
            for (const GroupRow& r : s->groups)
                if (r.pop > most[r.cell] && !r.bond) {
                    most[r.cell] = r.pop;
                    s->map.livelihood[r.cell] = r.livelihood;
                    s->map.staple[r.cell] = r.staple;
                    s->map.top_language[r.cell] = r.language;
                    s->map.top_family[r.cell] = st.languages[r.language].family;
                }
        }
        s->settlements = st.settlements;
        s->name_layers = st.name_layers;
        s->culture_list = st.cultures;
        s->culture_traits = st.culture_traits;
        s->languages = st.languages;
        s->changes = st.sound_changes;
        s->religions = st.religions;
        s->polities = st.polities;
        s->wars = st.wars;
        s->army_steps = st.army_steps;
        s->trade_links = st.trade_links;
        s->market_stock = st.market_stock;
        s->market_through = st.market_through;
        s->cell_market = st.cell_market;
        s->trade_posts = st.trade_posts;
        s->toll_income = st.toll_income;
        s->slave_law = st.slave_law;
        s->slave_income = st.slave_income;
        s->companies = st.companies;
        s->tribes = st.tribes;
        s->provinces = st.provinces;
        s->map.province = st.cell_province;
        s->map.tenure.assign(st.provinces.size(), 0);
        for (size_t k = 0; k < st.provinces.size(); ++k) s->map.tenure[k] = st.provinces[k].tenure;
        s->map.client.assign(st.polities.size(), 0);
        for (size_t k = 0; k < st.polities.size(); ++k) s->map.client[k] = (st.polities[k].flags & PF_CLIENT) ? 1 : 0;
        s->fees = st.fees;
        s->private_wars = st.private_wars;
        s->feudal_custom = st.feudal_custom;
        s->serf_law = st.serf_law;
        s->map.serf = st.cell_serf;
        s->map.endemic = st.cell_endemic;
        s->map.raging = st.cell_infected;
        s->map.sick_year = st.cell_sick_year;
        s->diseases = st.diseases;
        s->polity_faith = st.polity_faith;
        s->realm_faith_share = st.realm_faith_share;
        s->faith_policy = st.faith_policy;
        s->cell_church = st.cell_church;
        s->cell_fields = st.cell_fields;
        s->cell_church_faith = st.cell_church_faith;
        s->disease_slot = st.disease_slot;
        s->map.castle = st.cell_castle;
        s->map.fees.assign(st.cell_province.size(), 0.0f);
        for (const Fee& f : st.fees)
            if (f.province && f.cell < s->map.fees.size()) s->map.fees[f.cell] += f.share;
        s->map.feud.assign(st.provinces.size(), 0);
        for (size_t k = 0; k < st.provinces.size(); ++k) s->map.feud[k] = st.provinces[k].war ? 1 : 0;
        s->figures = st.figures;
        {   // Deaths and falls dated later this year are still to come.
            const int64_t yr_now = int64_t(sim_.year());
            const uint16_t today = uint16_t(sim_.day());
            for (Figure& f : s->figures)
                if (f.died == yr_now && f.died_day > today) f.died = kAlive;
            for (size_t i = st.events.size(); i-- > 0;) {
                const Event& e = st.events[i];
                if (e.year < yr_now - 1) break;
                if (e.year == yr_now && e.day > today && e.type == EV_POLITY_ENDS && e.culture2 < s->polities.size()) {
                    Polity& po = s->polities[e.culture2];
                    po.flags &= uint8_t(~PF_ENDED);
                    po.ended = kAlive;
                }
            }
        }
        s->orgs = st.orgs;
        s->relations = st.relations;
        s->culture_tech = st.culture_tech;
        s->org_tech = st.org_tech;
        s->org_script = st.org_script;
        s->scripts = st.scripts;
        s->tech_first = st.tech_first;
        s->map.owner = st.cell_owner;
        s->map.control = st.cell_control;
        {   // Metal ages per cell, and which realms write.
            const TechTable& T = techs();
            const int cu = T.copper >= 0 ? T[size_t(T.copper)].slot : -1, br = T.bronze >= 0 ? T[size_t(T.bronze)].slot : -1,
                      fe = T.iron >= 0 ? T[size_t(T.iron)].slot : -1;
            s->map.age.assign(world_n_, 255);
            std::vector<float> most(world_n_, 0.0f);
            for (const GroupRow& r : s->groups)
                if (r.pop > most[r.cell] && !r.bond) {
                    most[r.cell] = r.pop;
                    s->map.age[r.cell] = fe >= 0 && (r.tech >> fe & 1) ? 3 : br >= 0 && (r.tech >> br & 1) ? 2 : cu >= 0 && (r.tech >> cu & 1) ? 1 : 0;
                }
            s->map.literate.assign(st.polities.size(), 0);
            const int ws = T.writing >= 0 ? T[size_t(T.writing)].slot : -1;
            for (size_t o = 0; o < st.orgs.size() && ws >= 0; ++o)
                if (st.orgs[o].ended == kAlive && st.orgs[o].polity && o * kMaxSpecialTech + size_t(ws) < st.org_tech.size() &&
                    st.org_tech[o * kMaxSpecialTech + size_t(ws)] >= 64)
                    s->map.literate[st.orgs[o].polity - 1] = 1;
        }
        s->map.overlord.resize(st.polities.size());
        s->map.nomad.resize(st.polities.size());
        s->map.polity_pop.resize(st.polities.size());
        for (size_t p = 0; p < st.polities.size(); ++p) {
            s->map.overlord[p] = st.polities[p].overlord;
            s->map.nomad[p] = (st.polities[p].flags & PF_NOMAD) ? 1 : 0;
            s->map.polity_pop[p] = (st.polities[p].flags & PF_ENDED) ? 0.0f : st.polities[p].pop;
        }
        s->seed = st.seed;
        {
            std::shared_ptr<const ChronicleData> prev;
            {
                std::lock_guard<std::mutex> l(snap_mu_);
                if (snap_) prev = snap_->chron;
            }
            const auto now = std::chrono::steady_clock::now();
            if (prev && playing && now - last_chronicle_ < std::chrono::milliseconds(500) &&
                prev->events.size() <= st.events.size()) {
                s->chron = prev;
            } else {
                auto c = std::make_shared<ChronicleData>();
                c->events = st.events;
                // What is dated later this year has not happened yet: hidden until its day.
                const int64_t yr_now = int64_t(sim_.year());
                const uint16_t today = uint16_t(sim_.day());
                for (size_t i = c->events.size(); i-- > 0;) {
                    Event& e = c->events[i];
                    if (e.year < yr_now - 1) break;
                    if (e.year == yr_now && e.day > today) e.type = 0;
                }
                c->pool = st.cause_pool;
                c->entity_stats = st.entity_stats;
                c->version = prev ? prev->version + 1 : 1;
                s->chron = std::move(c);
                last_chronicle_ = now;
            }
        }
        s->cultures = st.cultures.size();
        s->global = st.global;
        s->hist_glacial = st.hist_glacial;
        s->hist_monsoon = st.hist_monsoon;
        s->hist_sea = st.hist_sea;
        s->earth_likeness = sim_.climate_params().earth_likeness;
        s->map.glacial = st.global.glacial;
        s->map.monsoon = st.global.monsoon;
        s->map.replay = sim_.climate_params().strength <= 0;
        s->systems = sim_.scheduler().systems();
        s->years_per_second = yps;
        s->hash = sim_.hash();
        std::lock_guard<std::mutex> l(snap_mu_);
        s->version = snap_ ? snap_->version + 1 : 1;
        snap_ = std::move(s);
    }

    uint32_t world_n_;
    Simulation sim_;
    std::chrono::steady_clock::time_point last_publish_{}, last_chronicle_{};
    std::thread thread_;
    std::atomic<bool> quit_{false};
    std::mutex snap_mu_, cmd_mu_;
    std::shared_ptr<const Snapshot> snap_;
    std::string save_, load_, message_;
};

std::string find_world(int argc, char** argv) {
    if (argc > 1) return argv[1];
    for (const char* p : {"world_f77.s8w", "sim8_world/world_f77.s8w", "../bake/world_f77.s8w"})
        if (std::filesystem::exists(p)) return p;
    return "world_f77.s8w";
}

void default_layout(ImGuiID dockspace) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->Size);
    ImGuiID main = dockspace, left, bottom;
    left = ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.22f, nullptr, &main);
    ImGuiID left_bottom = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.22f, nullptr, &left);
    bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.26f, nullptr, &main);
    ImGui::DockBuilderDockWindow("Map", main);
    ImGui::DockBuilderDockWindow("Chronicle", main);
    ImGui::DockBuilderDockWindow("Inspector", left);
    ImGui::DockBuilderDockWindow("New game", left_bottom);
    ImGui::DockBuilderDockWindow("Time", bottom);
    ImGui::DockBuilderDockWindow("Events", bottom);
    ImGui::DockBuilderDockWindow("Climate", bottom);
    ImGui::DockBuilderDockWindow("Profiler", bottom);
    ImGui::DockBuilderDockWindow("World", bottom);
    ImGui::DockBuilderFinish(dockspace);
    if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(bottom)) node->SelectedTabId = ImHashStr("Time");
    if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(main)) node->SelectedTabId = ImHashStr("Map");
}

}  // namespace

int main(int argc, char** argv) {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1600, 950, "sim8: human history simulator", nullptr, nullptr);
    if (!window) return 1;
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    const bool first_run = !std::filesystem::exists("imgui.ini");
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    std::string world_path = find_world(argc, argv);
    std::unique_ptr<World> world;
    std::string load_error;
    try {
        world = std::make_unique<World>(World::load(world_path));
    } catch (const std::exception& e) {
        load_error = e.what();
    }

    std::unique_ptr<Runner> runner;
    std::unique_ptr<MapView> map;
    GLuint tex = 0;
    std::vector<uint8_t> rgba;
    // The sharp layer: when zoomed in and the view holds still, the visible area is drawn at screen
    // resolution from the nearest cell under each pixel (the coarse texture blurs when stretched).
    struct ViewKey {
        float x = -1, y = -1, scale = 0, w = 0, h = 0, fb = 1;
        bool operator==(const ViewKey& o) const {
            return x == o.x && y == o.y && scale == o.scale && w == o.w && h == o.h && fb == o.fb;
        }
    };
    GLuint sharp_tex = 0;
    ViewKey sharp_key, seen_key;
    bool sharp_ok = false;
    double seen_since = 0;
    int sharp_w = 0, sharp_h = 0;
    std::vector<int32_t> sharp_lookup;
    std::vector<uint32_t> cell_cols;
    std::vector<uint8_t> sharp_rgba;
    uint64_t sharp_version = 0;
    // Realm names placed inside their borders (map px), rebuilt with each snapshot.
    struct RealmLabel { float x, y, size; std::string text; };
    std::vector<RealmLabel> labels;
    uint64_t label_version = ~0ull;
    float label_w = 0;
    MapMode label_mode = MapMode::Count;
    MapMode sharp_mode = MapMode::Count;
    uint64_t drawn_version = 0;
    MapMode mode = MapMode::Terrain, drawn_mode = MapMode::Count;
    int threads = std::max(1, int(std::thread::hardware_concurrency()) - 1);
    uint64_t seed = 1;
    char save_path[256] = "sim8_save.sav";
    bool show_rivers = true;
    int32_t hover = -1;
    int32_t selected_event = -1;            // index into the event log
    bool show_type[EV_TYPE_COUNT];
    std::fill(std::begin(show_type), std::end(show_type), true);
    bool show_settlements = true;
    bool show_legend = true;
    bool show_armies = true;
    float view_zoom = 1.0f, view_x = 0.0f, view_y = 0.0f;   // map view: zoom, and the map pixel at the top-left
    bool view_reset = true;   // start centred
    float earth_likeness = 0.5f;
    bool replay = false;
    int new_seed = 1;
    ChronicleView chronicle;
    MapRequest map_request;

    auto new_runner = [&] {
        ClimateParams cp;
        cp.earth_likeness = earth_likeness;
        if (replay) cp.strength = 0;
        runner.reset();
        runner = std::make_unique<Runner>(*world, seed, threads, cp);
        runner->start();
        selected_event = -1;
        drawn_version = 0;
        sharp_ok = false;
        chronicle = ChronicleView();
    };
    auto start_world = [&] {
        new_runner();
        map = std::make_unique<MapView>(*world, 1440, 720);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };
    if (world) start_world();

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
        static bool layout_done = false;
        if (first_run && !layout_done) { default_layout(dockspace); }
        layout_done = true;

        if (!world) {
            ImGui::Begin("Map");
            ImGui::TextWrapped("Could not load the world file '%s': %s", world_path.c_str(), load_error.c_str());
            ImGui::TextWrapped("Put world_f77.s8w (from the sim8 release, or baked with sim8-bake.exe) next to "
                               "sim8.exe, or pass its path on the command line.");
            ImGui::End();
        } else {
            auto snap = runner->snapshot();
            NameBook names(*world, snap->seed, snap->culture_list, snap->languages, snap->changes, snap->settlements,
                           snap->religions);
            names.set_powers(&snap->polities, &snap->figures, &snap->orgs);
            names.set_events(&snap->chron->events);
            names.set_traits(&snap->culture_traits);
            names.set_name_layers(&snap->name_layers);
            if (snap->version != drawn_version || mode != drawn_mode) {
                map->cell_colours(mode, snap->map, cell_cols);
                MapView::fill(map->coarse_lookup(), cell_cols, rgba);
                if (mode == MapMode::Polities)
                    MapView::outline(map->coarse_lookup(), map->width(), map->height(), snap->map.owner, rgba, 1, true);
                glBindTexture(GL_TEXTURE_2D, tex);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, map->width(), map->height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                             rgba.data());
                drawn_version = snap->version;
                drawn_mode = mode;
            }

            // --- Map
            ImGui::Begin("Map");
            {
                const float right = ImGui::GetWindowContentRegionMax().x;
                for (int m = 0; m <= int(MapMode::Count) + 3; ++m) {
                    const char* label = m < int(MapMode::Count) ? map_mode_name(MapMode(m))
                                        : m == int(MapMode::Count) ? "Navigable rivers"
                                        : m == int(MapMode::Count) + 1 ? "Settlements"
                                        : m == int(MapMode::Count) + 2 ? "Armies" : "Legend";
                    float wdt = ImGui::CalcTextSize(label).x + ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().ItemSpacing.x;
                    if (m) {
                        ImGui::SameLine();
                        if (ImGui::GetCursorPosX() + wdt > right) ImGui::NewLine();
                    }
                    if (m < int(MapMode::Count)) {
                        if (ImGui::RadioButton(label, mode == MapMode(m))) mode = MapMode(m);
                    } else {
                        ImGui::Checkbox(label, m == int(MapMode::Count) ? &show_rivers
                                               : m == int(MapMode::Count) + 1 ? &show_settlements
                                               : m == int(MapMode::Count) + 2 ? &show_armies : &show_legend);
                    }
                }
                ImGui::SameLine();
                if (ImGui::GetCursorPosX() + 220 > right) ImGui::NewLine();
                if (ImGui::SmallButton("Reset view")) view_reset = true;
                ImGui::SameLine();
                ImGui::TextDisabled("zoom %.1fx  (wheel to zoom, drag to pan, Home to reset, double-click for the Chronicle)", view_zoom);
            }
            // The view: zoom about the cursor, drag to pan, wrap east-west, clamp at the poles.
            const float W = float(map->width()), H = float(map->height());
            ImVec2 avail = ImGui::GetContentRegionAvail();
            avail.x = std::max(avail.x, 50.0f);
            avail.y = std::max(avail.y, 50.0f);
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("map_view", avail,
                                   ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                                       ImGuiButtonFlags_MouseButtonMiddle);
            const bool map_hovered = ImGui::IsItemHovered();
            const float base_scale = std::min(avail.x / W, avail.y / H);
            if (map_hovered) {
                ImGuiIO& io = ImGui::GetIO();
                const ImVec2 mp = io.MousePos;
                if (io.MouseWheel != 0) {   // zoom about the point under the cursor
                    const float old_scale = base_scale * view_zoom;
                    const float mx = view_x + (mp.x - origin.x) / old_scale, my = view_y + (mp.y - origin.y) / old_scale;
                    view_zoom = std::clamp(view_zoom * std::pow(1.2f, io.MouseWheel), 1.0f, 24.0f);
                    const float ns = base_scale * view_zoom;
                    view_x = mx - (mp.x - origin.x) / ns;
                    view_y = my - (mp.y - origin.y) / ns;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Home)) view_reset = true;
            }
            if (ImGui::IsItemActive()) {   // drag with any mouse button
                const ImVec2 d = ImGui::GetIO().MouseDelta;
                view_x -= d.x / (base_scale * view_zoom);
                view_y -= d.y / (base_scale * view_zoom);
            }
            bool centre = false;
            if (view_reset) {
                view_zoom = 1.0f;
                view_y = 0.0f;
                view_reset = false;
                centre = true;
            }
            if (map_request.cell >= 0) view_zoom = std::max(view_zoom, 4.0f);
            const float scale = base_scale * view_zoom;
            const float vw = avail.x / scale, vh = avail.y / scale;   // visible map pixels
            if (centre) view_x = (W - vw) / 2;   // the whole world in the middle, wrapped copies at the sides
            if (map_request.cell >= 0 && uint32_t(map_request.cell) < world->n) {   // from the chronicle
                float cx, cy;
                map->map_xy(uint32_t(map_request.cell), cx, cy);
                view_x = cx - vw / 2;
                view_y = cy - vh / 2;
                if (map_request.event >= 0) selected_event = map_request.event;
                map_request = {};
            }
            view_x = std::fmod(view_x, W);
            if (view_x < 0) view_x += W;
            if (vh >= H) view_y = (H - vh) / 2;   // the whole height fits: centre it
            else view_y = std::clamp(view_y, 0.0f, H - vh);

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 corner(origin.x + avail.x, origin.y + avail.y);
            dl->PushClipRect(origin, corner, true);
            dl->AddRectFilled(origin, corner, IM_COL32(18, 22, 30, 255));
            // The sharp layer, once the view has held still for a moment.
            const float fbs = ImGui::GetIO().DisplayFramebufferScale.x > 0 ? ImGui::GetIO().DisplayFramebufferScale.x : 1.0f;
            const ViewKey key{view_x, view_y, scale, avail.x, avail.y, fbs};
            if (!(key == seen_key)) {
                seen_key = key;
                seen_since = ImGui::GetTime();
            }
            const bool want_sharp = scale * fbs > 1.6f;   // coarse texels would be stretched visibly
            if (want_sharp && !(sharp_ok && sharp_key == key) && ImGui::GetTime() - seen_since > 0.12) {
                sharp_w = std::max(1, int(avail.x * fbs));
                sharp_h = std::max(1, int(avail.y * fbs));
                const double step = 1.0 / (double(scale) * fbs);
                map->lookup_view(view_x + 0.5 * step, view_y + 0.5 * step, step, sharp_w, sharp_h, sharp_lookup);
                sharp_key = key;
                sharp_ok = true;
                sharp_version = 0;   // recolour below
            }
            // cell_cols holds the colours of drawn_mode/drawn_version, worked out at the top of the frame; a mode
            // picked in the buttons above shows from the next frame, so record what was really drawn.
            if (sharp_ok && sharp_key == key && (sharp_version != drawn_version || sharp_mode != drawn_mode)) {
                MapView::fill(sharp_lookup, cell_cols, sharp_rgba);
                if (drawn_mode == MapMode::Polities)
                    MapView::outline(sharp_lookup, sharp_w, sharp_h, snap->map.owner, sharp_rgba,
                                     std::clamp(int(fbs * scale / 2.0f), 1, 3), false);
                if (!sharp_tex) glGenTextures(1, &sharp_tex);
                glBindTexture(GL_TEXTURE_2D, sharp_tex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sharp_w, sharp_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, sharp_rgba.data());
                sharp_version = drawn_version;
                sharp_mode = drawn_mode;
            }
            const bool sharp_now = want_sharp && sharp_ok && sharp_key == key && sharp_version == drawn_version && sharp_mode == drawn_mode;
            if (sharp_now) {
                dl->AddImage((ImTextureID)(intptr_t)sharp_tex, origin, corner);
            } else {
                const float y0 = std::max(0.0f, view_y), y1 = std::min(H, view_y + vh);
                // Draw the map in pieces split at the date line, so it wraps without relying on texture repeat
                // (the ImGui backend's own sampler clamps).
                float done = 0;
                while (done < vw - 1e-3f) {
                    const float start = std::fmod(view_x + done, W);
                    const float len = std::min(W - start, vw - done);
                    dl->AddImage((ImTextureID)(intptr_t)tex, ImVec2(origin.x + done * scale, origin.y + (y0 - view_y) * scale),
                                 ImVec2(origin.x + (done + len) * scale, origin.y + (y1 - view_y) * scale),
                                 ImVec2(start / W, y0 / H), ImVec2((start + len) / W, y1 / H));
                    done += len;
                }
            }
            // Screen positions of every visible copy of a map point.
            auto screen_xs = [&](float mx, float* out, int max_out) {
                float dx = std::fmod(mx - view_x, W);
                if (dx < -0.5f * W) dx += W;
                if (dx > W) dx -= W;
                int k = 0;
                for (float x = dx - W; x < vw + W && k < max_out; x += W)
                    if (x > -40.0f / scale && x < vw + 40.0f / scale) out[k++] = origin.x + x * scale;
                return k;
            };
            auto sy = [&](float my) { return origin.y + (my - view_y) * scale; };

            hover = -1;
            if (map_hovered) {
                ImVec2 mp = ImGui::GetMousePos();
                float mx = std::fmod(view_x + (mp.x - origin.x) / scale, W), my = view_y + (mp.y - origin.y) / scale;
                if (mx < 0) mx += W;
                if (my >= 0 && my < H) hover = map->cell_at(int(mx), int(my));
                if (sharp_now) {   // what is drawn under the cursor, exactly
                    const int sx = int((mp.x - origin.x) * fbs), syy = int((mp.y - origin.y) * fbs);
                    if (sx >= 0 && syy >= 0 && sx < sharp_w && syy < sharp_h && sharp_lookup[size_t(syy) * sharp_w + sx] >= 0)
                        hover = sharp_lookup[size_t(syy) * sharp_w + sx];
                }
            }
            // Double-click: open what is here in the Chronicle (a settlement if there is one, else its main people).
            if (hover >= 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                EntityRef pick;
                float best = 0;
                if (mode == MapMode::Polities && uint32_t(hover) < snap->map.owner.size() && snap->map.owner[hover])
                    pick = {ET_POLITY, snap->map.owner[hover] - 1};
                for (const Settlement& st : snap->settlements)
                    if (!pick.valid() && st.alive && st.cell == uint32_t(hover) && st.pop > best) {
                        best = st.pop;
                        pick = {ET_SETTLEMENT, uint32_t(&st - snap->settlements.data())};
                    }
                if (!pick.valid())
                    for (const GroupRow& gr : snap->groups)
                        if (gr.cell == uint32_t(hover) && gr.pop > best) {
                            best = gr.pop;
                            pick = {ET_CULTURE, gr.culture};
                        }
                if (pick.valid()) {
                    chronicle.open_entity(pick);
                    ImGui::SetWindowFocus("Chronicle");
                }
            }
            const float line_w = std::clamp(1.5f * scale, 1.0f, 4.0f);
            if (show_rivers) {
                const World& w = *world;
                for (size_t e = 0; e < w.eflg.size(); ++e) {
                    if (!(w.eflg[e] & 2)) continue;
                    uint32_t a = uint32_t(w.edges[2 * e]), b = uint32_t(w.edges[2 * e + 1]);
                    if (snap->map.land[a] < 0.5f || snap->map.land[b] < 0.5f) continue;
                    if (snap->map.ice[a] >= 0.5f || snap->map.ice[b] >= 0.5f) continue;
                    float ax, ay, bx, by;
                    map->map_xy(a, ax, ay);
                    map->map_xy(b, bx, by);
                    if (bx - ax > W / 2) bx -= W;   // the edge crosses the date line
                    if (ax - bx > W / 2) bx += W;
                    float xs[4];
                    const int n = screen_xs(ax, xs, 4);
                    for (int i = 0; i < n; ++i)
                        dl->AddLine(ImVec2(xs[i], sy(ay)), ImVec2(xs[i] + (bx - ax) * scale, sy(by)),
                                    IM_COL32(40, 90, 200, 230), line_w);
                }
            }
            // (On the maps of peoples and tongues, towns would only hide the names.)
            const bool peoples_map = mode == MapMode::Cultures || mode == MapMode::Languages || mode == MapMode::Families;
            if (show_settlements && !peoples_map && mode != MapMode::Trade) {   // (the Trade map draws its markets)
                // In the Polities mode only capitals are drawn, named for their polities.
                std::vector<uint32_t> capital_of;
                if (mode == MapMode::Polities) {
                    capital_of.assign(snap->settlements.size(), 0);
                    for (uint32_t p = 0; p < snap->polities.size(); ++p)
                        if (!(snap->polities[p].flags & PF_ENDED) && snap->polities[p].capital < capital_of.size())
                            capital_of[snap->polities[p].capital] = p + 1;
                }
                for (const Settlement& st : snap->settlements) {
                    if (!st.alive) continue;
                    const uint32_t sid = uint32_t(&st - snap->settlements.data());
                    if (!capital_of.empty() && !capital_of[sid]) continue;
                    float x, y;
                    map->map_xy(st.cell, x, y);
                    float r = std::max(1.5f, 1.2f * std::log10(std::max(st.pop, 10.0f)) - 1.5f) *
                              std::clamp(scale, 0.6f, 3.0f);
                    float xs[4];
                    const int n = screen_xs(x, xs, 4);
                    std::string label;
                    if (!capital_of.empty()) {
                        // (realms are named inside their borders, below)
                    } else if (view_zoom >= 3.0f) {   // names when zoomed in
                        const uint32_t speaker = st.culture < snap->culture_list.size() ? snap->culture_list[st.culture].language : 0xFFFFFFFFu;
                        label = names.settlement(uint32_t(&st - snap->settlements.data()), speaker);
                    }
                    for (int i = 0; i < n; ++i) {
                        ImVec2 p(xs[i], sy(y));
                        dl->AddCircleFilled(p, r + 1.0f, IM_COL32(0, 0, 0, 200));
                        dl->AddCircleFilled(p, r, IM_COL32(255, 245, 220, 255));
                        if (!label.empty()) {
                            dl->AddText(ImVec2(p.x + r + 4, p.y - 7), IM_COL32(0, 0, 0, 220), label.c_str());
                            dl->AddText(ImVec2(p.x + r + 3, p.y - 8), IM_COL32(255, 250, 235, 255), label.c_str());
                        }
                    }
                }
            }
            if (mode == MapMode::Polities || peoples_map) {
                // Each realm's (or people's, or tongue's) name, as large as fits inside its land (worked out once per
                // snapshot and map mode).
                ImFont* font = ImGui::GetFont();
                if (label_version != snap->version || label_w != W || label_mode != mode) {
                    label_version = snap->version;
                    label_w = W;
                    label_mode = mode;
                    // What each cell belongs to (id + 1; 0 = nothing), and how to name it.
                    const World& wd0 = *world;
                    std::vector<uint32_t> idc(wd0.n, 0);
                    size_t count = 0;
                    auto pick = [&](const std::vector<uint32_t>& v) {
                        for (uint32_t c = 0; c < wd0.n && c < v.size(); ++c)
                            if (v[c] != 0xFFFFFFFFu) {
                                idc[c] = v[c] + 1;
                                count = std::max<size_t>(count, v[c] + 1);
                            }
                    };
                    if (mode == MapMode::Polities) {
                        for (uint32_t c = 0; c < wd0.n && c < snap->map.owner.size(); ++c) idc[c] = snap->map.owner[c];
                        count = snap->polities.size();
                    } else if (mode == MapMode::Cultures) {
                        pick(snap->map.top_culture);
                    } else if (mode == MapMode::Languages) {
                        pick(snap->map.top_language);
                    } else {
                        pick(snap->map.top_family);
                    }
                    auto name_of = [&](uint32_t id) -> std::string {
                        if (mode == MapMode::Polities) return names.polity_short(id);
                        if (mode == MapMode::Cultures) return names.culture(id);
                        if (mode == MapMode::Languages) return names.language(id);
                        return names.family(id);
                    };
                    labels.clear();
                    const World& wd = *world;
                    const float spacing = W / 360.0f * std::sqrt(41252.96f / float(wd.n)) * 1.05f;   // cell spacing in map px
                    const float rowh = spacing;
                    struct Pt { int row; float x; };
                    std::vector<std::vector<Pt>> by(count);
                    for (uint32_t c = 0; c < wd.n; ++c) {
                        const uint32_t o = idc[c];
                        if (!o || o - 1 >= by.size()) continue;
                        float x, y;
                        map->map_xy(c, x, y);
                        by[o - 1].push_back({int(std::floor(y / rowh)), x});
                    }
                    for (uint32_t p = 0; p < by.size(); ++p) {
                        auto& pts = by[p];
                        if (pts.size() < 3 || (mode == MapMode::Polities && (snap->polities[p].flags & PF_ENDED))) continue;
                        std::sort(pts.begin(), pts.end(), [](const Pt& a, const Pt& b) { return a.row < b.row || (a.row == b.row && a.x < b.x); });
                        // Runs of cells along each row: [start, end] in map px.
                        std::map<int, std::vector<std::pair<float, float>>> runs;
                        for (size_t i = 0; i < pts.size();) {
                            const int row = pts[i].row;
                            const float lat = 90.0f - (float(row) + 0.5f) * rowh / H * 180.0f;
                            const float sx = spacing / std::max(0.2f, std::cos(lat * 3.14159265f / 180.0f));
                            float a = pts[i].x, b = pts[i].x;
                            size_t j = i + 1;
                            for (; j < pts.size() && pts[j].row == row; ++j) {
                                if (pts[j].x - b > 1.7f * sx) {
                                    runs[row].push_back({a - 0.5f * sx, b + 0.5f * sx});
                                    a = pts[j].x;
                                }
                                b = pts[j].x;
                            }
                            runs[row].push_back({a - 0.5f * sx, b + 0.5f * sx});
                            i = j;
                        }
                        const std::string name = name_of(p);
                        const ImVec2 unit = font->CalcTextSizeA(100.0f, FLT_MAX, 0.0f, name.c_str());
                        if (unit.x <= 0) continue;
                        float best = 0, bx = 0, byy = 0;
                        for (const auto& [row, list] : runs)
                            for (const auto& run : list) {
                                float a = run.first, b = run.second;
                                for (int m = 0; m <= 8; ++m) {
                                    if (m > 0) {   // grow one row up and one down, keeping to the realm
                                        bool ok = true;
                                        for (int r2 : {row - m, row + m}) {
                                            auto it = runs.find(r2);
                                            float ba = 0, bb = 0, bo = 0;
                                            if (it != runs.end())
                                                for (const auto& q : it->second) {
                                                    const float o = std::min(b, q.second) - std::max(a, q.first);
                                                    if (o > bo) { bo = o; ba = std::max(a, q.first); bb = std::min(b, q.second); }
                                                }
                                            if (bo <= 0) { ok = false; break; }
                                            a = ba;
                                            b = bb;
                                        }
                                        if (!ok) break;
                                    }
                                    const float size = 0.9f * std::min((b - a) / unit.x, float(2 * m + 1) * rowh / unit.y) * 100.0f;
                                    if (size > best) {
                                        best = size;
                                        bx = 0.5f * (a + b);
                                        byy = (float(row) + 0.5f) * rowh;
                                    }
                                }
                            }
                        if (best > 0) labels.push_back({bx, byy, best, name});
                    }
                }
                for (const RealmLabel& L : labels) {
                    const float size = std::min(L.size * scale, 72.0f);
                    if (size < 9.0f) continue;
                    const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, L.text.c_str());
                    float xs[4];
                    const int nx = screen_xs(L.x, xs, 4);
                    for (int i = 0; i < nx; ++i) {
                        const ImVec2 at(xs[i] - ts.x / 2, sy(L.y) - ts.y / 2);
                        dl->AddText(font, size, ImVec2(at.x + 1, at.y + 1), IM_COL32(0, 0, 0, 200), L.text.c_str());
                        dl->AddText(font, size, at, IM_COL32(255, 250, 235, 235), L.text.c_str());
                    }
                }
            }
            if (mode == MapMode::Trade && !snap->trade_links.empty()) {
                // The year's trade: each route between neighbouring markets, as thick as what it carries (log scale)
                // and coloured by its main good; the busiest markets as dots.
                std::vector<float> through(snap->settlements.size(), 0.0f);
                // Only the busier routes (a tenth of what the 90th-percentile route carries, or more), the houses' last.
                float floor_flow = 20.0f;
                {
                    std::vector<float> f;
                    for (const TradeLink& l : snap->trade_links) f.push_back(l.flow);
                    if (!f.empty()) {
                        std::nth_element(f.begin(), f.begin() + std::ptrdiff_t(f.size() * 9 / 10), f.end());
                        floor_flow = std::max(floor_flow, 0.1f * f[f.size() * 9 / 10]);
                    }
                }
                std::vector<const TradeLink*> order;
                for (const TradeLink& l : snap->trade_links)
                    if (!l.house) order.push_back(&l);
                for (const TradeLink& l : snap->trade_links)
                    if (l.house) order.push_back(&l);
                for (const TradeLink* lp : order) {
                    const TradeLink& l = *lp;
                    if (l.flow < floor_flow || l.a >= snap->settlements.size() || l.b >= snap->settlements.size()) continue;
                    through[l.a] += l.flow;
                    through[l.b] += l.flow;
                    int top = 0;
                    for (int g = 1; g < kGoods; ++g)
                        if (l.by_good[g] > l.by_good[top]) top = g;
                    float r, gg, b;
                    good_colour(top, r, gg, b);
                    if (l.house) { r = 0.9f; gg = 0.1f; b = 0.25f; }   // a merchant house's own route: crimson
                    const float thick = std::clamp(0.6f * std::log10(l.flow) - 0.4f, 0.6f, 5.0f) * std::clamp(scale, 0.7f, 2.0f);
                    float ax, ay, bx, by;
                    map->map_xy(snap->settlements[l.a].cell, ax, ay);
                    map->map_xy(snap->settlements[l.b].cell, bx, by);
                    if (bx - ax > W / 2) bx -= W;
                    if (ax - bx > W / 2) bx += W;
                    float xs[4];
                    const int nx = screen_xs(ax, xs, 4);
                    for (int i = 0; i < nx; ++i) {
                        const ImVec2 p0(xs[i], sy(ay)), p1(xs[i] + (bx - ax) * scale, sy(by));
                        dl->AddLine(p0, p1, IM_COL32(0, 0, 0, 160), thick + 1.5f);
                        dl->AddLine(p0, p1, IM_COL32(int(r * 255), int(gg * 255), int(b * 255), 235), thick);
                    }
                }
                for (size_t s = 0; s < through.size(); ++s) {
                    if (through[s] < 500.0f) continue;
                    float x, y;
                    map->map_xy(snap->settlements[s].cell, x, y);
                    const float rr = std::clamp(0.8f * std::log10(through[s]) - 1.0f, 1.5f, 6.0f) * std::clamp(scale, 0.7f, 2.0f);
                    float xs[4];
                    const int nx = screen_xs(x, xs, 4);
                    for (int i = 0; i < nx; ++i) {
                        dl->AddCircleFilled(ImVec2(xs[i], sy(y)), rr + 1.0f, IM_COL32(0, 0, 0, 200));
                        dl->AddCircleFilled(ImVec2(xs[i], sy(y)), rr, IM_COL32(255, 245, 220, 255));
                    }
                }
            }
            if (show_armies) {
                // Armies where they stand today, the attackers' road so far this year, and fights of the last month.
                const int32_t yr_now = int32_t(snap->map.year);
                const int today = int(snap->map.day);
                const float zs = std::clamp(scale, 0.7f, 2.5f);
                const ImVec2 mouse = ImGui::GetMousePos();
                std::string tip;
                float tip_d = 11.0f * zs;
                auto rcol = [&](uint32_t p, int a) {
                    float r, g, b;
                    realm_colour(p, r, g, b);
                    return IM_COL32(int(r * 255), int(g * 255), int(b * 255), a);
                };
                auto men_text = [](float m) {
                    char buf[32];
                    if (m >= 9500) std::snprintf(buf, sizeof buf, "%.0fk", m / 1000);
                    else if (m >= 1000) std::snprintf(buf, sizeof buf, "%.1fk", m / 1000);
                    else std::snprintf(buf, sizeof buf, "%.0f", m);
                    return std::string(buf);
                };
                // Battles and sieges in the last 30 days: crossed swords, a burning town when one fell.
                for (size_t i = snap->chron->events.size(); i-- > 0;) {
                    const Event& e = snap->chron->events[i];
                    if (e.year < yr_now - 1) break;
                    if (e.type != EV_BATTLE && e.type != EV_SIEGE) continue;
                    const int ago = (yr_now - int(e.year)) * 365 + today - int(e.day);
                    if (ago < 0 || ago > 30 || e.cell >= world->n) continue;
                    const int alpha = 255 - ago * 5;
                    float x, y;
                    map->map_xy(e.cell, x, y);
                    float xs[4];
                    const int n = screen_xs(x, xs, 4);
                    const float r = 6.0f * zs;
                    const bool fell = e.type == EV_SIEGE && (e.flags & 1);
                    for (int k = 0; k < n; ++k) {
                        const ImVec2 c(xs[k], sy(y));
                        if (e.type == EV_SIEGE) {
                            dl->AddCircleFilled(c, r + 2, IM_COL32(0, 0, 0, alpha * 3 / 4));
                            dl->AddCircleFilled(c, r, fell ? IM_COL32(255, 110, 20, alpha) : IM_COL32(150, 150, 150, alpha));
                        }
                        for (float sgn : {-1.0f, 1.0f}) {
                            dl->AddLine(ImVec2(c.x - r * sgn, c.y - r), ImVec2(c.x + r * sgn, c.y + r), IM_COL32(0, 0, 0, alpha), 4.0f);
                            dl->AddLine(ImVec2(c.x - r * sgn, c.y - r), ImVec2(c.x + r * sgn, c.y + r), IM_COL32(230, 40, 30, alpha), 2.0f);
                        }
                        const float d = std::hypot(mouse.x - c.x, mouse.y - c.y);
                        if (map_hovered && d < tip_d) {
                            tip_d = d;
                            tip = describe_event(e, *world, &names) + (ago == 0 ? "  (today)" : "  (" + std::to_string(ago) + " days ago)");
                        }
                    }
                }
                // Each army's latest step on or before today.
                std::map<uint64_t, size_t> latest;
                std::map<uint32_t, std::vector<uint32_t>> road;   // attackers' cells so far this year
                std::map<uint32_t, int> siege_months;
                for (size_t i = 0; i < snap->army_steps.size(); ++i) {
                    const ArmyStep& a = snap->army_steps[i];
                    if (a.day > today || a.war >= snap->wars.size()) continue;
                    const uint64_t key = uint64_t(a.war) * 2 + a.side;
                    auto it = latest.find(key);
                    if (it == latest.end() || snap->army_steps[it->second].day <= a.day) latest[key] = i;
                    if (a.side == 0 && a.doing != AD_DISBANDED) {
                        auto& v = road[a.war];
                        if (v.empty() || v.back() != a.cell) v.push_back(a.cell);
                        if (a.doing == AD_SIEGE) ++siege_months[a.war];
                    }
                }
                for (const auto& [war, cells] : road) {
                    const War& Wr = snap->wars[war];
                    if (cells.size() < 2) continue;
                    auto lit = latest.find(uint64_t(war) * 2);
                    if (lit == latest.end() || snap->army_steps[lit->second].doing == AD_DISBANDED) continue;
                    float ax, ay;
                    map->map_xy(cells[0], ax, ay);
                    for (size_t k = 1; k < cells.size(); ++k) {
                        float bx, by;
                        map->map_xy(cells[k], bx, by);
                        if (bx - ax > W / 2) bx -= W;
                        if (ax - bx > W / 2) bx += W;
                        float xs[4];
                        const int n = screen_xs(ax, xs, 4);
                        for (int q = 0; q < n; ++q) {
                            const ImVec2 a0(xs[q], sy(ay)), b0(xs[q] + (bx - ax) * scale, sy(by));
                            dl->AddLine(a0, b0, IM_COL32(0, 0, 0, 170), 4.0f);
                            dl->AddLine(a0, b0, rcol(Wr.side[0], 230), 2.0f);
                        }
                        ax = bx;
                        ay = by;
                    }
                }
                for (const auto& [key, idx] : latest) {
                    const ArmyStep& a = snap->army_steps[idx];
                    if (a.doing == AD_DISBANDED || a.men < 1) continue;
                    const War& Wr = snap->wars[a.war];
                    const uint32_t own = Wr.side[a.side], foe = Wr.side[1 - a.side];
                    if (own >= snap->polities.size() || foe >= snap->polities.size()) continue;
                    float x, y;
                    map->map_xy(a.cell, x, y);
                    float xs[4];
                    const int n = screen_xs(x, xs, 4);
                    const float h = 5.0f * zs;
                    float off = 0.0f;   // two armies at one place stand side by side
                    {
                        auto o = latest.find(uint64_t(a.war) * 2 + (1 - a.side));
                        if (o != latest.end() && snap->army_steps[o->second].cell == a.cell &&
                            snap->army_steps[o->second].doing != AD_DISBANDED)
                            off = (a.side == 0 ? -1.2f : 1.2f) * h;
                    }
                    for (int k = 0; k < n; ++k) {
                        const ImVec2 c(xs[k] + off, sy(y));
                        if (a.doing == AD_SIEGE) {   // a ring round the besieged town
                            const ImVec2 t(xs[k], sy(y));
                            dl->AddCircle(t, 2.8f * h, IM_COL32(0, 0, 0, 230), 0, 4.5f);
                            dl->AddCircle(t, 2.8f * h, rcol(own, 255), 0, 2.5f);
                        }
                        if (a.doing == AD_CAMP) {   // a tent: in winter quarters
                            dl->AddTriangleFilled(ImVec2(c.x, c.y - 1.3f * h - 1), ImVec2(c.x - 1.3f * h - 1, c.y + h + 1),
                                                  ImVec2(c.x + 1.3f * h + 1, c.y + h + 1), IM_COL32(0, 0, 0, 230));
                            dl->AddTriangleFilled(ImVec2(c.x, c.y - 1.3f * h), ImVec2(c.x - 1.3f * h, c.y + h),
                                                  ImVec2(c.x + 1.3f * h, c.y + h), rcol(own, 255));
                        } else {                    // a banner
                            dl->AddRectFilled(ImVec2(c.x - h - 1, c.y - h - 1), ImVec2(c.x + h + 1, c.y + h + 1), IM_COL32(0, 0, 0, 230));
                            dl->AddRectFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), rcol(own, 255));
                            if (a.side == 1)        // defenders: a bar across
                                dl->AddRectFilled(ImVec2(c.x - h, c.y - 0.25f * h), ImVec2(c.x + h, c.y + 0.25f * h), IM_COL32(0, 0, 0, 200));
                        }
                        if (scale >= 1.5f) {
                            const std::string t = men_text(a.men);
                            dl->AddText(ImVec2(c.x + h + 3, c.y - 7), IM_COL32(0, 0, 0, 230), t.c_str());
                            dl->AddText(ImVec2(c.x + h + 2, c.y - 8), IM_COL32(255, 250, 235, 255), t.c_str());
                        }
                        const float d = std::hypot(mouse.x - c.x, mouse.y - c.y);
                        if (map_hovered && d < tip_d) {
                            tip_d = d;
                            const int32_t ny = yr_now;
                            std::string t = "Army of " + names.polity_short(own, ny);
                            if (Wr.commander[a.side] && Wr.commander[a.side] - 1 < snap->figures.size())
                                t += ", led by " + names.figure(Wr.commander[a.side] - 1, ny);
                            t += "\n" + std::to_string(int(a.men)) + " men, ";
                            const std::string them = names.polity_short(foe, ny);
                            switch (a.doing) {
                                case AD_MARCHING: t += "marching on " + them; break;
                                case AD_CAMP: t += "in winter quarters, at war with " + them; break;
                                case AD_SIEGE: {
                                    const int m = siege_months[a.war];
                                    t += "besieging the capital of " + them + " (" + std::to_string(m) + (m == 1 ? " month)" : " months)");
                                    break;
                                }
                                case AD_GARRISON: t += "holding the capital against " + them; break;
                                case AD_PILLAGE: t += "pillaging the land of " + them; break;
                                default: t += "in the field against " + them; break;
                            }
                            tip = t;
                        }
                    }
                }
                if (!tip.empty()) ImGui::SetTooltip("%s", tip.c_str());
            }
            if (selected_event >= 0 && size_t(selected_event) < snap->chron->events.size()) {
                const Event& e = snap->chron->events[size_t(selected_event)];
                auto mark = [&](uint32_t c, ImU32 colr) {
                    if (c >= world->n) return;
                    float x, y;
                    map->map_xy(c, x, y);
                    float xs[4];
                    const int n = screen_xs(x, xs, 4);
                    for (int i = 0; i < n; ++i) {
                        dl->AddCircle(ImVec2(xs[i], sy(y)), 9.0f, IM_COL32(0, 0, 0, 255), 0, 4.0f);
                        dl->AddCircle(ImVec2(xs[i], sy(y)), 9.0f, colr, 0, 2.0f);
                    }
                };
                mark(e.cell, IM_COL32(255, 230, 60, 255));
                if (e.type == EV_MIGRATION) {
                    float ax, ay, bx, by;
                    map->map_xy(e.cell, ax, ay);
                    map->map_xy(e.cell2, bx, by);
                    if (bx - ax > W / 2) bx -= W;
                    if (ax - bx > W / 2) bx += W;
                    float xs[4];
                    const int n = screen_xs(ax, xs, 4);
                    for (int i = 0; i < n; ++i)
                        dl->AddLine(ImVec2(xs[i], sy(ay)), ImVec2(xs[i] + (bx - ax) * scale, sy(by)),
                                    IM_COL32(255, 230, 60, 255), 2.0f);
                    mark(e.cell2, IM_COL32(255, 120, 60, 255));
                }
            }
            // Legend: what this map mode's colours mean, in the bottom-left corner.
            if (show_legend) {
                const Legend L = map_legend(mode, snap->map, *world, &names);
                const float pad = 8.0f, line = ImGui::GetTextLineHeightWithSpacing(), sq = ImGui::GetTextLineHeight() - 2;
                float wdt = ImGui::CalcTextSize(L.title.c_str()).x;
                const float bar_w = 240.0f, bar_h = 12.0f;
                if (!L.gradient.empty()) wdt = std::max(wdt, bar_w);
                for (const auto& e : L.swatches) wdt = std::max(wdt, sq + 6 + ImGui::CalcTextSize(e.label.c_str()).x);
                if (!L.note.empty()) wdt = std::max(wdt, ImGui::CalcTextSize(L.note.c_str()).x);
                float hgt = line;
                if (!L.gradient.empty()) hgt += bar_h + 4 + line;
                hgt += line * float(L.swatches.size());
                if (!L.note.empty()) hgt += line;
                ImVec2 p0(origin.x + 10, corner.y - 10 - hgt - 2 * pad);
                ImVec2 p1(p0.x + wdt + 2 * pad, corner.y - 10);
                if (p0.y > origin.y && p1.x < corner.x) {
                    dl->AddRectFilled(p0, p1, IM_COL32(15, 18, 24, 215), 4.0f);
                    float y = p0.y + pad, x = p0.x + pad;
                    auto col = [](const LegendEntry& e) {
                        return IM_COL32(int(e.r * 255), int(e.g * 255), int(e.b * 255), 255);
                    };
                    dl->AddText(ImVec2(x, y), IM_COL32(235, 235, 235, 255), L.title.c_str());
                    y += line;
                    if (!L.gradient.empty()) {
                        const int n = int(L.gradient.size());
                        for (int i = 0; i + 1 < n; ++i) {
                            const float a = x + bar_w * i / (n - 1), b = x + bar_w * (i + 1) / (n - 1);
                            const ImU32 ca = col(L.gradient[size_t(i)]), cb = col(L.gradient[size_t(i + 1)]);
                            dl->AddRectFilledMultiColor(ImVec2(a, y), ImVec2(b, y + bar_h), ca, cb, cb, ca);
                        }
                        dl->AddRect(ImVec2(x, y), ImVec2(x + bar_w, y + bar_h), IM_COL32(0, 0, 0, 160));
                        y += bar_h + 4;
                        for (int i = 0; i < n; ++i) {
                            const char* l = L.gradient[size_t(i)].label.c_str();
                            const float tw = ImGui::CalcTextSize(l).x;
                            float tx = x + bar_w * i / std::max(1, n - 1) - tw / 2;
                            tx = std::clamp(tx, x, x + bar_w - tw);
                            dl->AddText(ImVec2(tx, y), IM_COL32(210, 210, 210, 255), l);
                        }
                        y += line;
                    }
                    for (const auto& e : L.swatches) {
                        dl->AddRectFilled(ImVec2(x, y + 1), ImVec2(x + sq, y + 1 + sq), col(e));
                        dl->AddRect(ImVec2(x, y + 1), ImVec2(x + sq, y + 1 + sq), IM_COL32(0, 0, 0, 160));
                        dl->AddText(ImVec2(x + sq + 6, y), IM_COL32(220, 220, 220, 255), e.label.c_str());
                        y += line;
                    }
                    if (!L.note.empty()) dl->AddText(ImVec2(x, y), IM_COL32(170, 170, 170, 255), L.note.c_str());
                }
            }
            dl->PopClipRect();
            ImGui::End();

            // --- Time
            ImGui::Begin("Time");
            ImGui::Text("%s", format_date(snap->map.year, snap->map.day).c_str());
            ImGui::SameLine(200);
            bool playing = runner->playing;
            if (ImGui::Button(playing ? "Pause" : "Play")) runner->playing = !playing;
            ImGui::SameLine();
            if (ImGui::Button("+1 day")) runner->step_days += 1;
            ImGui::SameLine();
            if (ImGui::Button("+1 month")) runner->step_days += 30;
            ImGui::SameLine();
            if (ImGui::Button("+1 year")) runner->step_days += kDaysPerYear;
            ImGui::SameLine();
            if (ImGui::Button("+100 years")) runner->step_days += 100 * kDaysPerYear;
            ImGui::SameLine();
            // Speed from a day a second to 2,000 years a second.
            float yps = runner->years_per_second;
            char speed[48];
            if (yps * kDaysPerYear < 60.0f) std::snprintf(speed, sizeof speed, "%.0f days / second", yps * kDaysPerYear);
            else if (yps < 1.0f) std::snprintf(speed, sizeof speed, "%.1f months / second", yps * 12.0f);
            else std::snprintf(speed, sizeof speed, "%.0f years / second", yps);
            ImGui::SetNextItemWidth(260);
            if (ImGui::SliderFloat("##speed", &yps, 1.0f / kDaysPerYear, 2000.0f, speed, ImGuiSliderFlags_Logarithmic))
                runner->years_per_second = yps;
            ImGui::Text("Sea level %+.1f m    simulation speed when running %.0f years/s    state hash %016llx",
                        snap->map.sea_level,
                        snap->years_per_second, (unsigned long long)snap->hash);
            ImGui::SetNextItemWidth(260);
            ImGui::InputText("##save", save_path, sizeof save_path);
            ImGui::SameLine();
            if (ImGui::Button("Save")) runner->request_save(save_path);
            ImGui::SameLine();
            if (ImGui::Button("Load")) runner->request_load(save_path);
            ImGui::SameLine();
            ImGui::TextUnformatted(runner->message().c_str());
            ImGui::End();

            // --- Profiler
            ImGui::Begin("Profiler");
            if (ImGui::BeginTable("systems", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
                ImGui::TableSetupColumn("System");
                ImGui::TableSetupColumn("Runs");
                ImGui::TableSetupColumn("Avg ms");
                ImGui::TableSetupColumn("Last ms");
                ImGui::TableHeadersRow();
                for (auto& s : snap->systems) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(s.name.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%llu", (unsigned long long)s.runs);
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", s.runs ? s.total_ms / s.runs : 0.0);
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", s.last_ms);
                }
                ImGui::EndTable();
            }
            ImGui::Text("Frame %.1f ms (%.0f fps)", 1000.0f / io.Framerate, io.Framerate);
            ImGui::End();

            // --- Inspector
            ImGui::Begin("Inspector");
            if (hover >= 0) {
                const World& w = *world;
                uint32_t c = uint32_t(hover);
                ImGui::Text("Cell %u   %.2f, %.2f", c, w.lat[c], w.lon[c]);
                ImGui::Separator();
                // Mercenary companies camped here, between contracts.
                for (const Company& co : snap->companies) {
                    if (co.cell != c || co.employer || co.org >= snap->orgs.size() || snap->orgs[co.org].ended != kAlive) continue;
                    const Organization& og = snap->orgs[co.org];
                    std::string nm = names.organization(co.org);
                    if (!nm.empty()) nm[0] = char(std::toupper(static_cast<unsigned char>(nm[0])));
                    ImGui::TextWrapped("%s camps here: %.0f men under %s, without work for %u years (chest %.0f)", nm.c_str(), co.men,
                                       og.leader ? names.figure(og.leader - 1).c_str() : "no captain", unsigned(co.idle), og.wealth);
                }
                // On the Trade map: the market this land trades through.
                if (mode == MapMode::Trade && c < snap->cell_market.size() && snap->cell_market[c] >= 0) {
                    const uint32_t m = uint32_t(snap->cell_market[c]);
                    const uint32_t mc = m < snap->settlements.size() ? snap->settlements[m].cell : 0;
                    const uint32_t realm = mc < snap->map.owner.size() ? snap->map.owner[mc] : 0;
                    ImGui::Text("Market: %s%s%s", names.settlement(m).c_str(), realm ? ", in " : "", realm ? names.polity(realm - 1).c_str() : "");
                    if (m < snap->market_through.size()) ImGui::Text("Trade through it last year: %.0f", snap->market_through[m]);
                    if (realm && realm - 1 < snap->toll_income.size()) ImGui::Text("Its realm's tolls last year: %.0f", snap->toll_income[realm - 1]);
                    if (ImGui::BeginTable("market", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
                        ImGui::TableSetupColumn("Good");
                        ImGui::TableSetupColumn("Held");
                        ImGui::TableHeadersRow();
                        for (int g = 0; g < kGoods; ++g) {
                            const size_t k = size_t(m) * kGoods + size_t(g);
                            const float held = k < snap->market_stock.size() ? snap->market_stock[k] : 0.0f;
                            if (held < 0.05f) continue;
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            ImGui::TextUnformatted(good_name(g));
                            ImGui::TableNextColumn();
                            ImGui::Text("%.1f", held);
                        }
                        ImGui::EndTable();
                    }
                    for (uint32_t o = 0; o < snap->orgs.size(); ++o) {
                        const Organization& og = snap->orgs[o];
                        if (og.kind == OK_MERCHANTS && og.ended == kAlive && og.hq == m + 1) {
                            int np = 0;
                            for (const TradePost& tp : snap->trade_posts) np += tp.org == o;
                            ImGui::Text("Home of %s (wealth %.0f, %d posts)", names.organization(o).c_str(), og.wealth, np);
                        }
                    }
                    for (const TradePost& tp : snap->trade_posts)
                        if (tp.settlement == m && tp.org < snap->orgs.size())
                            ImGui::Text("Post of %s, since %s", names.organization(tp.org).c_str(), format_year(tp.founded).c_str());
                    ImGui::Separator();
                }
                ImGui::Text("Land fraction  %.2f", snap->map.land[c]);
                ImGui::Text("Ice            %.2f", snap->map.ice[c]);
                ImGui::Text("Elevation      %d m (ruggedness %u m)", w.elev[c], w.rugg[c]);
                ImGui::Text("Temperature    %.1f C", snap->map.temp[c]);
                ImGui::Text("Precipitation  %.0f mm", snap->map.precip[c]);
                ImGui::Text("Soil           class %u, fertility %u", w.soil[2 * c], w.soil[2 * c + 1]);
                ImGui::Text("Catchment      %.0f km2 (order %u)", w.upar[c], w.rord[c]);
                ImGui::Text("Region         %d (macro %d)", w.rgid[c], w.rgid[c] >= 0 ? w.rgmr[w.rgid[c]] : -1);
                uint32_t f = w.cflg[c];
                ImGui::Text("Flags         %s%s%s%s%s", f & 1 ? " fault" : "", f & 2 ? " volcano" : "",
                            f & 4 ? " river-shift" : "", f & 8 ? " inland" : "", f & 96 ? " crossing" : "");
                int species = 0;
                for (uint64_t m = w.spcm[c]; m; m &= m - 1) ++species;
                ImGui::Text("Wild species   %d", species);
                ImGui::Separator();
                float people = c < snap->map.pop.size() ? snap->map.pop[c] : 0.0f;
                float food = c < snap->map.capacity.size() ? snap->map.capacity[c] : 0.0f;
                ImGui::Text("People         %.0f (wild food alone could feed %.0f)", people, food);
                if (ImGui::BeginTable("groups", 9, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
                    ImGui::TableSetupColumn("Culture");
                    ImGui::TableSetupColumn("Speaks");
                    ImGui::TableSetupColumn("Way of life");
                    ImGui::TableSetupColumn("People");
                    ImGui::TableSetupColumn("Stores");
                    ImGui::TableSetupColumn("Stress");
                    ImGui::TableSetupColumn("Status");
                    ImGui::TableSetupColumn("Tribe");
                    ImGui::TableSetupColumn("Faith");
                    ImGui::TableHeadersRow();
                    for (const GroupRow& gr : snap->groups) {
                        if (gr.cell != c) continue;
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(names.culture(gr.culture).c_str());
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(names.language(gr.language).c_str());
                        ImGui::TableNextColumn();
                        if (gr.staple >= 0) ImGui::Text("%s (%s)", livelihood_name(gr.livelihood), species_name(w, uint32_t(gr.staple)));
                        else ImGui::TextUnformatted(livelihood_name(gr.livelihood));
                        ImGui::TableNextColumn(); ImGui::Text("%.0f", gr.pop);
                        ImGui::TableNextColumn(); ImGui::Text("%.0f d", gr.pop > 0 ? 365.0f * gr.stores / gr.pop : 0.0f);
                        ImGui::TableNextColumn(); ImGui::Text("%.2f", gr.stress);
                        ImGui::TableNextColumn(); ImGui::TextUnformatted(gr.bond ? "enslaved" : "free");
                        ImGui::TableNextColumn();
                        if (gr.tribe && gr.tribe - 1 < snap->tribes.size()) ImGui::TextUnformatted(names.organization(snap->tribes[gr.tribe - 1].org).c_str());
                        else ImGui::TextUnformatted("-");
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(gr.faith < snap->religions.size() ? names.faith(gr.faith).c_str() : "?");
                    }
                    ImGui::EndTable();
                }
                {   // The faiths here, and what the founded ones teach.
                    std::vector<std::pair<uint32_t, float>> fs;
                    float all = 0;
                    for (const GroupRow& gr : snap->groups) {
                        if (gr.cell != c) continue;
                        all += gr.pop;
                        size_t k = 0;
                        while (k < fs.size() && fs[k].first != gr.faith) ++k;
                        if (k == fs.size()) fs.push_back({gr.faith, 0.0f});
                        fs[k].second += gr.pop;
                    }
                    std::sort(fs.begin(), fs.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
                    if (fs.size() > 1) {
                        std::string line;
                        for (const auto& [f, pp] : fs)
                            line += (line.empty() ? "" : ", ") + names.faith(f) + " " + std::to_string(int(std::lround(100.0f * pp / std::max(all, 1.0f)))) + "%";
                        ImGui::TextWrapped("Faiths here: %s", line.c_str());
                    }
                    for (const auto& [f, pp] : fs) {
                        if (f >= snap->religions.size() || !(snap->religions[f].flags & RF_FOUNDED)) continue;
                        const Religion& rl = snap->religions[f];
                        const std::string lin = names.lineage(f);
                        ImGui::TextWrapped("%s (\"%s\")%s%s: founded %s by %s; teaches %s; %.0f followers among %u peoples", names.faith(f).c_str(),
                                           names.faith_meaning(f).c_str(), lin.empty() ? "" : ", ", lin.c_str(), format_year(rl.founded).c_str(),
                                           rl.founder ? names.figure(rl.founder - 1).c_str() : "a prophet", names.creed(f, 4).c_str(), rl.followers,
                                           rl.cultures);
                    }
                }
                uint64_t known = 0;
                for (const GroupRow& gr : snap->groups)
                    if (gr.cell == c) known |= gr.known;
                std::string ks;
                for (uint64_t m = known; m; m &= m - 1) {
                    if (!ks.empty()) ks += ", ";
                    ks += species_name(w, uint32_t(std::countr_zero(m)));
                }
                ImGui::TextWrapped("Known here: %s", ks.empty() ? "nothing domesticated" : ks.c_str());
                {   // Crafts and skills: what the people here know.
                    uint64_t tm = 0;
                    for (const GroupRow& gr : snap->groups)
                        if (gr.cell == c) tm |= gr.tech;
                    std::string ts;
                    for (uint64_t m = tm; m; m &= m - 1) {
                        const int slot = std::countr_zero(m);
                        if (slot >= techs().common_count()) break;
                        if (!ts.empty()) ts += ", ";
                        ts += techs()[size_t(techs().common(slot))].name;
                    }
                    ImGui::TextWrapped("Skills here: %s", ts.empty() ? "nothing beyond the basics" : ts.c_str());
                }
                {   // Disease: raging here, endemic here, the last great dying.
                    auto names_of = [&](uint64_t m) {
                        std::string out;
                        for (int b = 0; b < 64; ++b)
                            if ((m >> b & 1) && size_t(b) < snap->disease_slot.size() && snap->disease_slot[size_t(b)])
                            {
                                const Disease& d = snap->diseases[snap->disease_slot[size_t(b)] - 1];
                                bool twin = false;   // (another living disease of the same name: tell them apart by their birth)
                                for (const Disease& o : snap->diseases) twin = twin || (&o != &d && !o.gone && o.name == d.name);
                                out += (out.empty() ? "" : ", ") + disease_name(d.name) + (twin ? " (of " + format_year(d.emerged) + ")" : "");
                            }
                        return out;
                    };
                    const uint64_t en = c < snap->map.endemic.size() ? snap->map.endemic[c] : 0;
                    const uint64_t rg = (c < snap->map.raging.size() ? snap->map.raging[c] : 0) & ~en;
                    if (rg) ImGui::TextWrapped("Raging here this year: %s", names_of(rg).c_str());
                    if (en) ImGui::TextWrapped("Endemic here, diseases of childhood: %s", names_of(en).c_str());
                    if (c < snap->cell_fields.size() && snap->cell_fields[c] >= 0.01f) {
                        const float fl = snap->cell_fields[c];
                        ImGui::Text("Fields: %s (%.0f%% worked up)", fl < 0.2f ? "newly cleared" : fl < 0.5f ? "being improved" : fl < 0.8f ? "long worked" : "intensively worked", 100.0f * fl);
                    }
                    if (c < snap->cell_church.size() && snap->cell_church[c] >= 0.01f && snap->cell_church_faith[c] &&
                        snap->cell_church_faith[c] - 1 < snap->religions.size())
                        ImGui::Text("%.0f%% of this land belongs to the temples of %s", 100.0f * snap->cell_church[c],
                                    names.faith(snap->cell_church_faith[c] - 1).c_str());
                    const int32_t sy = c < snap->map.sick_year.size() ? snap->map.sick_year[c] : kNoSickness;
                    if (sy != kNoSickness) ImGui::Text("Last great dying here: %s", format_year(sy).c_str());
                }
                // Who rules here.
                if (c < snap->map.owner.size() && snap->map.owner[c] && snap->map.owner[c] - 1 < snap->polities.size()) {
                    const uint32_t pid = snap->map.owner[c] - 1;
                    const Polity& po = snap->polities[pid];
                    const float ctl = snap->map.control[c];
                    ImGui::Separator();
                    ImGui::TextWrapped("Ruled by %s (%s%s)", names.polity(pid).c_str(),
                                       c == po.capital_cell ? "the capital" : ctl >= kCoreControl ? "core land" : ctl >= kProvinceControl ? "a province" : "the fringe of its reach",
                                       po.overlord ? ((po.flags & PF_CLIENT ? ", a client kingdom of " : ", paying tribute to ") + names.polity(po.overlord - 1)).c_str() : "");
                    if (pid < snap->polity_faith.size() && snap->polity_faith[pid] && snap->polity_faith[pid] - 1 < snap->religions.size())
                    {
                        const float fs = pid < snap->realm_faith_share.size() ? snap->realm_faith_share[pid] : 0.0f;
                        const uint8_t fp = pid < snap->faith_policy.size() ? snap->faith_policy[pid] : 0;
                        ImGui::TextWrapped("  Faith of its rulers: %s, held by %.0f%% of its people; other faiths are %s",
                                           names.faith(snap->polity_faith[pid] - 1).c_str(), 100.0f * fs, faith_policy_name(fp));
                        double land = 0, cells = 0;
                        for (uint32_t k = 0; k < snap->map.owner.size() && k < snap->cell_church.size(); ++k)
                            if (snap->map.owner[k] == pid + 1) { land += snap->cell_church[k]; cells += 1; }
                        if (cells > 0 && land / cells >= 0.005) ImGui::Text("  The temples hold %.0f%% of its land", 100.0 * land / cells);
                    }
                    if (po.ruler) ImGui::Text("  %s rules; legitimacy %.2f, %.0f warriors", names.figure(po.ruler - 1).c_str(),
                                              po.legitimacy, po.army);
                    // The province this cell belongs to, its holder and his tenure; and how the realm holds its provinces.
                    static const char* kTenure[3] = {"a governor the crown appoints", "granted for service", "held by right of birth"};
                    const uint32_t pk = c < snap->map.province.size() ? snap->map.province[c] : 0;
                    if (pk && pk - 1 < snap->provinces.size()) {
                        const Province& pr = snap->provinces[pk - 1];
                        ImGui::TextWrapped("  Province of %s: %s, held by %s%s%s since %s; loyalty %.2f; it paid %.0f, its holder kept %.0f%s",
                                           names.settlement(pr.town).c_str(), kTenure[pr.tenure], pr.holder ? names.figure(pr.holder - 1).c_str() : "no one",
                                           pr.house ? " of " : "", pr.house ? names.organization(pr.house - 1).c_str() : "", format_year(pr.since).c_str(), pr.loyalty,
                                           pr.revenue, pr.kept, pr.levy > 0 ? (" and raises " + std::to_string(int(pr.levy)) + " men").c_str() : "");
                        if (pr.fees)
                            ImGui::TextWrapped("  %d knights' fees owe him service, with %.0f men", int(pr.fees), pr.knights);
                        if (pr.war && pr.war - 1 < snap->private_wars.size()) {
                            const PrivateWar& pw = snap->private_wars[pr.war - 1];
                            const uint32_t other = pw.prov[0] == pk ? pw.prov[1] : pw.prov[0];
                            if (other && other - 1 < snap->provinces.size()) {
                                const Province& op = snap->provinces[other - 1];
                                ImGui::TextWrapped("  At private war with %s, lord of %s, since %s (%.0f dead so far)",
                                                   op.holder ? names.figure(op.holder - 1).c_str() : "his neighbour", names.settlement(op.town).c_str(),
                                                   format_year(pw.started).c_str(), pw.dead);
                            }
                        }
                    } else if (po.level >= 2 && !(po.flags & PF_NOMAD)) {
                        ImGui::TextUnformatted("  The crown's own domain");
                    }
                    {   // Knights' fees on this land; a castle.
                        const float fs = c < snap->map.fees.size() ? snap->map.fees[c] : 0.0f;
                        if (fs > 0) ImGui::Text("  %.0f%% of this land is held by knights as fees", 100.0f * fs);
                        const uint8_t cs = c < snap->map.castle.size() ? snap->map.castle[c] : 0;
                        if (cs) ImGui::Text("  %s stands here", cs >= 2 ? "A keep of stone" : "A castle of earth and timber");
                        const float sv = c < snap->map.serf.size() ? snap->map.serf[c] : 0.0f;
                        if (sv >= 0.01f) ImGui::Text("  %.0f%% of its farmers are serfs, bound to the soil", 100.0f * sv);

                    }
                    if (po.level >= 2 && !(po.flags & PF_NOMAD)) {
                        int ten[3] = {0, 0, 0};
                        for (const Province& pr : snap->provinces)
                            if (pr.polity == pid + 1) ++ten[pr.tenure];
                        ImGui::Text("  Provinces: %d appointed, %d granted for service, %d held by birth", ten[0], ten[1], ten[2]);
                        const float cu = pid < snap->feudal_custom.size() ? snap->feudal_custom[pid] : 0.0f;
                        int wars = 0;
                        for (const PrivateWar& pw : snap->private_wars)
                            if (pw.ended == kAlive && pw.polity == pid + 1) ++wars;
                        if (cu >= 0.05f || wars)
                            ImGui::Text("  %s (custom %.2f)%s", cu >= 0.5f ? "By custom, lords' grants pass to their sons" : "Grants pass to sons at the king's pleasure",
                                        cu, wars ? (", " + std::to_string(wars) + " private war" + (wars > 1 ? "s" : "") + " among its lords").c_str() : "");
                        int cl = 0;
                        for (const Polity& q : snap->polities)
                            if ((q.flags & PF_CLIENT) && !(q.flags & PF_ENDED) && q.overlord == pid + 1) ++cl;
                        if (cl) ImGui::Text("  Client kings: %d", cl);
                    }
                    // Slavery in the realm: its law, how many it holds, what their labour yields.
                    float held = 0;
                    for (uint32_t k = 0; k < snap->map.owner.size() && k < snap->map.bond.size(); ++k)
                        if (snap->map.owner[k] == pid + 1) held += snap->map.bond[k];
                    const bool abolished = pid < snap->slave_law.size() && snap->slave_law[pid] == SLAW_ABOLISHED;
                    if (abolished) ImGui::Text("  Slavery is abolished here%s", held >= 1 ? " (some are still held)" : "");
                    else if (held >= 1)
                        ImGui::Text("  %.0f slaves (%.0f%% of its people); their labour yielded %.0f last year", held,
                                    100.0f * held / std::max(po.pop, 1.0f), pid < snap->slave_income.size() ? snap->slave_income[pid] : 0.0f);
                    else ImGui::TextUnformatted("  Slavery is lawful; no slaves are held");
                    {   // What its faith says of enslaving believers; its society against slavery.
                        const uint32_t pf = pid < snap->polity_faith.size() ? snap->polity_faith[pid] : 0;
                        if (pf && pf - 1 < snap->religions.size()) {
                            const int rule = snap->religions[pf - 1].doctrine[DO_SLAVERY];
                            if (rule < 0) ImGui::Text("  Its faith holds that no believer may be a slave (%d)", rule);
                        }
                        for (const Organization& og : snap->orgs)
                            if (og.kind == OK_ABOLITIONISTS && og.ended == kAlive && og.polity == pid + 1) {
                                const size_t oi = size_t(&og - snap->orgs.data());
                                ImGui::TextWrapped("  %s presses for an end to slavery (strength %.2f%s)", names.organization(uint32_t(oi)).c_str(), og.power,
                                                   og.status == OS_BANNED ? ", banned" : "");
                            }
                    }
                    {   // Serfdom in the realm.
                        double serfs = 0;
                        for (uint32_t k = 0; k < snap->map.owner.size() && k < snap->map.serf.size() && k < snap->map.farm.size(); ++k)
                            if (snap->map.owner[k] == pid + 1) serfs += snap->map.serf[k] * snap->map.farm[k];
                        const bool freed = pid < snap->serf_law.size() && (snap->serf_law[pid] & 1);
                        if (freed) ImGui::Text("  Serfdom is abolished here%s", serfs >= 1 ? " (some are still bound)" : "");
                        else if (serfs >= 1) ImGui::Text("  %.0f serfs, bound to their lords' land", serfs);
                    }
                    // A confederation's tribes: the largest few, with how they hold to its leader.
                    if (po.flags & PF_NOMAD) {
                        std::vector<uint32_t> tr;
                        for (uint32_t t = 0; t < snap->tribes.size(); ++t)
                            if (snap->tribes[t].polity == pid + 1 && snap->orgs[snap->tribes[t].org].ended == kAlive) tr.push_back(t);
                        std::sort(tr.begin(), tr.end(), [&](uint32_t a, uint32_t b) { return snap->tribes[a].people > snap->tribes[b].people; });
                        ImGui::Text("  %zu tribes:", tr.size());
                        for (size_t i = 0; i < tr.size() && i < 6; ++i) {
                            const Tribe& t = snap->tribes[tr[i]];
                            ImGui::Text("    %s, %.0f people, loyalty %.2f", names.organization(t.org).c_str(), t.people, t.loyalty);
                        }
                    }
                }
                for (const Settlement& st : snap->settlements)
                    if (st.alive && st.cell == c) {
                        const uint32_t id = uint32_t(&st - snap->settlements.data());
                        const uint32_t speaker = st.culture < snap->culture_list.size() ? snap->culture_list[st.culture].language : 0xFFFFFFFFu;
                        ImGui::Text("%s (\"%s\"): about %.0f people, founded %s", names.settlement(id, speaker).c_str(),
                                    names.settlement_meaning(id).c_str(), st.pop, format_year(st.founded).c_str());
                    }
                // The largest culture here: who they are.
                const GroupRow* top = nullptr;
                for (const GroupRow& gr : snap->groups)
                    if (gr.cell == c && (!top || gr.pop > top->pop)) top = &gr;
                if (top && top->culture < snap->culture_list.size()) {
                    const Culture& cu = snap->culture_list[top->culture];
                    ImGui::Separator();
                    ImGui::Text("The %s (\"%s\")", names.culture(top->culture).c_str(), names.culture_meaning(top->culture).c_str());
                    ImGui::Text("  %.0f people, since %s%s%s", cu.pop, format_year(cu.founded).c_str(),
                                cu.parent ? ", from the " : "", cu.parent ? names.culture(cu.parent - 1).c_str() : "");
                    // The traits that stand out most.
                    const float* t = &snap->culture_traits[size_t(top->culture) * kTraits];
                    int order[kTraits];
                    for (int k = 0; k < kTraits; ++k) order[k] = k;
                    std::sort(order, order + kTraits, [&](int a, int b) { return std::fabs(t[a]) > std::fabs(t[b]); });
                    std::string traits;
                    for (int k = 0; k < 4; ++k) {
                        if (std::fabs(t[order[k]]) < 0.15f) break;
                        if (!traits.empty()) traits += ", ";
                        traits += std::string(std::fabs(t[order[k]]) > 0.5f ? "very " : "") + trait_name(order[k], t[order[k]] > 0);
                    }
                    ImGui::TextWrapped("  Ways: %s", traits.empty() ? "unremarkable" : traits.c_str());
                    const uint32_t lang = cu.language;
                    ImGui::Text("  Speaks %s, of the %s family", names.language(lang).c_str(), names.family(lang).c_str());
                    std::string words;
                    for (uint16_t k : {uint16_t(C_WATER), uint16_t(C_SUN), uint16_t(C_MOTHER), uint16_t(C_FIRE), uint16_t(C_GOD)}) {
                        if (!words.empty()) words += ", ";
                        words += spell(names.lexicon().word(lang, k)) + " \"" + concept_gloss(k) + "\"";
                    }
                    ImGui::TextWrapped("  Words: %s", words.c_str());
                    if (cu.religion < snap->religions.size())
                        ImGui::Text("  Worships %s, %s (\"%s\")", names.god(cu.religion).c_str(),
                                    religion_kind_name(snap->religions[cu.religion].kind), names.god_meaning(cu.religion).c_str());
                }
            } else {
                ImGui::TextDisabled("Hover over the map");
            }
            ImGui::End();

            ImGui::Begin("World");
            ImGui::Text("%s", world_path.c_str());
            ImGui::Text("%u cells, %d regions", world->n, world->regions());
            ImGui::Text("%zu climate snapshots, %zu ice samples", world->cyrs.size(), world->icyr.size());
            ImGui::Text("Seed %llu, %d simulation threads", (unsigned long long)seed, threads);
            ImGui::TextDisabled("Baked by %s", world->baker_version.c_str());
            ImGui::Separator();
            ImGui::Text("Population %.2f million in %zu groups", snap->stats.world / 1e6, snap->stats.groups);
            for (int k = 0; k < CT_COUNT; ++k)
                ImGui::Text("  %-10s %6.2f M", continent_name(k), snap->stats.by_continent[k] / 1e6);
            ImGui::Text("Cultures %zu living (%zu ever)", snap->stats.cultures_alive, snap->cultures);
            for (int k = 0; k < LV_COUNT; ++k)
                ImGui::Text("  %-22s %6.2f M", livelihood_name(uint8_t(k)), snap->stats.by_livelihood[k] / 1e6);
            ImGui::Text("Settlements %zu, species domesticated %d", snap->stats.settlements_alive, snap->stats.domesticated);
            {
                size_t langs = 0, fams = 0;
                std::vector<uint8_t> fam(snap->languages.size(), 0);
                for (const Language& l : snap->languages)
                    if (l.speakers > 0) { ++langs; fam[l.family] = 1; }
                for (uint8_t f : fam) fams += f;
                ImGui::Text("Languages %zu spoken, in %zu families", langs, fams);
            }
            ImGui::End();

            // --- New game
            ImGui::Begin("New game");
            ImGui::SetNextItemWidth(160);
            ImGui::InputInt("Seed", &new_seed);
            if (new_seed < 0) new_seed = 0;
            ImGui::BeginDisabled(replay);
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderFloat("##earth", &earth_likeness, 0.0f, 1.0f, "Earth-like %.2f");
            ImGui::TextDisabled(earth_likeness > 0.8f ? "(close to Earth's course, different timing)"
                                : earth_likeness > 0.35f ? "(loosely Earth-like)"
                                                         : "(free: may warm, stall or return to an ice age)");
            ImGui::EndDisabled();
            ImGui::Checkbox("Replay Earth's real climate (no randomness)", &replay);
            if (ImGui::Button("Start new game")) {
                seed = uint64_t(new_seed);
                new_runner();
            }
            ImGui::End();

            // --- Climate
            if (ImGui::Begin("Climate")) {
                const GlobalClimate& g = snap->global;
                const char* state = g.glacial < 0.3f ? "full ice age" : g.glacial < 0.6f ? "cold, large ice sheets"
                                  : g.glacial < 0.85f ? "between ice age and warm" : "warm interglacial";
                const char* rain = g.monsoon > 0.7f ? "strong (green Sahara)" : g.monsoon > 0.3f ? "moderate"
                                 : g.monsoon > -0.1f ? "like today" : "weak";
                ImGui::Text("Global climate: %s (%.2f)    Monsoons: %s (%+.2f)    Sea level %+.1f m", state, g.glacial,
                            rain, g.monsoon, g.sea_level);
                ImGui::SameLine();
                ImGui::TextDisabled(snap->map.replay ? "   replaying Earth's real climate"
                                    : "   Earth-like setting %.2f", snap->earth_likeness);
                const float h = std::max(40.0f, (ImGui::GetContentRegionAvail().y - 3 * ImGui::GetFrameHeightWithSpacing()) / 3);
                const float wd = ImGui::GetContentRegionAvail().x - 160;
                auto plot = [&](const char* label, const std::vector<float>& v, float lo, float hi) {
                    char over[64];
                    std::snprintf(over, sizeof over, "%s", v.empty() ? "" : format_year(snap->map.year).c_str());
                    ImGui::PlotLines(label, v.data(), int(v.size()), 0, over, lo, hi, ImVec2(wd, h));
                };
                plot("ice age .. warm", snap->hist_glacial, 0.0f, 1.0f);
                plot("monsoon", snap->hist_monsoon, -0.3f, 1.3f);
                plot("sea level -130..0 m", snap->hist_sea, -130.0f, 0.0f);
            }
            ImGui::End();

            // --- Events
            if (ImGui::Begin("Events")) {
                {
                    const float right = ImGui::GetWindowContentRegionMax().x;
                    if (ImGui::SmallButton("All")) std::fill(std::begin(show_type), std::end(show_type), true);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("None")) std::fill(std::begin(show_type), std::end(show_type), false);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Powers only"))
                        for (int t = 0; t < EV_TYPE_COUNT; ++t) show_type[t] = t >= EV_POLITY_FOUNDED;
                    for (int t = 1; t < EV_TYPE_COUNT; ++t) {
                        const char* label = event_type_name(uint16_t(t));
                        const float wdt = ImGui::CalcTextSize(label).x + ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().ItemSpacing.x;
                        ImGui::SameLine();
                        if (ImGui::GetCursorPosX() + wdt > right) ImGui::NewLine();
                        ImGui::Checkbox(label, &show_type[t]);
                    }
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%zu events", snap->chron->events.size());
                std::vector<int32_t> shown;
                for (size_t i = snap->chron->events.size(); i-- > 0 && shown.size() < 2000;)
                    if (snap->chron->events[i].type < EV_TYPE_COUNT && show_type[snap->chron->events[i].type]) shown.push_back(int32_t(i));
                {   // newest first, by date
                    const auto& ev = snap->chron->events;
                    std::stable_sort(shown.begin(), shown.end(), [&](int32_t a, int32_t b) {
                        const Event& x = ev[size_t(a)];
                        const Event& y = ev[size_t(b)];
                        return x.year != y.year ? x.year > y.year : x.day > y.day;
                    });
                }
                float list_w = ImGui::GetContentRegionAvail().x * 0.6f;
                ImGui::BeginChild("list", ImVec2(list_w, 0), ImGuiChildFlags_Borders);
                ImGuiListClipper clip;
                clip.Begin(int(shown.size()));
                while (clip.Step())
                    for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                        const Event& e = snap->chron->events[size_t(shown[size_t(r)])];
                        std::string line = format_date(e.year, e.day) + "  " + describe_event(e, *world, &names);
                        ImGui::PushID(shown[size_t(r)]);
                        if (ImGui::Selectable(line.c_str(), selected_event == shown[size_t(r)])) {
                            selected_event = shown[size_t(r)];
                            chronicle.open_event(uint32_t(selected_event));
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click: mark it on the map and open it in the Chronicle");
                        ImGui::PopID();
                    }
                ImGui::EndChild();
                ImGui::SameLine();
                ImGui::BeginChild("why", ImVec2(0, 0), ImGuiChildFlags_Borders);
                if (selected_event >= 0 && size_t(selected_event) < snap->chron->events.size()) {
                    ImGui::TextDisabled("Why? (each line caused the one above)");
                    const Event* e = &snap->chron->events[size_t(selected_event)];
                    float indent = 0;
                    for (int depth = 0; e && depth < 12; ++depth) {
                        if (depth) { ImGui::Indent(12.0f); indent += 12.0f; }
                        ImGui::TextWrapped("%s  %s: %s", format_year(e->year).c_str(), event_type_name(e->type),
                                           describe_event(*e, *world, &names).c_str());
                        e = e->cause && e->cause <= snap->chron->events.size() ? &snap->chron->events[e->cause - 1] : nullptr;
                    }
                    if (indent > 0) ImGui::Unindent(indent);
                } else {
                    ImGui::TextDisabled("Select an event to see what caused it.");
                }
                ImGui::EndChild();
            }
            ImGui::End();

            // --- Chronicle (legends browser)
            if (ImGui::Begin("Chronicle", nullptr, ImGuiWindowFlags_NoFocusOnAppearing)) {
                const ChronicleData& cd = *snap->chron;
                const ChronicleInputs in{*world, names, cd.events, cd.pool, snap->culture_list, snap->culture_traits,
                                         snap->languages, snap->changes, snap->settlements, snap->religions,
                                         snap->polities, snap->figures, snap->orgs, snap->relations,
                                         snap->culture_tech, snap->org_tech, snap->org_script, snap->scripts, snap->tech_first,
                                         cd.entity_stats, int32_t(snap->map.year), snap->map.day, cd.version, &snap->name_layers};
                chronicle.draw(in);
            }
            ImGui::End();
            {
                const MapRequest r = chronicle.take_map_request();
                if (r.cell >= 0) {
                    map_request = r;
                    ImGui::SetWindowFocus("Map");
                }
            }
        }

        static int frame = 0;
        if (first_run && ++frame == 3) {
            ImGui::SetWindowFocus("Map");
            ImGui::SetWindowFocus("Time");   // open on the map and the time controls
        }   // open on the time controls
        ImGui::Render();
        int fw, fh;
        glfwGetFramebufferSize(window, &fw, &fh);
        glViewport(0, 0, fw, fh);
        glClearColor(0.1f, 0.1f, 0.12f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    runner.reset();
    if (tex) glDeleteTextures(1, &tex);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
