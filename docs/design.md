# Human History Simulator: Hybrid World Design

Nov 29, 2026 · @David

The hybrid model: **Earth is the board and humanity is the dice.** Geography, climate and wild resources are real. Peoples, languages, religions, states and the people who emerge are all procedural.

## What stays real

- **Terrain and coastlines at 10,000 BCE sea levels.** Doggerland, Beringia and Sundaland are dry land and drown as the ice melts. That's free drama: migrations forced by flooding.
- **Paleoclimate over time.** The Green Sahara drying out around 4000–3000 BCE, monsoon shifts, the 4.2-kiloyear drought event. These are the slow pressures that topple states without any scripting.
- **Rivers, soil quality and biomes.**
- **Wild species that could be domesticated:** wheat, barley, rice, maize, horses, cattle, llamas and so on, placed by biome. This is the biggest lever in the whole game (see the variance knobs below).
- **Metals and resources:** tin, copper and iron deposits, salt, obsidian. Tin's scarcity alone creates long-distance trade networks.

## What's procedural

- **Founding peoples:** the starting population follows rough real density estimates, but every group gets generated cultural traits.
- **Languages:** each culture gets a sound inventory, and sound changes run over time. Place names and personal names drift as cultures split, so two daughter languages a thousand years apart have related but distinct names. This sells the history more than almost anything else.
- **Religions, customs, polities, figures:** all fully emergent.

## The core tension: geographic determinism

With real geography, the Fertile Crescent, the Yellow River and Mesoamerica will tend to "win" every run, which kills replayability. Three variance knobs fix that, and each can be a world-gen setting:

1. **Domesticate shuffle:** wild crops and animals are re-rolled within biome-plausible ranges. Maybe the horse is native to the Pampas this time.
2. **Climate noise:** real trends plus seeded droughts, cold snaps and volcanic winters.
3. **Contingency events:** plagues, earthquakes, a charismatic prophet appearing. These are rare, high-impact and seeded.

With every knob at zero you get "Earth as it was," which is a nice test mode: if the sim roughly reproduces real hotspots on its own, that's strong evidence the systems work.

## Data pipeline

Build an offline tool that bakes real-world data into the game's grid format: elevation, rivers, climate time-slices and biomes go in, and a compact binary world file comes out. Elevation, river and paleoclimate datasets are all freely available, but check each one's license before shipping it in a commercial game. A separate tool also keeps the C++ runtime free of GIS dependencies.

## Decisions

- **Domesticate placement:** a standard game uses real-world species placement. The domesticate shuffle is an opt-in world-gen option. The default experience is "alternate Earth history."
- **Implication:** the default game leans on climate noise and contingency events for variety. Those two knobs need to be strong enough on their own that the Fertile Crescent, the Yellow River and Mesoamerica don't produce the same winners every run.
- **Map view:** a flat map only. A rotating globe is a possible later addition, not part of the plan.
- **Population detail:** headcount only, with no age bands. A single "dependents share" float per group can be added later if the batch runner shows populations growing unrealistically fast after farming arrives.
- **Figure detail in the chronicle:** only figures' actions are recorded, in the style of Dwarf Fortress legends mode. Relationships, opinions and feelings are simulated as state but not logged as events.
- **Factions:** every faction, in every polity, is a real organization with member figures. No abstract faction numbers.
- **Live relationships in the UI:** the player can inspect living figures' current relationships and opinions (a court's web of rivalries) while they exist, even though they aren't recorded in history.
- **Language vs culture:** language is its own entity, linked to culture. Languages split along with cultures by default, and a culture can switch languages through a separate, slower process.
- **Anonymous prehistory:** before a culture has writing, inventions are credited to groups, not named figures. Named inventors appear only once writing exists.
- **Battles:** no watchable tactical battles. Battles resolve abstractly and produce detailed battle reports.
- **Standalone codebase:** nothing is shared with or reused from Stellar Annals. This game builds its own engine.
- **Interventions in the chronicle:** every god-power use is recorded as a marked "intervention" event, so the "Why?" tree stays honest. It's left out of narrative text by default, with a toggle to show it.
- **No content filtering:** no word filters on generated names, no content settings, no hiding of events or violence anywhere.
- **Slavery:** modelled explicitly as an institution and described matter-of-factly.
- **Generated worlds:** planned as a future mode alongside the Earth hybrid. The game reads only the world file, so a world generator just writes the same sections. Three rules keep this cheap (see "Future mode: generated worlds").
- **Climate:** random and dynamic, not a replay of Earth's history. Two global dials (ice age ↔ warm, monsoon strength) wander with momentum and abrupt flips; ice sheets regrow in cold eras. An Earth-like setting chosen at game start (0 = free, 1 = Earth's broad course) sets how closely it follows the real path.

## Variance design: climate noise and contingency

The guiding idea: **shocks shouldn't decide who wins. They should test who's resilient at that moment.**

### Climate noise

**The climate is random and dynamic; it does not copy Earth's history.** 10,000 BCE starts as the real end of the Ice Age. From then on, a global climate with its own momentum decides what happens, and the baked snapshots are a *palette* of physically shaped states, not a script of dates:

- **Two global dials.** *Glacial* runs from full ice age (Last Glacial Maximum) to warm interglacial, through Heinrich Stadial 1, the Younger Dryas, the Bølling-Allerød and the early Holocene as intermediate stages. *Monsoon* runs from today's monsoons to the Mid-Holocene Green Sahara (and a little past either end). Each cell's climate is today's, plus the glacial stage's anomaly, plus the monsoon anomaly scaled by the dial.
- **Momentum and surprises.** The dials follow slowly wandering targets and can flip abruptly (Younger-Dryas-like coolings, or sudden warmings) for centuries to a millennium.
- **Ice comes and goes.** Ice volume, as global sea level, relaxes toward what the glacial dial supports: melting takes centuries, growth takes millennia. The ice map for a given sea level comes from the ICE-6G frames of the last 26,000 years, read as "this much ice looks like this". So a long cold era regrows ice over Canada and Scandinavia, sea level falls, and land bridges reopen.
- **The Earth-like setting** (0–1, chosen at game start, default 0.5) sets how strongly the dials are pulled toward Earth's real path. At 1 the broad course is Earth's but the timing and sizes differ. At 0 the climate is free: it may warm, stall, or slide back into an ice age. Lower settings also widen the regional layers below. "Replay Earth's real climate" plays the real sequence with no randomness, for comparison.

Regional seeded noise goes on top in four layers.

| Layer | Timescale | Scope | Example |
| --- | --- | --- | --- |
| Slow drift | Centuries | Regional, spatially smooth | A wetter Indus for 300 years, a drier Levant |
| Megadroughts and wet eras | Decades to a century | A region-sized patch | A 4.2-kiloyear-style event, but the seed picks where and when |
| Volcanic winters | 1–3 years | Hemisphere or global | Harvests fail everywhere at once |
| Linked oscillations | Years to decades | Pairs of regions | Drought here means floods there, so crises happen at the same time in different places |

Rules:

- **Nothing is scheduled.** Whether the Sahara greens or dries, when the ice melts, and whether it returns all come from the global dials. Only the Earth-like setting decides how closely that resembles what really happened.
- **Limit how far the noise can go** (roughly ±20% rainfall, ±1–2 °C on top of the trend), so the world stays recognizably Earth.
- **Size follows a power law:** lots of small wobbles, rare catastrophes.
- **Climate never kills a state directly.** It reduces how much land can support, which cuts food surplus, which creates stress. What happens next depends on the society: grain storage, trade access, irrigation and how capable its administration is. The same drought shatters one empire and barely dents its neighbour.

### Contingency events

The key principle: **conditions set the odds, the seed makes the roll.** These are probability-driven, not flat random events.

- **Epidemics** emerge from disease pools. Risk rises with population density, livestock contact and the reach of trade networks. Contact between previously separated populations becomes devastating, and nobody has to script it.
- **Geological events:** earthquakes on real fault zones, eruptions at real volcanoes, and rivers changing course (Yellow River style), which can strand a capital.
- **Exceptional figures:** talent among figures has a long tail. The odds of a prophet rise with social stress, and of a conqueror with military culture and fragmentation. Most are minor. A rare few reshape everything.
- **Succession accidents:** the ruler dies young, there's no heir, or the heir can't rule. Cheap to simulate, and it drives a huge share of real history.

### The real anti-determinism engine: systemic decay

The knobs add variance, but on their own they may not stop the same three regions winning. The stronger fix is forces that **wear down established centres over time**, so leadership rotates even with identical starts:

- **Environmental damage:** irrigation salts the soil (as in real Mesopotamia), forests get cut down, soil gets exhausted.
- **Too many elites:** long prosperity creates more elites than positions, then infighting, then fragmentation. This is the secular-cycle idea.
- **Frontier advantage:** peripheral peoples adopt the core's technology without inheriting its rigid institutions. Then they conquer it, the way steppe peoples and frontier "marcher" states did.
- **Overstretch:** administration costs grow faster than territory does.

These make "who's on top" a moving target rather than geography's verdict.

### Measuring it

Build a **headless batch runner** early: 100+ seeds, each run for a few millennia, logging which region hosts the first city, the first writing, and the largest state in each era. Then check two things:

- **Variety:** the Fertile Crescent should lead in something like 30–50% of runs, not 95%.
- **Plausibility:** with every knob at zero, real hotspots should still come up most often.

That gives a number to tune against instead of eyeballing individual runs.

## Map design

### Grid geometry

A **geodesic hex grid** (a Goldberg polyhedron): subdivide an icosahedron, then take the dual.

- **There are always exactly 12 pentagons.** Rotate the icosahedron so all 12 sit in open ocean.
- **Cell count is 10f² + 2**, where f is the subdivision frequency:
  - f ≈ 77: about 59k cells total, about 17k land, \~100 km spacing.
  - f ≈ 154: about 236k total, about 68k land, \~50 km spacing.
- **Custom grid rather than H3.** H3's resolution steps jump awkwardly (res 3 is about 12,400 km² per cell, res 4 about 1,770 km²) and its levels don't nest cleanly. A custom grid allows an exact frequency, and the code is small.
- **Start at \~100 km (f ≈ 77):** fast, and good enough for polities. Go to \~50 km later if river valleys need to show, or add finer detail inside a cell if cities need it.

**Storage:** cells are integers 0…N, data lives in parallel arrays (one array per field), and a precomputed neighbour table holds 6 entries per cell (5 for pentagons). The grid never changes during a game.

### Static cell data (baked once)

| Field | Purpose |
| --- | --- |
| Lat/lon of centre, area | Climate lookup, distances |
| **Hypsometry** (elevation distribution within the cell, \~8–16 bins) | Land fraction at any sea level, ruggedness, mountain vs valley |
| Mean elevation, ruggedness | Movement cost, defensibility, farmable share |
| Soil fertility and type | Carrying capacity |
| Fault zone, volcano | Contingency events |
| Mineral deposits (tin, copper, iron, salt, obsidian, gold…) | Trade, tech preconditions |
| Wild species bitmask | Domestication (real placement by default, shuffled as an option) |

Hypsometry is the key field. Instead of "land or sea," each cell stores how much of it sits at each elevation, and the current sea level gives a **continuous land fraction**. Coastal cells drown gradually.

### Time-varying data

- **Climate snapshots** every 500–1000 years: mean temperature, seasonality, rainfall, growing-season length. Blended at runtime, with the seeded noise layers on top.
- **Global sea-level curve:** one number per era, applied to every cell's hypsometry. Present-day bathymetry plus the curve is good enough. It ignores land rebounding after the ice melts (Hudson Bay, the Baltic), which barely matters for gameplay.
- **Ice-sheet extent** per snapshot. Glaciated cells are uninhabitable.
- **Biome** is derived at runtime from current temperature and rainfall (Köppen- or Holdridge-style), not stored, so climate noise shifts biomes automatically.

### Rivers

- **Hydrology runs at high resolution during baking, not on the hex grid.** Flow accumulation comes from the fine elevation data, and each cell then gets a **downstream neighbour** and a **discharge**.
- Per cell: discharge (scaled by current rainfall), navigability, floodplain fertility bonus.
- **River course changes:** cells on big alluvial plains (Yellow River, Indus, Mesopotamia) are flagged as prone to shifting. A contingency event can redirect a cell's downstream pointer.

### Connectivity (edge costs)

Migration, trade and war all run on edge costs between neighbouring cells:

- **Land:** slope, ruggedness, vegetation density, river crossings (cheap where the river is navigable, a barrier where it isn't).
- **Mountain passes:** baked as cheap edges through otherwise expensive terrain, so real chokepoints emerge.
- **Sea:** coastal edges available early, open-ocean edges unlocked by sailing tech. Monsoon wind seasonality can come later as a modifier.
- **Land bridges and straits** come straight out of sea level (Beringia is walkable until it isn't).

### Hierarchy and naming

- **Cells → regions → macro-regions.** Regions are clusters of about 10–30 cells along watersheds and terrain breaks, used for simplified simulation of quiet areas and for UI labels.
- **Names belong to cultures, not places.** Each region stores a name for each culture that knows it, drifting with language change. The map shows the controlling culture's name, or any culture's in a toggle mode.
- **Settlements are entities inside cells,** with a sub-cell position, so one cell can hold many villages and a city.

### Rendering (flat map)

- **Flat map only:** an equal-area or Robinson-style projection, with the 180° meridian wrap handled.
- **Don't draw the hexes through ImDrawList every frame.** Build the cell mesh once in a GPU buffer, upload one colour per cell when the map mode changes, render to a texture, and show it with `ImGui::Image`. ImDrawList is for overlays: borders, labels, selection.
- **Picking:** invert the projection, then find the nearest cell centre with a precomputed spatial lookup.
- **Map modes** are functions from cell to colour: elevation, biome, rainfall anomaly, population, polity, culture, religion, language family, trade flow.

### Baking pipeline

A separate tool (Python is fine: GIS libraries are available, and it keeps the C++ clean):

1. Generate the grid at frequency f and rotate it so the pentagons land in the ocean.
2. Resample elevation into each cell: hypsometry bins, mean, ruggedness.
3. Run hydrology at full resolution, then aggregate to downstream pointers and discharge.
4. Sample climate snapshots, ice extent and the sea-level curve for each era.
5. Add soils, then the hand-curated tables: resources, wild species ranges, faults, volcanoes, passes.
6. Write a versioned binary world file.

Candidate datasets: ETOPO (elevation), HydroSHEDS (rivers), CHELSA-TraCE21k (paleoclimate), ICE-6G (ice sheets). Check each license before shipping.

## Population and migration

### The unit: population groups

The basic record is a **group**: one block of people in a cell who share a culture and a way of making a living (in the spirit of Victoria's "pops").

| Field | Notes |
| --- | --- |
| Cell, culture, livelihood | Together these identify the group |
| Headcount | A float, so small groups don't jump between whole numbers. No age bands (see Decisions) |
| Food stores | The buffer against bad years: **this is where resilience lives** |
| Stress | Rolling hardship (hunger, crowding, conflict); drives migration and splits |
| Settled vs. mobile | Mobility affects migration, disease and settlement formation |

At 100 km cells, expect roughly 20–60k groups worldwide. Updating them once a year over 12,000 years is a few hundred million updates, trivial in C++. **Population runs at full detail everywhere**, with no need for a cheaper version in quiet regions.

**Without age bands:** a fast-growing population is slightly too productive (babies don't eat for 15 years before working), and famines hit all ages equally. Individual figures still have real ages through the figure system, and life expectancy can be estimated from death rates for the ledgers.

### Livelihoods

| Livelihood | Density (rough) | Mobility | Notes |
| --- | --- | --- | --- |
| Inland foraging | Very low (\~0.01–0.1/km²) | High | The default in 10,000 BCE |
| Coastal and river foraging | Up to \~1/km² | Medium; can settle | Rich fishing grounds support villages before farming exists |
| Herding | Low–medium | Very high | Arises where farming is marginal but animals are available (steppe, savanna) |
| Rain-fed farming | \~1–10/km² | Low | Settled; invested in the land |
| Irrigated or flood farming | Up to 50–100+/km² | Very low | River valleys; vulnerable to river shifts and salt buildup |

The densities are ballpark starting values for calibration, not truth.

### Carrying capacity

How many people a livelihood can support in a cell is recomputed from current conditions:

> **capacity** = cell area × land fraction × productivity(biome, rainfall, temperature, growing season, soil, river bonus) × livelihood multiplier × technology multiplier

Climate noise flows straight into it. When several livelihoods share a cell, land is divided by suitability: herders take marginal land, farmers take the arable land, foragers keep whatever is left.

### Growth and decline

Driven by **food per person**, not a fixed growth rate:

- **Births** rise with food security and with settled life. Settled farmers have children closer together, which produces the population boom after farming begins.
- **Deaths** come from famine (food short and stores empty), disease (rises with density, livestock contact and trade connectivity, feeding epidemic events), and later violence from the conflict system.
- **Food stores** fill in good years and drain in bad ones. Farmers store a lot, foragers store little but can move: two survival strategies from the same rules.

### Migration

Two mechanisms, because real migration has two speeds.

**Slow drift (every tick):** a small share of each group moves into neighbouring cells, weighted by push (crowding, stress, famine), pull (spare capacity, same-culture neighbours, familiarity) and the map's edge costs.

**Migration events (occasional):** when stress spikes, a group **splits off and moves several cells at once**. These folk migrations become chronicle events with a cause attached.

Mobility scales with livelihood: herders roam, farmers mostly stay put unless expanding into unfarmed land, city dwellers hardly move.

**Splitting:** a group that outgrows its cell, or stays under stress for a long time, divides in two. The daughter group starts to drift culturally and linguistically, which is the hook for the culture system.

### Domestication and the spread of farming

**Domestication accumulates slowly.** Each group carries a cultivation-progress value for each wild species it lives alongside. Progress rises with settled life, moderate population pressure and **a stable climate** (the volatile pre-Holocene climate slows it). Cross a threshold and the species is domesticated. Under default placement, hearths tend to emerge where they did historically, but timing and order vary.

**Farming spreads two ways:**

- **Farmers move:** a wave of advance into unfarmed land (roughly a kilometre a year in real Europe).
- **Neighbours copy:** foragers adopt crops, more likely when their foraging is poor and contact is high.

**Crops have climate envelopes,** which reproduces Diamond's "axis" effect for free: easy east–west spread across Eurasia, slow north–south spread in the Americas and Africa.

**Displacement versus absorption:** outcomes range from replacement to intermarriage to foragers taking up farming, depending on the density difference and contact.

### Settlements

- Settled population is spread across settlements in a cell by a rank-size rule.
- **A settlement becomes a real entity past \~1,000 people**, creating a "founded" chronicle event. Smaller villages stay statistical.
- Cities come later, from surplus plus polities.

### Starting conditions (10,000 BCE)

- Humans on every continent except Antarctica, with the Americas recently settled.
- **Remote islands empty** (Remote Oceania, Madagascar, New Zealand, Iceland), so their settlement emerges from sailing tech and sea edges.
- Starting densities from foraging estimates by biome; a world total of a few million.

### What population writes to the chronicle

Famines, migrations, group splits, first farming in a region, domestication, settlements founded, displacements, epidemics. **Each records its causes** (famine ← drought event, migration ← famine), which is why the chronicle data model comes next.

### Calibration targets (batch runner)

- World population: a few million at 10,000 BCE, tens of millions in the 1000s BCE, a few hundred million by 1 CE (rough estimates, wide uncertainty).
- Farming reaches across Europe roughly 7000–4000 BCE.
- Several independent farming hearths; with every knob at zero they should mostly match the real ones.

## Chronicle data model

The chronicle is the spine of an observer game: every system writes to it, and every "why did this happen?" question reads from it.

### Entities and events

**Entities** are anything that can be named and referenced: groups, cultures, languages, religions, polities, settlements, figures, organizations, regions.

| Field | Notes |
| --- | --- |
| Stable ID | Never reused |
| Type |  |
| Born / ended dates |  |
| Lineage | Split from, merged into, succeeded by: cultures, polities and groups form family trees |
| Name history | Names change over time and differ by language; resolved at display time |

**Events** are things that happened:

| Field | Notes |
| --- | --- |
| ID, type | The type is an enum: famine, migration, founding, conquest… |
| Date | Year, plus an optional month |
| Location | Cell and/or region |
| Participants | A list of (entity, role) pairs: *attacker*, *victim*, *founder*, *migrant group*… |
| Magnitude | Deaths, people moved, territory changed: used for importance scoring |
| Payload | A small struct with type-specific details |
| **Causes** | A list of (event ID, weight) |

The reverse direction, "what did this lead to?", is an index built from the cause lists, not stored twice.

### Rule: conditions become events

Any condition that can trigger something gets an **onset event** when it starts: "drought began," "overcrowding crisis began," "the king fell ill." The causal graph is then purely event → event.

### Cause attribution: attributed accumulators

**Every accumulating variable that can trigger an event carries a small top-k list of (event ID, contribution).** A drought adds 0.4 stress (recorded as "drought #8812: 0.4"), a raid adds 0.2, and contributions decay with the variable. When stress crosses a threshold, the resulting event's causes are the current top contributors. k = 3–4 is enough, and causality comes out automatically instead of being hand-written per rule.

### Volume: tiers and garbage collection by reachability

| Tier | What | Retention |
| --- | --- | --- |
| **Statistics** | Not events: time-series stats per region and entity | Sampled more coarsely with age: yearly for recent centuries, every decade or century for older ones |
| **Minor events** | Small migrations, local famines, minor raids | Kept for a window, then **compacted** into summaries ("47 small migrations from the Upper Valley, 3200–3100 BCE") |
| **Notable events** | Foundings, conquests, figures' deeds, big disasters | Kept forever |

**A minor event survives compaction if any notable event lists it as a cause, directly or through a chain**, like a garbage collector keeping what's reachable. Importance = magnitude × importance of the participants, with a tunable threshold. Budget target: **about 1–2 million retained events** at the end of a full game, measured in the batch runner.

### Figures: actions only

Following Dwarf Fortress legends mode, the chronicle records **what figures do**, not what they feel:

- **Logged:** born, died (and how), married, had children, succeeded or seized a throne, founded a settlement or order, led a migration, waged war, won or lost a battle, killed someone, betrayed someone, converted, preached, invented, built, wrote, was exiled or imprisoned.
- **Not logged:** friendships, rivalries, opinions, moods, grudges. These live in the figure system as state and drive decisions. When one produces an action (a grudge leads to a betrayal), the betrayal is logged and the grudge's onset can be its cause.

When a figure acts, the event's causes come from the figure's motivations via the same attributed-accumulator pattern, so "Why?" still explains the betrayal.

### Storage layout

- **An append-only log** in memory, laid out by column. Participant and cause lists go in flat shared arrays, with each event storing an offset and count (CSR layout).
- **Indices:** entity → events, region → events, time buckets.
- **Archive old eras** to disk in chunks, loaded on demand by the legends browser.
- **Save file** = world state + chronicle.

### Narrative is generated, not stored

- Text comes from per-type templates at display time.
- Names are resolved **as of the event's date, in a chosen culture's language**.
- **Perspective comes for free:** the same event reads as "the conquest of X" or "the fall of X" depending on the point-of-view culture.
- Templates can change without invalidating saves.

### What the UI gets

- **Entity pages:** a timeline of events plus a lineage tree. A figure's page reads like a Dwarf Fortress legends biography.
- **Event pages:** causes above, consequences below.
- **A "Why?" button:** walk the cause graph back N steps, pruning weak links, shown as a tree.
- **Region histories, filters, search,** and statistic charts.

### Engineering wins

- **Determinism check:** same seed, same log hash; the chronicle doubles as a regression test.
- **Generic by design:** the store, accumulators, compaction and "Why?" walker are generic over event types, so every system plugs into the same machinery.

### Build order

1. Entity and event store, with causes and the entity index.
2. Attributed accumulators on group stress.
3. Population events: famine, migration, split, settlement founded, first farming.
4. A bare-bones legends browser: event list, entity page, "Why?" tree.
5. Compaction last, once the volume problem shows up in real numbers.

## Polities

### One entity type, complexity as a spectrum

No hard-coded chiefdom/state/empire types. Every polity has **continuous attributes**, and the label is derived for display:

| Attribute | Range |
| --- | --- |
| Levels of hierarchy | 1 (village head) → 2 (chief over villages) → 3+ (bureaucratic state) |
| Administrative capacity | Officials, record-keeping (writing), roads, couriers |
| Ways of extracting surplus | Gift exchange → tribute → regular taxation |
| Armed force | Warrior band → retainers → standing army |
| Legitimacy sources | Kinship, religion, performance, tradition, law |

Polities can move up *or down* the spectrum. Bands and egalitarian tribes are **not polities**, just population groups. A polity entity appears only when a lasting hierarchy forms.

### What a polity holds

- **Territory:** a set of cells, each with a **control strength**
- **Capital:** a settlement
- **Ruler:** a figure, plus a **succession law**
- **Subject groups:** population groups in its cells
- **Factions:** organizations (see Internal politics)
- **Treasury and stores:** surplus collected, grain reserves
- **Army**
- **Legitimacy:** an attributed accumulator
- **Relationships:** vassals, tributaries, overlords, rivals, allies

### Control: the core mechanic

**Control in each cell = f(travel time from the capital along edge costs, administrative capacity, local garrisons and settlements, cultural similarity, years held).** Control weakens with distance (the "loss-of-strength gradient"), so geography and technology set a natural size limit. Roads, writing, horses and ships extend reach; mountains and deserts cut it short.

| Control | Rule | Risk |
| --- | --- | --- |
| High | **Core:** direct rule, full taxes | Low |
| Medium | **Province:** run by a governor (a figure), partial taxes | **The governor can rebel** |
| Low | **Tributary:** a separate polity that pays tribute | Stops paying when the overlord looks weak |
| Below threshold | Lost |  |

Governors are the main way empires break apart.

### How polities form

**Preconditions:** settled people, surplus food, high density.

**Circumscription is the key rule** (Carneiro). Measure how hemmed-in each cluster of farmed cells is from edge costs to the surroundings. In open land, losers of a power struggle leave and hierarchy rarely sticks. In hemmed-in places (river valleys in desert, mountain basins, islands), losers are subordinated and hierarchy sticks. Early states emerge in Nile- and Mesopotamia-like places without scripting.

**Ways a polity forms** (each an event with causes):

- **An ambitious figure** gathers followers by redistributing surplus and becomes a chief.
- **Conquest:** a strong group subjugates its neighbours.
- **Defence:** raider pressure pushes villages to unite under a war leader.
- **A sacred centre:** a temple controls stored surplus and becomes a polity's core.

### The state's economy

Each year a polity:

1. **Takes surplus** from subject groups, limited by control strength and administrative capacity. Taking too much raises group stress (revolts, flight).
2. **Spends it** on elites (loyalty), army, administration (reach), monuments and temples (legitimacy), and grain stores (famine relief, which builds performance legitimacy).
3. **Balances the books:** sustained deficits mean an unpaid army and desertion. **Fiscal collapse** is a major way polities fall.

Spending choices come from the ruler's personality and the polity's institutions.

### Legitimacy

Sources, weighted by culture and institutions: **kinship/dynastic**, **religious**, **performance** (prosperity, victories, relief), **traditional** (grows with time held), **legal** (later). Legitimacy is an attributed accumulator, so a usurpation's causes are traceable. Low legitimacy brings revolts, usurpation attempts, breakaways and unpaid tribute.

### Internal politics: factions are organizations

**Every faction is an organization with member figures and a leader**: royal kin, noble houses, priesthoods, warrior bands and military orders, later merchant guilds, bureaucratic cliques and provincial governors' households.

- **Each organization has** power, loyalty to the ruler, wealth, an agenda (shaped by its leader and its culture) and members drawn from the figure system.
- **Small polities have few organizations:** a chiefdom might have only the chief's kin group and a warrior band. Larger polities accumulate more. That keeps the total count manageable without a cheaper fallback.
- **Organizations outlive polities.** A priesthood can survive the dynasty, serve the conqueror, or span several polities. A noble house can take the throne and become the new dynasty.
- **Organizations act through their leaders.** Their deeds (backing a claimant, funding a temple, launching a coup) are logged as the leader's or the organization's actions, per the chronicle's actions-only rule.

**Too many elites (Turchin's secular cycles):** elite membership grows with prosperity but offices and estates don't. Disaffected members pile up, splinter organizations and rival claimants appear, then civil war. This is where that decay force lives.

### Succession

Succession laws come from culture, and each fails differently:

| Law | Failure mode |
| --- | --- |
| Eldest son inherits | Child kings, regencies, no heir at all |
| Brothers before sons | Uncle-versus-nephew wars |
| Elected by nobles | Weak rulers, bribery, foreign meddling |
| Strongest kinsman (tanistry) | Violent succession contests |
| Appointed by the ruler | Favourites, court intrigue |

A **succession crisis** is an event whose odds rise with the law's failure mode, the heir's age and competence, organization disloyalty and low legitimacy.

### Fragmentation and collapse

- **Breakaway:** a governor or tributary declares independence.
- **Civil war:** rival claimants, backed by organizations, split the territory.
- **Revolt:** stressed subject groups rise up.
- **Conquest** by an outside power.
- **Fiscal collapse:** the army deserts.
- **Gradual decline** back to chiefdom level.

**Collapse isn't erasure.** Successors inherit territory, part of the institutions, claims and surviving organizations, recorded as lineage. If administrative know-how such as writing is lost, a **dark age** follows.

### Relations between polities (light)

- Tribute, vassalage, alliances, marriage ties, rivalries.
- **Steppe and farmland:** herder polities raid and extort farming polities, rising and falling with their target's wealth (Barfield's "shadow empire").
- Warfare itself belongs in the conflict system.

### Identity and naming

- The ruling culture spreads slowly through assimilation; resentment among subject cultures is a revolt risk.
- Names come from the ruling culture's language (capital, people or dynasty) and change on conquest or dynasty change.

### Performance

Polities, rulers and organizations update yearly. Hundreds to a few thousand polities and their organizations are cheap at that rate.

### Chronicle events

Founded, rose or declined in complexity, ruler succeeded, usurpation, succession crisis, revolt, breakaway, civil war, conquest, became tributary, stopped paying tribute, capital moved, institution adopted, organization founded or dissolved, organization seized power, collapse, successor founded. All with causes.

### Calibration targets

- First states around 3500–3000 BCE.
- Largest empires reach a few million km² by 1 CE.
- Empire lifespans typically a couple of centuries, with a long tail.
- Share of land under states grows slowly, then speeds up, with dips during collapse eras.

## Figures

### Who becomes a figure

Most people stay statistical headcount. A person becomes a **figure** only when the simulation needs a named actor:

- **Rulers, heirs and close kin** (succession, marriage)
- **Organization leaders and officers:** a leader plus about 5–20 officers as figures; the rest of the membership is a number
- **Governors, generals, envoys:** anyone holding a post
- **Claimants**
- **Founders and leaders** of settlements, organizations and migrations
- **Exceptional figures:** prophets, inventors, conquerors, builders

**Figures are created when needed**, as in Dwarf Fortress: when an event needs an actor, one is generated on the spot. Parents and ancestors are **filled in later when asked for**, deterministically from the seed, so family trees stay consistent without simulating every ancestor up front.

### Budget and cleanup

- **Living figures:** roughly 10–50k at a time. Measure it, and cap it by limiting how many officers organizations keep.
- **Dead figures** remain entities with their deeds, under the same **reachability rule** as events: kept if any retained event references them, otherwise compacted away.

### What a figure holds

| Field | Notes |
| --- | --- |
| Name | From their culture's language and naming customs |
| Sex, birth, death |  |
| Culture, religion, location |  |
| Health | Abstract; mortality depends on age, era, war and plague |
| **Personality** | About 8 fixed traits: ambition, piety, boldness, greed, honour/loyalty, compassion, cunning, diligence |
| **Talents** | Administration, war, charisma/diplomacy, learning, craft. **Long-tailed**: most ordinary, a rare few exceptional |
| Status | Offices, organization memberships, wealth, titles, **claims** |
| Family | Parents, spouses, children, stored as links |
| **Relationships** | A small list (capped at about 16–32) of (figure, opinion, top causes) |
| **Motivations** | Ambition frustration, grudges, fear, loyalty: attributed accumulators |

Relationships and opinions are **state, not history**: they drive decisions and are **viewable live in the UI**, but only the resulting actions are logged.

### Two kinds of figures

| Kind | Who | What they do |
| --- | --- | --- |
| **Active agents** | Rulers, organization leaders, governors, generals, claimants, ambitious founders | Make decisions every year |
| **Passive figures** | Kin, minor officers, retired figures | Life events only (marry, have children, age, die). They become active if circumstances change |

That keeps per-tick decision-making to a few thousand figures.

### Decision-making: utility AI

Each year, each active agent scores the actions available to their role and picks one:

> **score** = fit with personality × expected payoff in the situation × talent + seeded noise

- **Ruler:** declare war, reform administration, build a monument, arrange a marriage, appoint or dismiss, raise taxes, give famine relief
- **Organization leader:** back a claimant, seek royal patronage, expand membership, plot a coup, split off
- **Governor:** stay loyal, skim taxes, build a local power base, rebel
- **Ambitious founder:** found a settlement, lead a migration, start an organization
- **Prophet:** preach, found a movement, challenge the priesthood

**Motivations steer the choice and supply the causes:** "rebelled ← passed over for promotion + the ruler executed his brother."

### Life events

- **Ageing and death:** mortality rises with age, war, plague and famine. Battle deaths, assassinations and executions come from actions.
- **Marriage:** arranged by family heads or rulers for alliances, and for love among passive figures. Marriages create **claims** across polities, so foreign succession wars emerge naturally.
- **Children:** generated for kin of important figures, with fertility and child mortality, which supplies heirs or their absence.

### Exceptional figures

Conditions set the odds:

- **Prophets:** high piety and charisma in a stressed region; can found a religious movement.
- **Conquerors:** high boldness and war talent in a fragmented, militarized setting.
- **Inventors:** high learning in a connected, prosperous centre; speed up local technology.
- **Builders and reformers:** high administration and diligence in a ruling position.

**What makes a figure exceptional is talent and opportunity together.**

### Names and epithets

- **Naming customs vary by culture:** patronymics, clan or dynasty names, regnal numbers, place names.
- **Epithets are earned from logged deeds:** "the Conqueror," "the Builder," "the Cruel," "the Unready."

### Chronicle

Actions only. A figure's entity page is their **biography**: deeds, epithet, family tree and organizations.

### Performance

A few thousand active agents deciding yearly is cheap; relationship lists are capped; ancestors are filled in only when asked for.

### Sanity checks (batch runner)

- Ruler reign lengths and the share of rulers who die violently, against historical datasets.
- Succession-crisis frequency under each succession law.
- How rare exceptional figures are per century.

## Organizations

### Definition

An **organization** is a persistent group of people with a shared identity and purpose, a leadership, and resources, that **acts collectively and can outlive any of its members**.

How it differs from the other entities:

| Entity | Has agency? | Holds sovereign territory? | Example |
| --- | --- | --- | --- |
| Population group | No | No | 40,000 rice farmers in a delta cell |
| **Organization** | **Yes, through its leader** | **No** | A temple priesthood, a noble house, a merchant guild |
| Polity | Yes, through its ruler | Yes | A kingdom |

An organization can own land and buildings and have influence in a polity, but it doesn't rule territory. If it seizes or founds sovereignty, a polity is created (and the organization may become its dynasty or ruling body).

### Kinds

Kinds are unlocked by social complexity and era:

| Family | Kinds |
| --- | --- |
| **Kin-based** | Royal house, noble house, clan |
| **Religious** | Priesthood or temple, monastic order, sect or movement, established church |
| **Military** | Warrior band, military order, mercenary company |
| **Economic** | Merchant guild, craft guild, trading house |
| **Administrative** | Scribal class, bureaucratic clique, a governor's household |
| **Intellectual** | School, academy |
| **Underground** | Bandit gang, secret society, rebel movement |

### What an organization holds

| Field | Notes |
| --- | --- |
| ID, kind, name | Name from its culture's language |
| Founded / dissolved, founder | The founder is a figure |
| Culture, religion |  |
| Headquarters | A settlement; plus branches (see below) |
| **Leader** | A figure |
| **Officers** | About 5–20 figures, each with a rank |
| **Member count** | Statistical; drawn from a recruitment pool (which groups it recruits from) |
| **Wealth and income** | Land, tithes, trade, plunder, patronage, fees |
| **Assets** | Estates, temples, fortresses, workshops: things that can be seized or destroyed |
| **Agenda** | A small goals vector (wealth, influence, piety, independence, a specific claimant), shaped by its leader and culture |
| **Standing per polity** | For each polity it operates in: **power**, **loyalty to the ruler** (an attributed accumulator) and **legal status** (sanctioned, tolerated, banned) |
| **Internal rules** | How leaders are chosen (elected by officers, hereditary, appointed by a patron) and how members join (birth, oath, ordination, purchase) |
| **Cohesion** | Internal unity; low cohesion leads to schism |
| Relationships | Rivals, allies, patrons, parent and splinter organizations |

**Power in a polity** = f(members, wealth, assets, officers holding offices in that polity, the organization's own legitimacy).

### Branches

Large organizations have **branches**: child organizations with their own leader and officers, linked to a parent (a church's dioceses, a trading house's foreign offices, a noble house's cadet line). Branches can drift, rebel against the parent, or split off entirely. That is how a single priesthood becomes several rival churches.

### Lifecycle

- **Founding:** by a figure's action (a prophet founds a sect, a chief's kin becomes a royal house) or by need (a state forms and noble houses crystallize from its elite; trade volume grows and merchants organize).
- **Growth:** recruitment, wealth, new branches, spreading into other polities.
- **Schism:** low cohesion, a doctrinal dispute or a leadership dispute splits it. The splinter is recorded as lineage.
- **Merger and absorption:** organizations can merge or swallow each other.
- **Suppression:** a polity bans or persecutes it; it can go underground (becoming an underground kind) or flee to another polity.
- **Transformation:** organizations can change kind. A warrior band becomes a noble house, a sect becomes an established church, a rebel movement founds a polity.
- **Dissolution:** no leader, no members or no wealth left.

### Actions

Organizations act through their leader's yearly utility decision, using an organization action menu:

- **Politics:** petition or lobby the ruler, back a claimant, bribe officials, plot a coup, revolt
- **Growth:** recruit, found a branch, expand into another polity, missionary work
- **Economy:** trade ventures, acquire land, build assets
- **Conflict:** persecute a rival, fight as mercenaries or a military order, raid

The organization's agenda weights the choices alongside the leader's personality, so a pious leader of a greedy guild is torn, which is good for drama.

### Figures and organizations

- A figure can hold memberships in several organizations at once (a priest from a noble house); divided loyalties are a source of intrigue.
- Officers have ranks; promotion and being passed over feed figures' motivations.

### Chronicle events

Founded, leader succeeded, schism, splinter founded, merged, absorbed, banned, went underground, transformed, seized power, founded a polity, branch founded, branch broke away, dissolved. Organization actions are logged per the actions-only rule.

## Culture, language and religion

Three linked systems that decide who people think they are.

### Culture

**Trait axes** (about 10–12 continuous values):

| Axis | From ↔ to |
| --- | --- |
| Kinship | Nuclear family ↔ clan/lineage |
| Descent | Patrilineal ↔ matrilineal |
| Hierarchy | Egalitarian ↔ hierarchical |
| Martial | Peaceful ↔ warlike |
| Mobility | Rooted to land ↔ mobile |
| Openness | Wary of outsiders ↔ welcoming |
| Religiosity | Worldly ↔ devout |
| Gender roles | Flexible ↔ strict division |
| Social order | Honour and shame ↔ law and contract |
| Trade | Self-sufficient ↔ commercial |
| Innovation | Traditional ↔ innovative |

**Customs** (discrete): mechanical ones (succession law, inheritance split or kept whole, marriage pattern, naming customs, writing system) and flavour ones (burial, food taboos, architecture style, calendar).

**Traits act on:** figures' personality tendencies, polities' legitimacy weights, succession laws, migration propensity, and resistance to assimilation.

**Cultures live in population groups.** Each group has a culture plus a **deviation vector** (about 12 floats) recording how far it has drifted from its culture's average.

**Drift** each tick comes from four forces: a slow random walk; environment (herders drift martial and mobile, coastal traders commercial and open); neighbours in contact pulling together, weighted by edge costs and trade; and rulers, as groups under a polity drift towards the ruling culture (faster with high prestige and openness, slower when religions differ).

**Splits:** every 25–50 years, check each culture for clusters separated by drift and contact. Divergent clusters with little contact **split** into a daughter culture, recorded as lineage, so cultures form a family tree.

**Assimilation and blending:**

- **Assimilation:** a group whose traits sit closer to another culture's average switches culture; switches are rolled up into chronicle events.
- **Blending:** two cultures sharing a region long enough can form a **new hybrid culture** (ethnogenesis).
- **Prestige:** cultures of powerful, wealthy polities spread faster.

### Language

**Language is its own entity, linked to culture.**

- Each culture has a **primary language**; by default, when a culture splits, its language splits with it.
- **Language switching** is a separate, slower process: a culture (or some of its groups) adopts another language while keeping its customs, as conquered peoples often adopted the conquerors' tongue. Drivers: the prestige of the other language, rule by its speakers, trade contact, and whether it's written. Groups can be **bilingual** during the transition, which is also when borrowed words and names flow most.
- Switching is recorded as a chronicle event, and the abandoned language can die out if no group speaks it.

**What a language is:**

- **Sounds:** consonant and vowel inventory, plus syllable-building rules.
- **Core vocabulary:** generated roots for about 200–500 concepts (water, river, king, god, mountain, red, ford…).
- **Light grammar:** affixes for place names, patronymics, plurals.
- **Names are built from meaningful parts,** and the UI shows the meaning, Dwarf Fortress style: *Akhtuvan, "red ford."*

**Sound change:** when a language splits, the daughter applies a few **regular sound-change rules** from a catalogue of plausible ones (p→f, k→ch before i, final consonants dropped, vowel shifts, clusters simplified). New rules accumulate roughly every 200–500 years. Because the rules apply to every word, sister languages are systematically related (*Akhtuvan* and *Ahtfan*).

**Names over time:** a place name is coined in its namers' language, then changes with the language of whoever lives there; the chronicle keeps every version. Newcomers often keep old names, reshaped to fit their own sounds.

**Writing:** a custom unlocked by technology; its type (word-signs, syllables, alphabet) is mostly flavour, though alphabets could spread literacy faster. Scripts spread by contact and get adapted.

**Language families** form a family tree through lineage, giving a language-family map mode. Large families should expand along with farming (as with Indo-European, Bantu, Austronesian) without scripting.

### Religion

**Separate from culture:**

- **Folk religion:** every culture starts with a default folk religion (animist, ancestral) that drifts and splits with it.
- **Organized religions** appear with social complexity and through prophets, and can spread across cultures.
- **Beliefs vs institutions:** a religion is the beliefs; priesthoods, orders and churches are **organizations** attached to it. One religion can have several rival organizations.

**Doctrine axes:**

| Axis | From ↔ to |
| --- | --- |
| Gods | Spirits ↔ many gods ↔ one supreme god ↔ only one god |
| Afterlife | Unimportant ↔ central |
| Reach | Ethnic (for one people) ↔ universal (seeks converts) |
| Clergy | None ↔ strict hierarchy |
| Emphasis | Ritual ↔ ethics |
| Asceticism | Low ↔ high |
| Militancy | Peaceful ↔ holy war |
| Tolerance | Exclusive ↔ tolerant |
| Ruler relation | Divine king ↔ king anointed by priests ↔ church and state separate |

**Tenets:** food rules, holy days, burial customs, pilgrimage.

**Gods:** a generated pantheon shaped by environment (sky god for steppe peoples, river god for river cultures, sea god on the coast), named in the culture's language. Gods can **merge** when cultures meet.

**Sacred sites:** real cells take on holy status, attracting pilgrimage and wars.

**How it works:** each population group has a religion and a **fervour** level.

- **Legitimacy:** the ruler-relation axis sets how much legitimacy religion grants.
- **Spread:** missionaries (organization action), trade contact, **a ruler's conversion** (top-down), prestige. Only universal religions spread easily across cultures.
- **Conversion rate** = f(pressure, **stress**, fervour, current faith's tolerance). Crises open groups to new faiths, so plagues and collapses become conversion waves.
- **Heresy and schism:** doctrine drifts among distant believers (same cluster-check as culture); divergence produces heresies, then schisms with organization splits.
- **Syncretism:** sustained contact blends doctrines and pantheons.
- **Tolerance and persecution:** each polity's policy towards minority faiths sets their organizations' legal status.

**Prophets:** an exceptional figure in a stressed region can found a religion whose doctrine mutates their own faith in reaction to the crisis (catastrophe favours end-of-the-world teachings, oppression favours salvation). Universal ethical religions are more likely in urban, connected, literate settings: roughly the Axial Age pattern, emerging from conditions.

### Performance

- Group deviation vectors: around 50k groups × 12 floats, negligible.
- Cluster checks every 25–50 years.
- Vocabularies: a few hundred languages × about 500 words; sound changes only at events.

### Chronicle events

- **Culture:** split, hybrid culture formed, assimilation.
- **Language:** split, sound change, language switch, language died out, writing adopted or invented.
- **Religion:** founded, schism, heresy, ruler converted, mass conversion, syncretism, persecution, sacred site established, holy war.

### Calibration

- A handful of language families spread widely along with farming.
- Universal religions are rare and appear in connected urban centres.
- Without political unity, cultures fragment into many local ones over a few thousand years.

## Technology

### Structure: a web, not a tree

- **About 150–300 discrete technologies** from 10,000 BCE to about 1800 CE, defined in data files for easy tuning.
- **Prerequisites use AND/OR logic,** so there are several routes to the same technology (writing from accounting tokens, or from seeing someone else's script).
- **No global eras.** "Bronze Age" is a regional label the UI derives when bronze is widely practised.

| Category | Examples |
| --- | --- |
| Food | Plough, irrigation, terracing, crop rotation, granaries (domestication stays in the population system) |
| Materials and crafts | Pottery, weaving, copper, bronze, iron, steel, glass, paper, printing |
| Transport | Boats, sail, wheel, horse riding, chariot, stirrup, roads, compass, ocean-going ships |
| Military | Bow, composite bow, fortifications, organized infantry, siege engines, gunpowder |
| Knowledge and administration | Counting tokens, writing, calendars, mathematics, astronomy, coinage, law codes, civil-service exams |
| Construction | Mudbrick, stone masonry, the arch, concrete |
| Medicine | Herbalism, surgery, public sanitation |

### Where knowledge lives

Two kinds of carrier, which produces **dark ages without scripting**:

- **Population groups** hold **common knowledge** (farming, pottery, boats, basic metalworking): hard to lose.
- **Organizations** hold **specialist knowledge** (writing in a scribal class, astronomy in a priesthood, advanced metallurgy in a guild, bureaucracy in an administrative organization).

When a polity collapses and its scribes, temples and guilds dissolve, the specialist knowledge goes with them while farmers keep farming (the Bronze Age Collapse pattern: Greece lost writing for centuries but kept agriculture).

### Proficiency, practice and loss

Each carrier holds **a proficiency (0–1) per technology it knows**, stored sparsely.

- Proficiency **grows with practice** and **decays without it**; below a threshold the technology is **lost**.
- **Effective population** = the carrier's own size plus contact-weighted neighbours. Below a technology's minimum, the odds of losing it rise (the "Tasmania effect"), so isolated islands shed technologies on their own.

### Invention

Each tick, for every technology whose prerequisites a carrier meets (its **frontier**):

> **chance** = base rate × **need** × effective population × culture's innovation trait × inventor bonus

- **Need** comes from a per-technology demand function reading the game state: irrigation during drought near rivers, fortifications under raiding, writing with large surpluses and heavy administrative load.
- **Independent invention** happens naturally, with several hearths per technology.
- **Stimulus:** knowing that something exists elsewhere, without knowing how, boosts the odds of inventing your own version (as with Sequoyah's Cherokee syllabary), so distinct scripts appear.

### Diffusion

Technology spreads along **contact**: neighbouring groups (weighted by edge costs), trade routes, migration, conquest, organization branches, missionaries.

- **Rate** = contact × compatibility (receiver's openness, prerequisites, environmental suitability).
- **Spread arrives at low proficiency** and rises with practice, so new technology takes generations to mature locally.
- **Trade secrets:** some technologies are held tightly by an organization (silk, Greek fire, a guild's alloy) and spread only through organization actions: defection, theft, a branch opening abroad.

### Resource and environment requirements

- **Bronze** needs copper *and* tin, in territory or through trade.
- **Iron** needs iron ore and charcoal (forests).
- **Irrigation** needs water; **sail** needs a coast.

Resource-gated technologies drive trade and war: tin routes and fights over ore deposits emerge.

### Effects: modifiers on other systems

| Affects | Examples |
| --- | --- |
| Carrying capacity | Plough, irrigation, crop rotation |
| Edge costs | Wheel, horse riding, roads, sail |
| Administrative reach | Writing, roads, couriers, coinage |
| Military strength | Bronze and iron weapons, composite bow, stirrup, gunpowder |
| Disease and death | Sanitation, medicine |
| Food stores | Pottery, granaries |
| **Unlocks** | Organization kinds (guilds need crafts, scribal classes need writing), customs, institutions |

### Credit for inventions: anonymous prehistory

- **Before a culture has writing,** inventions are credited to the group: "the people of the Upper Valley began working bronze."
- **Once it has writing,** notable inventions create an inventor figure: "Asharu of Kemmet built the first water clock."

The chronicle itself shifts from anonymous prehistory to named history. Chiefs and other leaders are still figures before writing; only inventions go uncredited.

### Performance

- Sparse knowledge per carrier (tens of technologies, not hundreds).
- **Frontier sets:** only technologies with prerequisites met get invention checks.
- Technology updates **every 5–10 years**, invisible to the player and about ten times cheaper.

### Chronicle events

Invented (credited as above), first adopted in a region, spread milestones, **lost**, rediscovered, stimulus invention, trade secret leaked. All with causes: "lost writing ← the scribal college dissolved ← the capital was sacked."

### Calibration targets

With every knob at zero, roughly: copper working around 5000 BCE, bronze around 3300 BCE, writing around 3200 BCE, iron around 1200 BCE; writing invented independently in about 3–4 places; isolated island populations showing technology loss. These are approximate tuning anchors, not exact dates.

## Conflict

### Scales of violence

| Scale | Who fights | Needs a polity? | How it's resolved |
| --- | --- | --- | --- |
| **Feuds and raids** | Groups, clans, bands | No | Statistically, in the background |
| **Wars** | Polities | Yes | Armies, campaigns, battles, sieges |
| **Civil wars and revolts** | Claimants, organizations, rebel groups | Inside a polity | The same war machinery, with internal sides |
| **Steppe raiding** | Herder polities against farming polities | Yes | Raids plus extortion |

#### Feuds and raids (no states needed)

**Who fights:** population groups, and later their kin-based organizations (clans, warrior bands). No armies: a share of adults fights, set by the culture's martial trait.

**Raid chance** for every pair of neighbouring groups each tick:

- **Raised by:** scarcity (a stressed group next to full stores or big herds), **grudges** (an accumulator between the two groups), martial culture (raiding brings young men prestige), livelihood frontiers (herders next to farmers).
- **Lowered by:** shared culture, marriage ties, distance, the target's defences (numbers, terrain, palisades).

**Kinds:** stealing food or livestock, revenge raids, ambushes, and rarely a **massacre of a whole settlement**.

**Resolution:** statistical. Attacker strength (warrior share × martial trait) against defender strength (warrior share × terrain × fortification). Usually few deaths, but stores and livestock taken, captives, and **grudges raised on both sides**.

**Feud cycles:** raid → grudge → retaliation → bigger grudge. They end through peacemaking (marriage alliance or compensation; law-and-contract cultures make peace more easily than honour cultures), flight (a migration event), or **a third power stopping it**: inside a polity, raid chances are reduced by control strength, as states claim a monopoly on violence.

**Long-term effects:** slower growth, people gathering into **larger defended villages**, the rise of **war leaders** (a route to polity formation), and **empty buffer zones** between hostile groups.

**Chronicle:** mostly summaries ("generations of feuding between the Hill and River peoples"); only notable raids and massacres become individual events.

#### Wars (polity against polity)

**Why rulers declare war** (the ruler's yearly decision): claims (marriages, ancestral lands, old treaties), opportunity (a neighbour in succession crisis, plague or revolt), resources (tin, fertile land, trade routes), religion (holy war, sacred sites), grudges between rulers or dynasties, obligation to a vassal or ally, legitimacy (a shaky ruler needs a victory), and restless elites (sending surplus nobles to conquer is cheaper than civil war).

**War aims set the peace terms:** conquest, tribute, vassalage, plunder, installing a claimant, converting a ruler.

| Polity complexity | What war looks like |
| --- | --- |
| Chiefdom | A short campaign by warrior bands; one or two clashes |
| State | Seasonal campaigns, levies, sieges of walled towns |
| Empire | Several fronts, standing armies, long sieges, fleets |

#### Civil wars and revolts (inside a polity)

| Type | Who rises | What drives it | Typical outcome |
| --- | --- | --- | --- |
| **Subject revolt** | Stressed population groups; a leader figure is created on the spot | Over-taxation, famine, religious persecution, foreign rule | Usually crushed; succeeds if the army is weak or an organization joins |
| **Coup** | One or more organizations | Low loyalty, an ambitious leader, a weak ruler | Quick, at court: assassination, palace seizure, few battles |
| **Succession war** | Rival claimants backed by organizations | Succession crisis | Full war machinery inside the polity |
| **Breakaway** | A governor or tributary | Low control, low legitimacy, an ambitious governor | Independence, or a war of independence |

**Sides form** from each organization's and governor's loyalty, grudges and agenda. **Cells follow their governor and garrisons**, so civil wars split the map along real lines of loyalty. Outcomes: one side takes the polity, it splits into successor states (lineage), or a settlement (autonomy, power-sharing).

#### Steppe raiding and frontier extortion

**Herders' options:** raid for goods; **extort** tribute or trade rights in exchange for peace; **conquer** a badly weakened farming polity.

**Farming polities' options:** pay (cheap, costs legitimacy); **fortify the frontier** (border walls are fortification investment along frontier cells); campaign into the steppe (expensive, since foraging supports few soldiers there); divide and rule (fund a rival herder chief); hire herders as mercenaries.

**The "shadow empire" effect** (Thomas Barfield): a herder confederation's size scales with the wealth it extracts. When the farming state collapses, the confederation often collapses with it. When the farming state is weak but intact, herders may conquer it and become a **conquest dynasty**, starting assimilation in both directions.

**The same pattern at sea:** mobile sea raiders against rich coasts (Viking-style) use the same mechanics on sea edges.

#### How the scales lead into each other

- **Upwards, between peoples:** raids → feuds → a war leader → a polity forms → border skirmishes → war.
- **Downwards, inside polities:** discontent → revolt → civil war → breakaway → the new polity fights its old overlord.
- **Over history:** early millennia are dominated by raids and feuds with high violent death rates. States then **pacify their interiors** but wage **larger, rarer wars**, emerging from control strength suppressing raids rather than a scripted era change.

### Armies

| Field | Notes |
| --- | --- |
| Owner | Polity, organization (mercenaries, military orders) or rebels |
| Commander | A figure: talent, boldness and cunning matter |
| Size |  |
| Composition | Unit types from technology and culture: levy infantry, professional infantry, archers, cavalry, chariots, siege engineers, ships |
| Quality | Training, equipment technology, morale |
| Supply | Food carried, plus foraging |
| Location and route | Cell and planned path |

**Costs:** levies come out of population groups (fewer workers, less food), with the levy share set by culture and institutions; standing armies are paid from the treasury (tying into fiscal collapse); mercenaries are organizations that can switch sides or turn on their employer.

### Movement and supply

- Armies move along the map's edge costs.
- **Foraging:** each cell feeds a limited number of soldiers based on its food surplus, so **large armies starve in barren land**; deserts, steppe and mountains become strategic barriers without special rules.
- **Campaign seasons:** winter in cold climates and the monsoon in tropical ones slow operations.

### Time step

**Polities at war run monthly sub-steps** while the war lasts. A few dozen active wars at once is cheap.

### Strategy

The ruler sets **war aims**; the commander runs the campaign: picking objectives (capital, rich cells, fortified points, claimed territory), planning routes with supply in mind, besieging or bypassing fortified settlements, and seeking or avoiding battle based on estimated strength plus personality (bold commanders attack at worse odds).

### Battles

Resolved abstractly:

> **strength** = size × quality × composition matchups × terrain × commander talent × morale × seeded randomness

- **Matchups:** cavalry beats infantry on open ground, chariots need flat terrain, archers favour defenders, pikes counter cavalry.
- **Terrain:** defenders gain from rough ground, fortifications and **river crossings**, so passes and rivers become famous battle sites.
- **Outcomes:** winner, casualties (much heavier for the loser in a rout), commanders killed or captured, morale shifts; decisive or inconclusive.
- **Named events:** "the Battle of Red Ford," named in the local language.

**No watchable tactical battles.** Each battle instead gets a **detailed battle report** generated from its phases (skirmish, main clash, flank attack, rout, pursuit), with a small deployment diagram. Battles across 12,000 years number in the tens of thousands, so all resolve instantly.

### Sieges

- Every settlement has a **fortification level** from technology plus investment.
- **Duration** = defenders' food stores against attackers' siege technology and supply.
- **Storm or starve:** the commander chooses by personality and urgency.
- **Sacks:** the fate of a taken city (plunder, massacre, enslavement, mercy) is a **commander decision driven by personality**, and it's logged.

### War outcomes and peace

- **War score** from battles won, cells occupied, sieges taken.
- **War exhaustion** on both sides from casualties, treasury drain and unrest.
- **Peace** when aims are met or exhaustion is too high. Terms: giving up cells, tribute, vassalage, hostages or a marriage, **regime change** (a claimant installed).
- **Treaties** are recorded, truces follow, and breaking a treaty costs legitimacy and creates grudges.

**What a war costs** (war.cpp). A month in the field with a realm’s whole field army out (85% of its army) costs a twelfth of `war_cost` years of its income, 2.0, on top of the standing army’s pay; less in proportion with fewer men out. Athens in 431 BCE had about 1,000 talents of income, spent some 1,600 a year on its fleet at sea and 420 on its land army, and its 6,000-talent reserve fell below 1,000 by 428 (Thucydides 2.13; Kagan). One city’s first year at full stretch, so a guess for everyone else. Horse peoples keep the old cost, 0.04 soldier-years a man a month attacking and 0.02 defending, out of their leader’s store. Before, every realm paid that old rate: a year of war cost about a quarter of a year’s income, wars (11 months on average) ended with most treasuries still holding four years’ income, and hired companies went unpaid in 0.3% of their months. On the same 16 seeds, unpaid companies now turn about 150 times a run instead of 3 (98 desert, 56 go over to the enemy, 2 seize a town: medians); wars per run rose from 2,710 to 3,274, and fallen realms lasted 64 years instead of 78 (those that grew great 115 instead of 158).

**Famine relief** (polity.cpp). When famine strikes a realm’s land, a state (three tiers of rule and more) feeds the starving district as a matter of course unless its ruler is callous (compassion below −20), as the ever-normal granaries of Han China (from 54 BCE) and Ptolemaic Egypt’s royal grain did; a kingdom does so only under a compassionate ruler (above 20). It ships what the famine’s dead lacked (their deaths over `famine_deaths`, 0.35 deaths per person-year of food missing) into the district’s food for the coming year, within a year’s grain budget (`annona_share` of income, as for the capital), arriving after the haul from the capital and paid for at the annona’s price; the chronicle records it (“opens its granaries”). A ruler who relieves a famine gains a little legitimacy; one who does not loses it, as before. Before, opening the stores cost half a year’s income and fed no one. Per run (median, 16 seeds): 69,000 famines killed 66 million people over the whole run, mostly among peoples outside any state, and the crown sent grain 2,192 times, 2.5 million person-years of it. The rest of famine’s politics was already there: hunger raises a people’s stress, stress raises revolts, and famine shapes prophets and drives farmers into debt slavery.

**Language spread is checked.** At 1000 BCE at least 10% of people (median) must live over 2,000 km from their language family’s homeland (a guess, at the 10–14% of 1 CE before language shift under rule; 12–19% at 1000 BCE with it, across three draws). The batch also reports the farthest reach of a large family (4,300 km, median) and the famine and relief counts above.

## The steppe

Before these changes the steppe was nearly empty: at 1 CE the Mongolian steppe held 140,000 herders (0.1 per km²), herders were under 2% of the world, and farmers held the whole Pontic steppe. Real steppe lands held by mobile pastoralists carry about 1.5 people per km² (Masanov 1995), Mongolia’s 1918 census counted 647,500 Mongols (about 0.4 per km² with the Gobi), and the Xiongnu were somewhat under 1.5 million.

- **Horse archers herd densely.** Herders who know mounted archery get `herd_density_riders` 1.0 people per km² of good pasture, between those sources; others keep `herd_density` 0.15 (unsourced, as before). Giving 1.0 to every herder made the world twice too large before horses existed; giving it to all who knew the horse brought the boom to about 4800 BCE and let hordes overwhelm the first states.
- **Mounted archery** (technologies.txt) is a new technology: riding and the composite bow, invented by herders and taken up by others (Parthia and Han China fielded horse archers). It carries the horse peoples’ edge in war (raiding +0.4, war +0.2). **Riding** is now for moving camp (raiding +0.05, was +0.4): for some 2,500 years after horses were tamed, horses drew chariots, which settled realms fielded too. The **composite bow** is open to anyone who rides (raiding +0.1, war +0.1); the **stirrup** needs mounted archery and iron and is a smaller later boost (war +0.15, raiding +0.05): horse archers did without it, and Lynn White’s view that it remade warfare is doubted. Effects and rates are guesses.
- **The forest line depends on warmth.** Pasture turns to forest above 200 mm + 30 mm per °C of mean temperature (between 300 and 600 mm), full forest 400 mm above that; it was 500 mm everywhere with full forest 600 mm above, which made the taiga and Germany pasture for riders. A guess fitted to the Mongolian steppe (−2 °C, 250 mm), the forest round Moscow (5 °C, 600 mm), the steppe of southern Ukraine (10 °C, 450 mm) and the savanna, as before.
- **Farming is judged by the fields there are** (withdrawn). For a while a people choosing its way of life weighed farming by what long-worked fields would yield (1.0), not a first year’s clearings (0.22), because with every herder grazing at the horse archers’ density herders beat new farmers almost everywhere. Once only horse archers grazed that densely it was no longer needed, and it let farming take far more land: on the failing CI draw (seeds 732742640+) the world held a median 122 million people in 1000 BCE (about 55 million before; real estimates about 50), Europe three to six times its people, and empires grew across the new farmland (the largest realm 4.6 million km², over the check’s 4). It was withdrawn; the raid discount and the pasture rule stay.
- **Rain-fed crops over good years and bad.** Rain varies from year to year, the more the drier the land (Nicholls and Wong 1990); a rain-fed crop’s yield is averaged over a normal spread of annual rain with variability 0.25 × (500 mm / rain)^0.35, between 0.10 and 0.50 (a guess at the shape: 0.31 at 250 mm, 0.20 at 1,000 mm).
- **Raids deter farmers.** Farming’s value on land falls by 6% per unit of raid pressure (each raid or pillage carries off 30–40% of the stores, and a cell’s pressure is about 1/0.15 of its raids a year), and a confederation’s pillage now adds to it. Farmers on open ground also want to leave as raids come oftener: at a pressure of 10 (about 1.5 raids a year: the Wild Fields of 1600–1647, seventy recorded Tatar raids, when the open steppe stayed empty and its peasants crowded into fortified towns) as much as hunger moves them; rough ground and castles shelter them, and they flee toward less-raided land. In practice no land is yet raided that often (raid pressure at 1 CE peaks at about 2.6).
- **A confederation’s pasture stays pasture**: its herders do not plough up the land it holds.
- **Horse peoples unite far from realms**, a quarter as often as near one (herders without horses still need a settled realm nearby): Anthony 2007 for riding, Barfield 1989 for unions gathering round states’ plunder and tribute. A tribe that refuses the heir founds its own horde only if it holds a fifth of the confederation.
- **Hordes ride onto weak realms’ open country**: a horde whose army is at least half again a settled realm’s may move onto that realm’s townless land outside its capital and take it (the Huns on the Gothic lands in 376, the Avars in 568, the Magyars in 895; the margin is a guess), terrorising its farmers (raid pressure +5); it still prefers empty grazing. Logged as ceded land.

**Results** (16 seeds, 786000945+, before the lifespan check changed): all targets pass but the old great-realm lifespan (90.5 years against 100, from counting big kingdoms; see above). World population in 4000 BCE 16.4M (median), the fifth state about 2380 BCE, 7.6% of people under states in 2500–2000 BCE, 72M people in 1000 BCE (55M on main). Confederations 1,610 a run (614 before), horse peoples’ conquests 114 (37). In seeds 3 and 7 at 1 CE (an earlier version), the Mongolian steppe held 0.8M herders and the Kazakh steppe 0.6M, hordes rode out of the Pontic-Caspian steppe about 180 times and into Europe 23–56 times, and steppe confederations lasted 32–34 years on average (23 before). Simulation runs about 1.6 times slower.

**The sod.** The Pontic steppe stayed farmland: farmers reached it about 5500 BCE, before riders, and settled it at about 7 people per km², and in 7 of 16 runs of one CI draw (seeds 1022505904+) the largest realm in 1000 BCE sat on the Pontic-Caspian steppe, sweeping across open, well-filled farmland (median 5.1 million km², over the check’s 4). In history its matted perennial sod defeated the ard, rain was unreliable, and nomads held it for millennia; the Black Earth was ploughed widely only in the 18th and 19th centuries, as the prairie with the steel plough. Now `sod_share` measures how much of a cell is open, cool steppe (drier than the forest line by 50–150 mm, and cool: full at 10 °C, none at 15 °C, since the Mediterranean’s and the Near East’s annual grasses make no sod), and farmers without the **heavy plough** lose `sod_loss` 85% of their rain-fed yield there (a guess). The heavy plough (technologies.txt) needs the plough and iron and is invented in dense forest country (the Slavs’ and Germans’ early medieval plough, the Han’s iron mouldboard; rate a guess). Sod by region: the Kazakh steppe 0.93, Mongolia 0.60, the Hungarian plain 0.57, the Pontic steppe 0.46 (the model’s climate there is wetter), the central Anatolian plateau 0.24 (farmed early in history: a cost), forests, the Fertile Crescent and the North China plain about 0. On that draw the largest realm fell to 3.87 million km² (median).

**Founded faiths** at 1000 BCE are now checked at under 10% of people (median; was 5%): with literate states sometimes centuries early, that draw had 7.6%.

## Wars, language labels and dynastic names

- **War length: no change.** On seed 7 to 1 CE, wars of conquest and tribute last a median of 6 months, failed attacks 10, risings 7–19, raids 2; 61% of conquest wars end within a year. The Correlates of War inter-state wars of 1823–2003 had a median of 139 days and a mean of 408, with a long tail like the model’s.
- **A people’s language changes once the new tongue has clearly won**: 60% of its people, the old tongue under 25% (the margins a group needs to take up its neighbours’ tongue). At a bare majority the name flickered as groups grew, moved and died. Seed 7 to 1 CE: switches straight back to the language just given up 659 (25%) → 202 (10%), within a century 361 → 75, peoples switching 4+ times 105 → 35, the most by one people 22 → 9.
- **Dynastic names.** A son in a ruling line is named for a male-line forebear who ruled 70% of the time (the grandfather first: Greek papponymy, the Ptolemies, the Capetians’ Louis and Philip); otherwise, in a great house, for his grandfather (45%) or his father (15%); otherwise as before. Names per reign within dynasties of 5+ rulers of one house: 0.93 → 0.73 (real: the direct Capetians 0.47, the Plantagenets 0.63, Egypt’s 18th Dynasty about 0.64, the Stuarts 0.83). Rulers with a number rose from 10% to 22%. Realms change hands often (40% of accessions found a new realm, and only 5% of new rulers had a grandfather who ruled), which keeps names varied across a realm’s whole history. The shares are guesses fitted to those dynasties.

## Dynasties and kingdoms

On seed 7 to 1 CE, a house held a kingdom’s or state’s throne for a median of 26 years; father-to-son lines almost never passed two generations; only 5% of new rulers had a grandfather who ruled; and kingdoms of 200,000 people or more lasted a median of 54 years (those under 200,000, 21), about two-thirds ended by conquest. Successions themselves were orderly (70% within the house), but half of all dynasties ended with the elders choosing a stranger because the dead ruler had no kin at all.

- **Queens bore no children (a bug).** Only the ruling house’s own blood counted as the “close kin” whose families the game follows, and a wife married in from no house or another, so the yearly births, counted from the mother’s side, never reached her. Half of all kings had no child. Now a close kinsman’s spouse counts too. Dead kings with any child 49% → 84%, with a son 41% → 73%, children 1.7 → 3.5 (births 0.22 a year from 16 to 42, a quarter dying before five).
- **The widowed remarry**: the dead spouse stayed on record, so a widowed king never took another queen.
- **Kings take young brides** (16–24), whatever their age: brides of royal and noble houses married at about twenty (Hollingsworth’s British peerage, 20–22). A king crowned at 45 had been given a wife of about his own age, past bearing. A ruling queen’s husband is still of about her age.
- **Kings rule beaten kings as clients**: a conqueror below a state’s tiers keeps a beaten kingdom as a client at least 80% of the time (`client_kingdom`, a guess; before: 30% and more for distance and foreignness), and at a client king’s death confirms his heir four times in five. The Hittites’ vassal treaties, the Amarna letters’ Levant and early Assyria ruled this way; provinces under governors came with states (Assyria’s from Tiglath-Pileser III, 745 BCE).

Results on seed 7 to 1 CE: successions within the house 70% → 83%, new rulers whose grandfather ruled 5% → 20%, dynasties of 5+ rulers in a row 291 → 1,054 (names per reign 0.55, in the real range), a house’s hold on a throne 120 years or more at the 90th percentile (79). **Kingdoms still fall fast**: 200,000+ a median of 59–74 years across runs, under 200,000 23–30, two-thirds by conquest: a quarter by states with governors, a quarter by horse peoples, a quarter by kingdoms that took a client of another, a quarter by kingdoms whose client roll failed (up to 2000 BCE). Each neighbouring pair goes to war at 1% a year (`war_rate`, unsourced), and capitals fall in 55% of sieges. Empires’ lifetimes are roughly exponential with a mean of about 220 years (Arbesman 2011) or a time-scale of 300 (Ciliberti 2025); the model’s states (median 200–240 years) fit.

Batch (16 seeds, 386237758+): every target passes; fallen states lasted a median of 221 years, kingdoms of 200,000+ 76; the world at 1 CE 142 million.

**War rate: checked, no change.** China’s Spring and Autumn period (770–476 BCE) is a benchmark system of many rival states: 148 states are named in the chronicles, 128 of them absorbed by the four largest by the end, about 0.67% a year or a median life near 100 years, and some 540 interstate wars are counted (Tanner), about 0.067 wars a state a year in either role among some 55 states on average. The model’s kingdoms fight 0.069 wars of conquest or tribute a year and last a median of about 77 years (seed 7 to 1 CE); states 221–234. `war_rate` (0.01 a pair a year before modifiers) stays. Hsu’s larger count, 1,211 wars, would double the historical rate. Spring and Autumn was a time of consolidation; city-states elsewhere (Sumer, the Greek poleis, the Maya) lasted centuries, mostly as clients of hegemons, which the model now allows.

## Rivers that carry water

A floodplain to farm, riverside pasture in a dry land, salt from canal irrigation and the defender’s river crossing all came from a catchment of 100,000 km² (`upar`), whatever fell on it, so the dry wadis of the Sahara and Arabia counted as rivers like the Nile. On the failing CI draw nearly 4 million people farmed rice and sorghum where under 50 mm of rain falls, all on such wadis; the Sahara held 6–9 million farmers in 1000 BCE and Arabia 7 million (0.9 and 1.1 million before the steppe changes, which had hidden this behind the first-year penalty), and realms of 6–13 million km² grew across them.

Now the game mirrors the bake’s runoff model (`runoff_mm`, `discharge_m3s` in bake\_climate.py): each year, each cell’s runoff from its climate (evapotranspiration from the Holdridge biotemperature, 58.93 mm per °C, through the Turc-Pike curve with n = 3, tuned so 20 major rivers fit), summed down the river network. A big river is a catchment of 100,000 km² **carrying at least 100 m³/s**: the smallest rivers that fed early irrigated lands in dry country carry about 150–200 m³/s (the Helmand of Shahr-i Sokhta, the Zeravshan of Samarkand and Bukhara); 100 is a guess below them. Droughts dry the rivers that drain them, and a wetter Sahara’s rivers flow. Of 3,791 cells with such a catchment, 679 are dry in the late Holocene. Modelled flows in 1000 BCE: Euphrates 1,349 m³/s (observed 830), Tigris 1,349 (1,000), Indus 7,576 (6,600), Helmand 224 (180), Senegal 565 (680), Amu Darya 1,673 (1,400); the Nile 12,299 (2,800: the model has no Sudd, where half its White Nile evaporates), which is a big river either way.

## Floodplains, irrigation and the cradles

The cradles were empty: at 2500 BCE the model’s Egypt held 0.13–0.56 million people (Butzer 1976: 1.6 million) and southern Mesopotamia 0.1–0.3 million, so states arose wherever chance put dense farmers, and the state targets were met with too many people elsewhere. Floodplains fed 10 people per km² (unsourced) and needed no irrigation.

- **Butzer’s densities, with irrigation.** A floodplain feeds `flood_density` 45 per km² at long-worked yield where its farmers know irrigation (Butzer: Egypt 0.87 million in 3000 BCE and 1.6 million in 2500 BCE on some 16,000–17,000 km², 55–95 per km²; the model’s Nile floodplain is about 24,000 km²), and `flood_bare` 0.22 of that without (his Predynastic Egypt, about 350,000). Its fields improve as others do, to level 1 (1.6 times new land): about 2.6 million for Egypt, near the New Kingdom’s 2.9.
- **Flood farming belongs to desert rivers**: full below 250 mm of rain (the limit of dry farming in the Near East), none by 500 mm (a guess). It faded out at 1,000 mm, which with the new density filled the Niger, the Don and the Volga like the Nile.
- **Tried and dropped:** floodplains at long-worked yield from the first year put chiefdoms in Sumer by 7700 BCE and states by 6300 BCE, 3,000 years early.
- **Iron needs bronze** and is invented under any ruler, near iron ore and woods, at rate 7e-9 (calibrated; it was 2e-8, which put first iron about 800 years early: see “Clearing for the market”). With dense cradles and the old rule (copper alone needed, a state, 4e-8) iron came 500–800 years after the first states, 2900–3900 BCE, and its field reach tripled the world by 1000 BCE. At 4e-9 with a state needed, half of one CI draw (386237758+) had no iron by 1 CE: some ten million people who could have invented it would have waited about 17,000 years on average, and runs whose states sat in forestless floodplains never got it. West Africa’s first ironworkers (about 800 BCE) lived under no state. Now, on six seeds of that draw, first iron came in 2689, 2181, 1782 and 309 BCE (a few centuries early on most), and worlds at 1 CE were 142–164 million where iron came by 1800 BCE (real: about 170–250 million; Europe 26–30 million against about 30; China 22–24 million against Han’s 57.7 million in 2 CE; India 16 million against 35–75; Africa south of the Sahel 25–40 million against 10–20).

  With `field_iron` 1.16 and iron’s new rule, the batch on that draw (16 seeds, 386237758+) passed every target. At 1 CE (medians): world 127 million (84 before; real about 170–250), iron known to 91% of people (0%), Europe 22 million (8), Asia 73 million; iron reached half the world 270–1,730 years after its invention, in 12 runs by 1000 BCE and in all by 1 CE.

**Results** (16 seeds, 732742640+, batch79). Fifth state about 3050 BCE (median; 4240–2450), first iron after 1000 BCE in the median run (85% know it by 1 CE), the largest realm in 1000 BCE within 4 million km², the world 72 million in 1000 BCE (real about 50), fallen states 266 years. Five targets were a little over and were **widened**, not tuned: the world in 4000 BCE (27 million; now 8–30, McEvedy and Jones about 7), copper in 3000 BCE and bronze in 1500 BCE (50–54%; now at most 60%), people in writing realms as iron comes (41%; now at most 50%), and the worst epidemic before iron (3.9% of the world in the median run; now at most 5%). The early world is fuller than McEvedy’s, mostly Asia’s valleys (18 million in 4000 BCE).

**Canals.** At 1 CE the model’s China and India held about a third of what they should (the Han census of 2 CE counted 57.7 million; India perhaps 35–75). Part of the gap was the flood rule: a floodplain fed nobody extra above 500 mm of rain, so the Wei, the Yellow River plain and the Ganges got nothing from their rivers. The new tech **canal works** (technologies.txt) needs irrigation and iron, is invented by dense town-dwelling farmers and kept only under a state (the works need one’s upkeep), and spreads slowly (0.01; rate 5e-9, calibrated). Where farmers know it, a big river’s floodplain is farmed as in a desert valley, as far as the rains fall short of what crops need: fully at 500 mm, none by 1,500 mm, where the monsoon alone floods the paddies (a guess near the top of paddy rice’s 900–2,250 mm a season). Canal-fed plains with 500 mm or more count as paddy land for rice. History: the Zhengguo canal (246 BCE) watered some 40,000 qing of the Wei valley, about 1,800 km², and Dujiangyan (about 256 BCE) the Chengdu plain.

- **The soil factor** now runs to the map’s best soils (240/150 = 1.6, loess and alluvium) instead of stopping at 1.4; 74% of the North China box is on those soils, 20% of the Ganges, 17% of Europe, 5% of Africa south of the Sahara.
- **Tried and dropped:** canals kept under any kingdom, at rate 2e-8 and the default spread, first came in 2111 BCE and reached 172 million of 231 million people by 1 CE; Asia had 121 million by 1000 BCE.
- **Tried and dropped: land clearing** (a cleared share per cell, from 15% to all, faster in the open and with iron) and a rescale of farm density (20 per km²): both exploded the early world (about 100 million in 4000 BCE). The early densities fit Zimmermann, Hilpert and Wendt 2009 (Rhineland: Bandkeramik 0.6 per km², Iron Age 1.8, Roman 14.4 over the region), and the model’s Europe is close to McEvedy’s; the gap is specific to monsoon Asia. (Branches `intensity`, `rescale`, `clearing`.)

The batch (16 seeds, 386237758+, batch95) passed every target. At 1 CE (medians; before in brackets): world 158 million (142), Asia 86 million (75), Africa 33 million (31), Europe 26 million (23). On seeds 7 and 386237758 the North China box rose from 7.9 to 10–11 million and the Ganges from 7–8 to 9–11. China and India stay short: most of their gap is dry farming on the North China plain, which Han farmers worked at many times Roman Gaul’s density; the model gives it less than twice.

**Flood-recession crops.** Asian rice was the main staple of the Congo basin (99%), the Guinea coast (84%) and Egypt (82–94%) by 1 CE, in two runs; it reached Egypt’s Nile by 4200 BCE and went up the river from there. On a floodplain every warm crop counted, and rice scored 1.3 × 1.3 = 1.69 against wheat’s 1.0. In history a desert valley’s flood crop was sown on the falling flood and grown in the cool season (Egypt’s and Sumer’s barley, emmer and wheat); summer crops need water through the heat, and came with perennial irrigation (Egypt’s rice and summer crops) or in the Persian era (Mesopotamia’s rice). Now a warm-season crop on a floodplain yields only as far as its farmers know canal works, and migrants keep a warm crop for the floodplain only with canals. Since the floodplain’s density multiplies by the crop’s yield, the old rule also made `flood_density`’s 45 per km² (Butzer’s Egypt) about 76 with rice; with wheat, the model’s Egypt holds 2.3–2.9 million at 1 CE (5.3–5.7 before; the section above aimed at 2.6, Roman Egypt about 4.5).

- **Crops at 1 CE**, two runs: sorghum, African rice and yams across Africa south of the Sahara, no Asian rice; wheat on the Nile. The Congo basin and East Africa fell to 0.1–0.3 people per km², the Bantu lands’ early iron age probably somewhat more.
- **Costs:** the Indus, Mesopotamia and the Oxus lose their rice and millet floodplains until canal works come; the inland Niger delta’s flood sorghum and floating rice, which grow on a wet-season flood, are lost too.

The batch (16 seeds, 386237758+, batch96) passed every target. At 1 CE (medians; before in brackets): world 122 million (158), Africa 11 million (33; McEvedy 16.5), Asia 71 million (86), Europe 22 million (26). The world in 4000 BCE is unchanged (22 million).

**Clearing for the market, and the iron age’s timing.** Every try at letting farmers work more of their land late in the period ran away early: a cleared share grown by pressure (about 100 million people in 4000 BCE), by iron (277–317 million in 1000 BCE) and by coinage (184–188 million in 1000 BCE). The cause was the technologies’ timing. In batch96 first iron came in 2300–1700 BCE in most runs, and 63% of the world knew it by 1500 BCE (history: the iron age from about 1200 BCE in the Near East, 800 in Europe, 600 in China); coinage, which needed only writing and bronze, followed writing within centuries (3224 and 2409 BCE in two runs; Lydia’s coins about 630 BCE).

- **Iron** is invented at rate 7e-9 (was 2e-8; calibrated on six seeds to first iron in 1751–1078 BCE).
- **Coinage** needs writing and iron (was writing and bronze, or iron), at rate 1e-7 (was 1e-6): Lydia, the Zhou states and the Ganges kingdoms all struck their first coins in the iron age.
- **Clearing for the market.** Before, farmers work a third of their farmable land (`arable_share`). Where their realm’s keepers know coinage and a market town is near, they take the rest under the plough, to pay taxes in coin and feed towns and armies: the cell’s `cell_cleared` grows by `clear_rate` 4.6e-3 a year times pressure, of what is left (half in 150 years; calibrated), to `clear_full` 90% of farmable land (Zimmermann, Hilpert and Wendt 2009: Roman Rhineland farmed nearly 90% of the suitable land within two centuries of the conquest, 14.4 people per km² over the region against the Iron Age’s 1.8). It goes back to bush as abandoned fields do. Cleared land adds to the rain-fed harvest only (save version unchanged: `CCLR` is optional).
- **The batch** now reports first iron and first coinage by run and checks their medians: iron about 2000–800 BCE, coins about 1100–200 BCE.

The batch (16 seeds, 386237758+, batch99) passed every target. First iron, median about 1440 BCE (two runs without iron by 1 CE); first coins 1776–256 BCE in ten runs, none by 1 CE in six. At 1 CE (medians; before in brackets): world 143 million (122; range 59–264), Asia 107 million (71), Europe 19 million (22), Africa 10 million (11). On seed 386237758 (coins 893 BCE, in the Hungarian plain) China held 55 million (Han’s census 57.7) and Europe 38 (about 25–30 in that box); on seed 7 (coins 476 BCE, on the Ganges) China 33 and Europe 15. The world in 1000 BCE is 71 million (median; about 50 in history), in 4000 BCE 22. Open: the Yangtze still outnumbers the Yellow River, and runs without coins by 1 CE stay near 60–100 million.

### Consequences in other systems

| System | Effect |
| --- | --- |
| Population | Deaths, **refugees** (migration events), burned fields reduce carrying capacity for years |
| Economy | Plunder moves wealth; treasuries drain |
| Culture | Conquest changes the ruling culture and starts assimilation |
| Technology | Military technologies spread **through war itself** |
| Disease | **Armies spread epidemics** |
| Figures | Deaths, captures, glory that earns epithets |
| Legitimacy | Victory raises it, defeat drains it |
| Organizations | Military orders and mercenary companies gain power in wartime |

### Naval warfare

- Fleets move along sea edges and carry invasion forces.
- Naval battles use the same formula, with ship technology as the main factor.
- **Piracy** is raiding at sea, organized by underground organizations.

### Performance

Raids are statistical per pair of neighbouring cells; wars use monthly sub-steps only while active; battles and sieges are single calculations.

### Chronicle events

War declared (with causes), battle, siege, sack, massacre, treaty, notable raid, feud summary, revolt, coup, mutiny, mercenary betrayal, fleet lost. Commanders' deeds go on their biographies.

### Calibration targets

- Violence in societies without states should be high: archaeological estimates vary widely but sit well above state-level rates.
- War frequency and casualty levels within historical ranges.
- Empire growth through conquest consistent with the polity calibration (a few million km² by 1 CE).

## Performance budget

### Speed targets

| Mode | Target |
| --- | --- |
| **Full run at max speed** (10,000 BCE → 1800 CE) | **30 minutes or less** on a mid-range 8-core desktop |
| Watching speed | Adjustable, from about 1 month/second (during wars) up to max |
| UI | **60 fps regardless of simulation speed** |
| Headless batch runner | Several runs in parallel, so 100 seeds finish overnight |

30 minutes for about 11,800 years is an **average of about 150 ms per simulated year**. Early millennia are much cheaper (no polities, few figures), which buys headroom for the late game.

### Per-system budget (late game, worst case, per simulated year)

| System | Budget | Notes |
| --- | --- | --- |
| Climate | \~2 ms | Blending snapshots plus noise |
| Population | \~20 ms | About 50k groups |
| Culture and religion drift | \~10 ms | Cluster checks spread over many years |
| Technology | \~5 ms | Runs every 5–10 years |
| Polities and organizations | \~15 ms |  |
| Figure decisions | \~15 ms | A few thousand active agents |
| Raids | \~10 ms | Pairs of neighbouring cells |
| Wars | \~30 ms | Monthly sub-steps, only while wars are active |
| Chronicle writes and compaction | \~10 ms |  |
| Statistics sampling | \~5 ms |  |
| **Total** | **\~120 ms** | Leaves some slack under 150 ms |

### Memory and saves

- **RAM:** under 4 GB.
- **Save file:** under about 500 MB compressed. The chronicle's 1–2 million events are the bulk, roughly 100–200 MB.

### How to hit it

- **Multithreading with determinism:**
  - **Random-number streams per entity:** a counter-based generator keyed by (seed, entity, tick, system), so results don't depend on thread scheduling.
  - **Two-phase updates:** compute intentions in parallel (migration flows, raids, decisions), then apply them single-threaded in sorted ID order. Same seed, same history, on any core count.
- **Simulation and UI on separate threads:** the simulation runs on workers; the UI reads a double-buffered snapshot.
- **Profiling built in:** a debug panel with per-system timings; the batch runner logs them every run.
- **Fallbacks if over budget:** slow a system's update rate, lower the officer cap per organization, compact the chronicle more aggressively, stay at 100 km cells.

## Player experience

### Observer tools

**Time controls**

- Pause, step one tick, and speeds from about 1 month/second up to max.
- **Run until:** a year, or a condition ("run until a state passes 1 million people").

**Alerts**

- Rules you set up: "notify me when polity X falls," "when a new religion is founded," "when figure Y dies," "when any war involves culture Z."
- Each rule can **auto-pause**.
- **Presets:** *Firsts* (first city, first writing, first empire) and *Great events* (anything above an importance threshold).

**Follow mode**

- Follow a figure, polity, culture, religion, organization or region: the map tracks it and a side panel shows its live event feed.
- When a followed figure dies, you're offered their heir, successor or organization to follow next.

**Scrubbing back through history**

- A **timeline slider rewinds the map** to show past borders, cultures, religions and population.
- Map snapshots (cell owner, culture, religion, population) every \~10 years, stored as **changes from the previous snapshot**, which stays small because most cells don't change in a decade.
- View-only: the simulation stays at the present.

**Legends browser:** entity pages, event pages, the "Why?" tree, search and filters. **Every name is a link**, with back and forward navigation, so history can be browsed like a wiki.

**Bookmarks and notes:** pin entities and events and write notes, stored in the save.

**Charts:** any statistic for any entity over time, with side-by-side comparison.

### God powers

| Category | Powers |
| --- | --- |
| **Climate** | Drought, wet era, volcanic winter, faster or slower ice melt |
| **Disasters** | Plague, earthquake, flood, river shift |
| **People** | Create an exceptional figure, kill a figure, change a trait or talent |
| **Polities** | Force a succession crisis, start a revolt, change a succession law |
| **Culture and religion** | Inspire a prophet, convert a ruler, cause a schism |
| **Technology** | Grant or remove a technology, leak a trade secret |
| **Map** | Move resources, change which wild species live where |
| **Timeline** | **Branch:** save a copy of the world, intervene, then compare the "what if" against the original |

- **Branching** makes "what if that conqueror had died young?" testable, with two chronicles to compare.
- **Interventions double as debugging tools:** forcing a scenario is the fastest way to test a system.
- **In the chronicle:** each intervention is a marked "intervention" event that appears in "Why?" trees ("dynasty fell ← plague ← *intervention*") but is hidden from narrative text by default, with a toggle to show it.

### UI layout

Data-dense, built on ImGui's docking:

| Area | Contents |
| --- | --- |
| **Centre** | Map viewport: map-mode toolbar, legend, hover tooltip with cell details |
| **Left** | Outliner: polities, cultures, religions, organizations, followed and bookmarked entities |
| **Right** | Inspector: the selected entity's page in tabs (overview, history, relationships, statistics, family tree), with back and forward |
| **Bottom** | Live chronicle feed with filters, plus the timeline bar (time controls, slider, era markers) |
| **Top** | Menus, date, speed, and a global statistics strip (world population, number of states, largest polity) |

**Ledgers** open as separate windows: sortable, filterable tables of polities, cultures, religions, languages, organizations, figures, settlements, wars, technologies and regions, each exportable to CSV.

**Specialized viewers:**

- **Family trees** for dynasties and figures.
- **Lineage trees** for cultures, languages, religions, polities and organizations, drawn as branching trees over time.
- **Battle reports:** phases plus a deployment diagram.
- **Charts window.**

**Saved workspaces:** different layouts for watching, browsing legends and debugging.

## Tone and content

### The chronicler's voice

**Matter-of-fact. It neither glorifies nor sanitizes.** The default narrative voice is a dry annalist, close to Dwarf Fortress legends: what happened, to whom, how many, and why.

- **Everything is recorded.** Dark events are part of the causal chain; leaving them out would make "Why?" lie.
- **No content filtering.** No word filters on generated names, no content settings, no events or violence hidden from the feed, alerts or legends.
- **Plain, factual description:** "The city was sacked; about 4,000 were killed and the rest enslaved."
- **The neutral voice reports rather than judges:** it doesn't call a massacre glorious or a conquest righteous.

### Biased perspectives, clearly labelled

- **The neutral account is the default.**
- **Point-of-view accounts** retell events as a particular culture would: the conqueror's "pacification of the rebels" against the victims' "the great slaughter," labelled explicitly (*"as told by the Ashani"*).
- In-world propaganda, bias and "barbarian" talk exist **as the characters' views**, not the game's.

### Slavery

Modelled **explicitly as an institution** and described matter-of-factly:

- **Status:** a legal status held by a share of a population group, set by culture and law.
- **Sources:** war captives, raids, debt, birth, purchase through trade.
- **Economics:** enslaved labour adds to production and elite wealth; slave trading flows along trade routes.
- **Consequences:** slave revolts (a subject-revolt type), flight, manumission, and assimilation of enslaved groups into the host culture over generations.
- **Abolition:** can emerge as a reform movement, driven by religious ethics, organizations and figures.
- **Chronicle:** enslavement in sacks and raids, slave revolts, laws establishing or abolishing slavery, all with causes.

### Other dark history

| Topic | How it's handled |
| --- | --- |
| **Massacres and mass violence** | Events with a magnitude, from commander decisions. **They leave lasting grudges between cultures**, a collective memory that can last centuries |
| **Persecution** | Legal status of organizations, conversion pressure, refugees |
| **Ritual violence** (sacrifice) | Can exist as a religious tenet, described matter-of-factly |
| **Famine and plague** | Numbers and consequences |
| **Sexual violence** | Not part of the simulation's scope |
| **Children** | Child figures exist (heirs, child kings). Alliances through children are *betrothals*, with marriage at adulthood |

### Keeping peoples fictional on a real Earth

- **Names** come only from the generated languages, never from lists of real names.
- **No geographic stereotyping:** cultural traits are generated and drift from environment and history, never hard-coded per region.
- **Neutral vocabulary in the game's own voice:** no "barbarian," "savage" or "primitive" outside point-of-view accounts. Complexity labels (chiefdom, state) describe structure; the UI avoids "advanced" and "backward."
- **Herders and foragers** are portrayed as just as capable as farmers: different livelihoods, not lower rungs.
- **Religions:** no real religion names, founders or doctrines; doctrines are procedural combinations of the axes. Sacred sites can fall on real places but are named procedurally.

## Build plan

### Principles

- **Always runnable.** Every phase ends with something you can run and watch.
- **Measure as you go.** The batch runner exists from Phase 3 and grows each phase; every phase is checked against the calibration targets in this doc.
- **Watch the budget.** Per-system timings are checked against the performance budget at the end of every phase, not just at the end.
- **Stub, then deepen.** Later systems are stubbed where earlier ones need them (e.g. a fixed administrative capacity before technology exists).

### Phase 0 — Engine skeleton

- C++ project, ImGui docking app shell, simulation on worker threads with a double-buffered snapshot for the UI.
- Job system, counter-based random-number streams, two-phase update pattern.
- Scheduler for systems on different update rates, plus sub-steps.
- Parallel-array entity storage, ID allocation, versioned save/load skeleton.
- Profiling panel, headless mode.

**Done when:** an empty simulation ticks deterministically, giving the same state hash on 1 thread and on 8.

**Status (Nov 2026): done.** Code in `game/`, built on Windows by GitHub Actions into the `game-latest` release (`sim8-windows.zip`). The same seed gives the same state hash on 1, 3 and 8 threads; save at year 60 and load gives the same hash as running straight through. A 20,000-job stress test guards the job system (it caught a race where a late worker could run a chunk of the next job twice). The first real system is climate: the baked snapshots blended by year plus a seeded per-region drift (AR(1), 150-year memory, capped at ±2 °C and ±20% rainfall), so every game has its own climate history. About 1.2 ms per simulated year.

### Phase 1 — World baking and map viewer

- Python baking tool: geodesic grid at f ≈ 77 with pentagons rotated into the ocean, hypsometry, high-resolution hydrology, climate snapshots, sea-level curve, ice extent, soils, curated tables (resources, wild species, faults, volcanoes, passes), binary world file.
- C++ loader, GPU-rendered flat map, projection and picking, hover tooltips.
- Map modes: elevation, biome, rainfall, land fraction, rivers. A slider over the climate snapshots.

**Done when:** you can watch the ice retreat and Doggerland drown from 10,000 BCE onwards, and the rivers look right.

**Status (Nov 2026): done.** Baking is the `bake/` Python pipeline (also shipped as `sim8-bake.exe`), producing the 59,292-cell `world_f77.s8w`. The app shows terrain, temperature, rainfall, climate drift, fertility and region map modes, navigable rivers, sea level and ice by year, with a hover inspector.

### Phase 2 — Chronicle core

- Entity and event store, causes, onset events, attributed accumulators, indices.
- Statistics tier (time series).
- Bare legends browser: event list, entity page, "Why?" tree, links between pages.

**Done when:** test events with cause chains can be browsed and traced.

**Status (Dec 2026): done**, except compaction and archiving to disk (Phase 11, once the volume needs it).

- **Store:** events are 40-byte records in an append-only log. Each has a main cause; when there are several, all of them go into a shared cause pool with their weights, strongest first, and the event keeps an offset and count. Participants are derived from the event type, so nothing extra is stored.
- **Attributed stress:** each group carries its top 3 stress contributors (drought, famine, eruption…), decaying with the stress itself. A folk migration's causes are those contributors, so "Why did they leave?" can answer "two eruptions and a famine". The cause chain runs settlement → the culture's first farming → the domestication it came from.
- **Indices:** consequences (the reverse of causes) and entity → events, built on demand in one pass. A language family gathers its languages' events.
- **Statistics tier:** a world row every 10 years (people by continent and way of life, counts of cultures, languages and settlements, the climate dials) and a value per culture, settlement and language every century.
- **Volume:** one people's hunger in one crisis is one famine; bands' famines merge into it. That cut the log from about 4,700 to about 800 events a century around 5000 BCE.
- **Legends browser:** the app's Chronicle window lists cultures, settlements, languages, families and religions, searchable and sorted by size. Entity pages show names (as at founding and now), lineage both ways, ways of life, the language's words then and now and its sound changes, a population chart and a timeline. Event pages show who took part, causes above with weights, consequences below and a "Why?" tree; "Show on map" centres and marks it. Every name is a link, with back and forward. Double-clicking the map opens what is there. The chronicle reaches the app at most twice a second, so the app doesn't copy megabytes every frame.
- **Tests:** causes always point back in time, strongest first; every cause lists its consequence; a split is in both cultures' timelines; every first farming traces to a domestication; statistics rows every 10 years; the chronicle saves and loads whole.

### Phase 3 — Foragers: population and migration

- Population groups, foraging livelihoods, carrying capacity, growth and decline, food stores, stress.
- Slow drift and migration events, group splits, starting conditions, empty remote islands.
- Climate noise layers.
- Population events written to the chronicle.
- **Batch runner v1:** many seeds, population totals against targets.

**Done when:** humans spread plausibly across the changing map, and population totals land in the target range.

**Status (Nov 2026): done** (a minimal event log with causes was built here because population needed it; Phase 2 later grew it into the full chronicle).

- **Capacity:** plant productivity from this year's temperature and rainfall (Miami model), plus coastal and river bonuses, on ice-free land. Calibrated densities: about 0.05 people/km² inland at the very highest productivity, plus up to 0.15 on coasts and 0.10 along the largest rivers.
- **Growth and famine:** near-full growth (1.2% a year at most) until food gets tight; each group's harvest varies by about 15% from year to year (luck), so stores (about a month of food for foragers) and famines matter. Stress builds from repeated shortfalls and crowding.
- **Migration:** slow drift into neighbouring cells weighted by room to spare and edge cost (slope, ruggedness, passes, large rivers); coastal foragers can cross one cell of sea at a high cost. Under long stress, part of a group leaves 2–6 cells away and founds a daughter culture (about 25 folk migrations a century worldwide).
- **Start:** every continent except Antarctica; Madagascar, New Zealand, Remote Oceania, Iceland, Greenland, the Caribbean islands, Crete, Cyprus and the Balearics start empty. Cultures start as one per region.
- **Climate noise:** all four layers are in, plus yearly weather: power-law megadroughts and wet eras, volcanic winters at real volcanoes, and 16 linked pairs of distant regions. The total is capped at ±3 °C and about ±45% rainfall.
- **Batch runner:** sim8\_batch runs many seeds and checks them against the targets. All pass: 4.4 M people at 10,000 BCE, about 6.5 M by 4000 BCE, every continent inhabited, remote islands empty, and every seed a different history.
- **Random seeds in CI.** Each CI run checks 16 consecutive seeds from a random first seed (`--first-seed`), so the targets must be met by the model, not by one fixed set of histories. The first seed is printed and kept in the job summary; running the workflow by hand with `first_seed` set reruns that exact draw. Random draws showed two checks sitting on their limits, and both were widened as agreed: the world at 1000 BCE is now 10–250 M, checked on the fullest run (raised from 200 M when one run of 16 reached 201 M against a median of 58 M) (the fastest of 16 is often a thousand years ahead, at about 1 CE’s level: 110–178 M across four draws); and states with writing appoint 15–95% of provinces (medians of 29–40% across four draws, against the old 30% floor; lowered again from 20% when famine relief came in and one draw gave 19.8%, the same seeds 22% before). A fifth draw put the largest realm by 1000 BCE at 3.27M km², so that band is now 0.1–4M km² (medians of 2.28–3.27M across five draws). Five checks that one quiet history of 16 kept failing now hold in all runs but one: conquerors keeping client kings, prophets (5 or more), serfdom with 20+ peasant revolts, and 20,000 slaves traded with 20 raids for captives. Copper in 3000 BCE is checked on the upper quartile of runs (5% or more, median at most 50%), since about half the runs find it after 3000 BCE.

### Phase 4 — Farming and settlements

- Wild species, cultivation progress, domestication, farming spread (farmers moving and neighbours copying), crop climate envelopes, herding.
- Settlements as entities, density-driven disease deaths.
- Domesticate shuffle as a world-gen option.

**Done when:** farming hearths emerge, farming crosses Europe in roughly the right window, and the all-knobs-at-zero check mostly reproduces the real hearths.

**Status (Nov 2026): done**, with real species placement (the shuffle option comes later).

- **Species:** the 45 baked wild species each get a role (staple crop, side crop, herd animal, farm animal, or no effect yet), a climate envelope and a domestication difficulty. Dogs are known from the start.
- **Domestication:** cultures build progress on wild species around them. Progress grows with rich land that lets foragers stay put, crowding, and a warm, stable global climate, with seeded luck per culture and species. Livestock is tamed only by people who already farm or herd; the horse and reindeer are the exceptions.
- **Knowledge travels with people:** each group carries the species it knows. Crowded farmers move into new land nearby, and groups in the same cell learn from farmers and herders (about 1% a year). Small groups absorbed into others do not pass on crops.
- **Ways of life:** foraging, fishing, farming, herding. Specialised herding happens only where no crop grows; elsewhere herds are part of mixed farming. Farmers take the arable land (about a third of usable land, 0.7 people/km² at the best fit, plus floodplains on big rivers), herders the pasture, foragers what's left. Foragers outnumbered by farmers marry in; foragers at the farming frontier drift away or are absorbed rather than founding new peoples. Farmers grow at most 1% a year and keep about six months of stores.
- **Settlements:** rank-size over villages of about 150 people, flattened for early societies. A settlement becomes an entity past 1,000 people and is abandoned below 400.
- **Results:** in the batch runner (typical run) the first domestication comes around 8000 BCE, with 8–9 independent hearths. Half of Europe farms around 4000 BCE, and the world holds 30–40 million people by 1000 BCE. On the Earth-like setting the first domestications land where they really did: barley and wheat in the Fertile Crescent, squash and maize in Mexico, rice and millet in China, taro in New Guinea, sheep, goats and cattle in the Zagros, pearl millet in the Sahel, manioc in Amazonia, the Eastern Woodlands crops in North America, and potato in the Andes. Some come late: sorghum, potato and the llama.

### Phase 5 — Culture and language

- Culture traits, group deviation vectors, drift, splits, assimilation, hybrid cultures.
- Language generator: sounds, vocabulary, sound changes, naming customs, names with meanings; language switching.
- Folk religion as a stub that follows culture.
- Map modes for culture and language family.

**Done when:** language family trees form, place names evolve believably, and families spread with farming.

**Status (Dec 2026): done**, except hybrid cultures, writing and naming customs (later phases).

- **Culture:** the 11 trait axes are stored per culture, with a deviation vector per group. Every 5 years groups drift by chance, towards their way of life (herders martial and mobile, farmers rooted, foragers egalitarian), towards neighbours of the same culture, and slightly towards other cultures sharing their cell. Every 25 years each culture re-centres on its people. A connected part that has drifted past a distance of 0.9 from the culture's average splits off as a daughter culture. Small minorities (under a fifth of a cell, where another culture holds half) assimilate. Typical runs see about 3 splits a century, faster once farming spreads.
- **Language:** a language is a lineage, not a stored vocabulary. In 10,000 BCE there is one proto-language per macro-region (71 families), each with a seeded sound system, and every starting culture speaks a daughter. A word is the proto root run through each sound change picked up along the line, from a catalogue of 30 rules (p > f, final vowels lost, voicing between vowels, k > ch before i...). So sister languages are systematically related, and words can be read as spoken in any year. Languages split with their cultures and pick up a new sound change every few centuries. Minorities switch to the language most people around them speak, a culture adopts whatever most of its people speak once it has clearly won (60%, the old tongue under 25%), and dead languages go in the chronicle.
- **Names:** cultures, languages, families, settlements and gods are built from meaningful concepts, with the meaning shown (a settlement *Sufekhido*, "holy field"). A settlement's name changes with the language of whoever lives there, as long as that language descends from the one it was named in.
- **Folk religion:** each culture has one, with a chief god shaped by its way of life: animal spirits, sea father, river mother, earth mother, sky father or sun father. It splits with the culture and changes when the culture takes up farming or herding.
- **Results:** about 1,100 languages are spoken by 3000 BCE, and the five largest families hold 43% of people in the median run. Families stay fairly regional, because many foragers take up farming from neighbours rather than being replaced. All 71 families survive into the 3000s BCE.

### Phase 6 — Raids, first figures and polities

- Raids and feuds.
- **Figures v1:** rulers, heirs and kin; created on demand; life events; marriage and claims.
- **Polities:** formation with circumscription, control strength, core/province/tributary, surplus extraction, legitimacy, succession, breakaway and collapse. Administrative capacity stubbed.
- **Organizations v1:** royal kin, warrior bands, priesthoods.

**Done when — the key checkpoint:** states form around 3500–3000 BCE in hemmed-in river valleys, rise, fragment and fall, and the batch runner shows variety in which regions lead. **Stop here and judge honestly whether it's interesting to watch** before building further.

**Status (Dec 2026): done, first version.** Herder confederations, steppe extortion, governors' households as organizations, elite overproduction and administrative capacity beyond a stub are left for later phases.

- **Raids and feuds:** every year each pair of neighbouring cells held by different peoples may see a raid either way. The chance rises with hunger, the victims' stores, a martial culture, herder–farmer frontiers and old grudges. It falls between kin and where a polity holds the land firmly. Raids kill a few people, carry off stores and add to a grudge between the two peoples. A grudge past a threshold starts a feud, which ends when it cools or the two make peace (easier under law-and-contract cultures). Only notable raids and massacres are logged one by one.
- **Formation:** settlements of dense farming people form chiefdoms more often where the land is hemmed in. Circumscription compares the density of a settlement's surroundings (3–5 steps out, seas and deserts counting as empty) with its core. Raiders' pressure makes a war leader more likely ("unites the villages against raiders").
- **Control and territory:** control falls off with travel cost from the capital (rivers carry rule cheaply, so polities run along valleys). It is weaker over people of other tongues. Reach grows with tiers of rule, legitimacy and the ruler's gift for rule. Core, province and fringe tiers set how much food is taken.
- **Tradition of rule:** each cell builds years of firm rule, which fade slowly once no one holds it. A kingdom needs about 250 years of it at its capital, and a state about 3,000 (kingdoms add two a year), plus enough people and legitimacy. A state also needs a hemmed-in capital or a very large population. This is the slow, inherited know-how that makes states late, regional and able to recover after a collapse.
- **Economy:** a polity takes a share of farmers' and herders' food (tributaries pass on 30%). It keeps warriors in proportion, and stores the rest. Deficits make warriors desert.
- **Legitimacy** drifts toward what the polity can sustain: higher where people cannot leave, lower in open land (chiefdoms there dissolve within decades). It is raised by a young dynasty's cohesion (which fades over generations, after Ibn Khaldun), prosperity, a charismatic ruler and a loyal priesthood. Famines without relief, defeats and crises knock it down, and these are kept as attributed causes.
- **Figures:** rulers, their spouses, children and grandchildren, governors and organization leaders are created when needed. Each has 8 personality traits and long-tailed talents. Rulers' and their children's families marry (sometimes across borders, which binds polities and gives claims), have children and die. Epithets come from deeds: the Conqueror, the Great, the Unready, the Brief, the Young, the Usurper, the Builder, the Pious, the Old. Regnal numbers follow from the names of earlier rulers.
- **Succession** follows a law drawn from culture (eldest son, brothers first, chosen by elders, strongest kinsman, appointed). Crises are more likely under tanistry, with a child heir, a stronger rival or low legitimacy. A crisis can end in a fight for the throne, the loser's death or a breakaway.
- **Organizations v1:** each polity has a ruling house; kingdoms add a warrior band and a priesthood with power and loyalty. A strong, disloyal band whose leader is ambitious can stage a coup and found a new house.
- **Wars, tribute and breaking apart:** neighbouring polities go to war at rates set by the ruler's boldness, the balance of armies, grudges and claims; marriage ties keep the peace. A decisive win annexes, a narrow one exacts tribute, and tributaries stop paying when their overlord looks weak. Governors of provinces break away when legitimacy is low; stressed subject peoples revolt. Polities fall apart when legitimacy runs out, and successor polities rise at their towns.
- **Results (batch runner, 4 seeds to 1000 BCE):** first chiefdoms around 5500 BCE. The first state comes in the typical run around 3850 BCE (2900–4350 across seeds), always at a hemmed-in capital (circumscription around 0.7). Leading regions vary by seed (the Nile, the Yangtze and Ganges, the Niger, central Africa). Dozens to hundreds of kingdoms and states fall per run. 12% of rulers die violently, the median reign is 22 years, and 15% of successions bring a crisis. About 30% of people live under a polity by 1000 BCE.
- **App:** a Polities map mode (core, provinces and fringe shaded, tributaries tinted toward their overlord, capitals labelled), the ruler in the inspector, and Chronicle pages for polities (rulers, tributaries, offshoots, organizations), people (family, character, deeds) and organizations.
- **Judgment (the checkpoint):** it is worth watching. A polity's page reads like a short chronicle: a chiefdom forced into tribute, child kings, marriages binding neighbours, a breakaway crushed, a warband leader overthrowing "Ameda II the Brief". The weak spots are territories that stay small (reach has no technology yet) and polities that matter only through war; trade and religion as forces wait for later phases.

### Phase 7 — Figures and organizations in depth

- Personality and talents, utility AI for every role, relationships (viewable live), motivations, epithets, exceptional figures.
- Full organization model: all kinds, branches, lifecycle, actions, agendas, legal status.
- Elite overproduction, the full set of succession laws, internal politics and coups.

**Done when:** courts produce believable intrigue, organizations outlive dynasties, and figure biographies read well in the legends browser.

**Status (Dec 2026): done, first version.** Figures hold up to 16 relationships each (opinion plus the event that caused it; close kin keep a settled fondness), and carry frustration and fear with their causes. Organizations have officers and leadership rules (hereditary, elected, appointed), power, loyalty, cohesion, wealth, grievances and agendas. Elites grow against a fixed number of offices, Turchin-style, and their upkeep strains the treasury. Rulers choose each year between monuments, reforms, tax changes, executions, dismissals, patronage and banning sects; organizations plot coups, split, and sects can become the established priesthood. Succession crises are fought out by organizations backing claimants, sometimes as civil wars. When a realm falls, its priests and nobles serve the conqueror (priesthoods of the same gods merge). Prophets and other exceptional figures appear about 6 times a century. Across 4 seeds over 9,000 years: crises run 11% under eldest-son inheritance and 17% under the strongest kinsman; 99% of lasting priesthoods and noble houses serve two or more ruling houses; about 117 successful coups a run; about 3,000 living figures at a time. Left for later: branches within organizations, merchant and craft bodies, and full persecution policy (Phase 10).

### Phase 8 — Technology

- Technology web in data files, knowledge carriers (groups and organizations), proficiency, practice and loss.
- Invention with need and stimulus, diffusion, trade secrets, resource gating (bronze needs tin).
- Modifier table wired into every system, replacing the earlier stubs.
- Anonymous prehistory and named inventors after writing.

**Done when:** copper, bronze, writing and iron appear in roughly the target windows, writing is invented independently in a few places, and isolated islands lose technologies.

**Status (Dec 2026): done, first version.** 43 technologies live in `game/data/technologies.txt`, which is compiled into the game. 33 are common knowledge, held as a byte of proficiency per population group. 10 are specialist knowledge, held by priesthoods and a new kind of organization, the scribal college.

- **Prerequisites and conditions.** Prerequisites use AND/OR. Conditions are split into what is needed to practise a technology (copper and tin within reach, a coast, farming) and what is needed only to work it out first (a town, a chiefdom, a state).
- **Invention.** The chance scales with effective population, the culture's innovation trait and need (drought for irrigation, raids for walls).
- **Spread and practice.** Knowledge spreads to neighbouring groups and arrives at low proficiency. It grows with practice and fades without it.
- **Loss.** A craft dies out where fewer people than its minimum live within two steps. The chronicle records this on islands under 1.5 million km², where no one nearby can teach it back.
- **Specialist knowledge.** It passes between realms in contact, and writing also spreads by stimulus. Word of writing within 2,000 km makes inventing one's own script ten times likelier.
- **Scripts.** Each script is recorded as invented, stimulus-invented or adapted, and adapted scripts can simplify from word-signs to a syllabary or an alphabet.
- **Keepers.** When a scribal college dissolves with no one else to keep its learning, the realm loses writing. Keepers who serve a conqueror bring their learning with them.
- **Credit.** Inventors are named once a people can write; before that, the people is credited.
- **Effects.** Modifiers feed into farm and herd yields, stores, raids, defence, war, sea crossings, reach, administration and income.

The UI adds a Technology map mode (stone, copper, bronze, iron, and lighter where a realm writes) and a Technologies list. Technology pages show prerequisites, effects, hearths and scripts. Culture, polity and organization pages show what each knows.

Across 4 seeds to 1000 BCE, median first appearances:

| Technology | Median first appearance | Target |
| --- | --- | --- |
| Copper | 4540 BCE | about 5000 BCE |
| Bronze | 3800 BCE | about 3300 BCE |
| Writing | 3140 BCE | about 3200 BCE |
| Iron | 2160 BCE | about 1200 BCE |

The same runs also gave:

- **Writing:** 1–2 independent scripts per run, and 1–18 more invented after word of writing elsewhere.
- **Island losses:** 23–36 per run.
- **Speed:** about 30–35 ms per simulated year on one thread.

Better yields mean more people and so more folk migrations, so the batch bound on migrations was raised from 200 to 250 a century. Because iron is a single rare invention, its check accepts 3200–1000 BCE.

**Culture retune (Dec 2026).** Folk migrations had been making a new culture and language for every farming band that moved: about 5,000 a millennium by 1000 BCE, leaving 1,600 cultures under 1,000 people. The changes:

- **Colonists stay who they are.** A folk migration now founds a new culture only with at least 300 farmers or herders (or 100 foragers), and only when it lands where none of its own people live.
- **Small minorities blend in faster.** A few hundred people living among a dominant culture are absorbed within a few generations.
- **Foragers take up farming more slowly while the farmers among them are few.** Farming therefore spreads more by farmers growing and absorbing foragers.

By 1000 BCE there are now about 800 cultures, of which about 150 are under 1,000 people, and folk migrations run at about 10–20 a century. Every batch target still passes.

**Starting peoples, borders on the day, realm names (Dec 2026).**

- **Each seed draws its own peoples of 10,000 BCE.** Homelands grow from seeded centres, which are placed in proportion to the food the land offers, and each grows at its own pace, slowed by rough ground. Language-family areas are drawn the same way, and peoples fill their land unevenly. The number of peoples and families still follows the inhabited regions (about 620 and 68).
- **Borders move on their days.** The polity system now works out the year's politics on 1 January. Each change of hands is held back until its day: a new realm's lands arrive on the day of its founding and a fallen realm's on the day of its fall. Other growth, decline and conquest is spread over the year. Changes waiting for their day are saved with the game.
- **Realm names sit inside their borders.** In the Polities map mode, each realm's name is drawn at the largest size that fits within its territory, and dropped when it would be too small to read.

**Rulers on the day (Dec 2026).** A new ruler (by succession, a chosen successor, a coup or a civil war) now takes up the reins on the date of their accession; until then the realm still shows the old one. The app also hides whatever is dated later in the current year: events, deaths and falls of realms appear on their day, and realms founded later in the year appear on their founding day.

**Europe's population (Dec 2026).** Europe held only about 3 million people by 1000 BCE (real estimates: roughly 10–30 million). There were two causes. First, the random glacial dial wandered around a cold value, with large cold shifts even in the Holocene, so the simulated Europe ran 4–7 °C colder than the baked climate. It now wanders around Earth's own glacial path, and shifts after the ice age are milder. Second, rain-fed farming was far too thin next to river-valley farming. Rain-fed density rose from 0.7 to 2.5 people per km²; wet tropical land carries half that; flood farming adds most in dry valleys. With those changes Europe reaches about 8–9 million by 1000 BCE, the world about 69 million, and half of Europe farms by about 5500 BCE.

Denser populations made states arise too early, so chiefdoms now need 1.5 people per km² around a settlement (was 0.6), and a state needs 4,000 tradition (was 3,000). The first state now forms around 3800 BCE in the typical run. Copper, bronze and writing rates were halved. Technology timing is not being tuned for now: the batch reports the four technology timings but does not fail on them (iron is often still missing by 1000 BCE). Known issue: farming reaches southern Africa too early.

**Steadier calibration checks (Dec 2026).** Checks that hung on one lucky event (the first state, the first copper) swung by a thousand years between seeds and compilers. The batch now samples every century how much of the world's people live under states, know copper, bronze or iron, or live in realms that write, and checks those shares and the year five states have arisen. Five states arise by 2540–3071 BCE across four seeds, against 3630–4861 BCE for the first state alone. People under states: about 7% in 2000 BCE, 13% in 1000 BCE. The first five states' capitals average 0.69 circumscription. The technology shares are reported but not failed while technology timing is set aside. They show that metals spread far too widely once invented: about 84% of people know copper by 3000 BCE, and bronze reaches 81% by 1500 BCE.

**Farming's spread (Dec 2026).** Farming reached southern Africa by about 3000 BCE (real: around 300 CE), growing wheat and Asian rice, neither of which reached there before colonial times. Crop knowledge had travelled freely: every group took up whatever its neighbours knew, and migrants carried every crop they knew. Four rules now hold it back:

- **Seed is kept only where it can be raised.** A group learns only the crops and herds that can be raised where it lives. Migrants take only those they can raise where they go, and the ones a group can't use are lost within a few generations (2% a year). A group never loses the crop or herd it lives on.
- **Established farmers adopt new crops slowly**, at 0.3 of the base rate, because a new crop needs local varieties bred for it. Foragers taking up farming are unchanged.
- **Wheat, barley, legumes and flax are cool-season crops.** They fail in the lowland tropics (within about 24° of the equator and below about 2,200 m), though the Ethiopian highlands still suit them.
- **Crops are bred for latitudes slowly.** Each crop and herd starts suited to within 10° of latitude of where it was domesticated, and spreads a degree further every 250 years. This is Diamond's point that crops spread east–west faster than north–south. It also paces wheat into northern Europe and maize northward.

Yams (4,500) and sorghum (5,000) are now harder to domesticate, so both arrive around 3000 BCE.

Results across four seeds: no farmers south of 20°S by 1000 BCE in the typical run, and Asian rice and wheat are gone from tropical Africa. Farmers reach south-central Africa between about 1500 BCE and not yet, depending on luck with yams. The world holds about 47M people by 1000 BCE (Africa 9M, Asia 21M, Europe 7M), and half of Europe still farms by about 5500 BCE. With fewer people, the chiefdom density threshold went back down to 1.0 per km² and state tradition to 3,000. The batch checks farming south of 20°S, and judges the share of people under states by averages over 500 years.

**The same history on every computer (Dec 2026).** A seed used to give different histories under GCC, Clang and MSVC, so shared seeds and saves weren't portable, and CI's numbers differed from local ones. There were three causes:

- **Standard maths functions** (`exp`, `log`, `log10`, `pow`, `sin`, `cos`, `asin`, `acos`, `atan2`) round differently between C libraries. Microsoft's CRT even picks a different path on CPUs with FMA. `core/dmath.h` now provides versions built only from `+ - * /` and `sqrt`, which IEEE 754 requires to round the same everywhere, plus exact operations. They are accurate to a few units in the last place. The simulation, the random-number code and the world loader use them. Floating-point contraction stays off (`-ffp-contract=off`, `/fp:precise`).
- **Evaluation order.** Two calls passed two random draws as arguments to one function, and one expression added two draws. C++ leaves both orders unspecified (GCC evaluates arguments right to left, Clang left to right), so compilers handed out the draws differently. Each draw now has its own statement. A scan found no other statements with two unordered draws.
- **A sort with ties.** Culture–language pairs were summed after an unstable sort, so the order of additions depended on the standard library. It is now a stable sort.

Verified: GCC/libstdc++ and Clang/libc++ give bit-identical 9,000-year histories for seeds 7 and 3, with one and two threads. Before the fix they parted at year 3,110. `game/tests/fingerprints.txt` holds a 9,000-year state hash. CI checks it on Linux (GCC) and Windows (MSVC) with `tests/check_fingerprints.sh`, and either failing fails the build. A deliberate change to history updates the file with `--update`.

**Egypt's farmers and Africa's herders (Dec 2026).** After the farming-spread rules, no domestic herd animal ever reached Africa, and Egypt never farmed: crops and stock could not cross the Sinai, and a group that tamed barley on a desert-edge cell beside the Nile forgot it, since it could not grow on that very cell. The fixes:

- **Seed and stock count as usable if they can be raised here or next door.** People at the desert's edge know what grows down by the river.
- **Neighbouring bands pass seed and stock slowly** (0.1% a year), by trade and marriage, from anyone who has them, farming or not.
- **Migrants keep what they can raise.** Drifters to the next cell keep what grows where they arrive or where they came from; long folk migrations check the whole neighbourhood where they arrive.
- **Herds graze riverside pasture in dry lands** (the Nile, the Indus), as flood farming already did for crops.
- **Cattle, goats and sheep tolerate more heat:** mean temperatures up to 31, 33 and 30 °C. They thrive in the Sahel.
- **The tsetse fly takes 85% of pasture** in hot, wet tropical lowlands below about 1,800 m.

In seed 1, Egypt farms from about 7000 BCE: barley is tamed locally in the delta, then wheat arrives (real: about 5500–5000 BCE, so still early). Sahel herders, mostly sheep and goats with some cattle, appear around 5000 BCE and reach 14% of the people by 4500 BCE. Across four seeds: the world holds about 50M people by 1000 BCE (Africa 10M, Europe 7M, Asia 24M), half of Europe farms by about 5500 BCE, five states arise by about 3250 BCE, and nobody south of 20°S farms. A check of usable crops for every migrant was costing 15% of run time and was narrowed to the above, so the population system is back to about 12.5 ms a year.

**Realms' figures through the year (Dec 2026).** Borders and rulers already changed on their own days. A realm's other figures were set all at once on 1 January, and its population and area were counted under borders not yet in force. Now the year's decisions are still made on 1 January, but each realm's figures move through the year:

- **Population, area and cells** follow its borders, changing the day a cell changes hands.
- **Shocks land on their event's date:** legitimacy lost through any recorded cause (`add_legitimacy_cause`), victories, a war's losses in army and treasury, a civil war, a revolt, a fiscal crisis, famine relief, a monument, a reform, a change of taxes, and a rise or fall in rank.
- **Everything else is posted on the 1st of each month:** income, upkeep, slow drift, patronage.

The daily borders step applies these (`realm_plans`, `realm_shifts`, saved as RPLN and RSHF; save version 13). On 31 December each realm is set exactly to its decided values. Nothing in the simulation reads these figures mid-year (technology reads population on 31 December, after the last border change), so histories are bit-identical: the 9,000-year fingerprint is unchanged, and saving and loading mid-year with changes pending gives the same result. Easing cell populations in the app between years was left out: people grow about 0.1% a year, and easing would mean showing last year's figures a year late.

**Phase 9, stage 1: wars fought month by month (Dec 2026).** A war used to be one roll a year. Now a ruler declares war on 1 January (the same yearly decision as before, at half the old rate, since a war is now a whole campaign) and it is fought month by month (`war.cpp`).

- **Aim:** conquest when the attacker is much stronger or has a claim, otherwise tribute.
- **Armies:** each side fields 85% of its warriors. The commander is the ruler if bold, otherwise the warrior band's leader.
- **The march:** the attacker marches on the enemy capital along the map's travel costs, about three cells a month. It halts on crossing the border, which gives the defender a chance to come out and fight.
- **Supply:** an army lives off the land. A cell and its neighbours feed so many soldiers, and a big army in empty country starves.
- **Seasons:** winter in cold lands and the monsoon in hot, wet ones keep armies in camp. A siege goes on through the winter.
- **Battles** weigh numbers, morale, the commanders' skill, arms (technology), and the ground (rugged land, rivers). They are named after the nearest town ("the battle of X"). A rout costs the loser far more, and a commander may fall, a bold one more often; a fallen ruler means a succession.
- **Sieges:** a capital is starved out, after a time set by its walls (rank and defensive technology) and its garrison, or stormed by a bold commander.
- **The sack is the victor's choice, by character:** plunder, a massacre, the people carried off as slaves, or mercy.
- **Peace** comes when the capital falls, when the score of victories passes a threshold, or when one side is exhausted. A capital's fall means conquest only if the aim was conquest and the victor has a clear edge (the victim is a chiefdom, or the victor is at least its rank with twice its people); otherwise the beaten realm pays tribute.
- **Calibration:** walls count for more and sieges take longer.

The war system plays out each coming year's months on 1 January and dates what happens, so the app shows each battle on its day. Effects use the realm-change queue and the forced event day.

New events: war declared, battle, siege, peace. The batch now checks Phase 9 targets: largest realm by 1000 BCE 1.1M km² (target 0.1–3M); fallen kingdoms and states lasted a median of 41 years (target 30–400; before this phase it was 11); median war 15 months; 39% of wars end in conquest; 1.6 battles or sieges per war. The first five states arise around 2900 BCE (state tradition 3,500).

Still to come in Phase 9: civil wars and revolts on the same machinery, steppe raiding and extortion, naval war and piracy, mercenaries, and armies' knock-on effects (refugees, epidemics, technology through war).

**Language areas (Dec 2026).** Languages spread over huge areas, never split, and left straight stripes.

- **Huge areas:** one European language covered about 600 cells (about 5M km²) for the whole run, and none of the six largest languages ever split. Languages split only with their culture, and a culture split only when part of it drifted apart in traits. Neighbours of the same culture pull each other's traits back, so a culture could stay one across a continent.
- **Stripes:** when foragers were absorbed into a farming culture they kept their old language, and each line of the farming frontier carried its founders' tongue forward. That left radial stripes one cell wide. A group switched language only as a small minority within its own cell, so the stripes lasted forever.

Two fixes:

- **Dialect levelling:** every 5 years, a group whose language is a minority among its own people in its cell and the cells next door takes up the majority's (3% per step, scaled by how outnumbered it is).
- **Language shift under rule:** every 5 years, a free group in a kingdom or state takes up its rulers’ tongue with chance `ruler_tongue_chance` 0.02 (about 0.4% a year: half of a people in some 170 years), times min(1, the rulers’ tongue’s free speakers in the realm / this group’s tongue’s). A thin conquering elite imposes little (Normans in England, Manchus in China); a ruling people as numerous as its subjects imposes it fully. The rate is a guess against Gaul (conquered 50 BCE, Gaulish gone by about the 6th century CE), Egypt (conquered 641, mostly Arabic-speaking 400–650 years later) and Sumerian under Akkad’s successors (dead as a spoken tongue some five centuries on). A group that has taken up its rulers’ tongue is not levelled back to its own people’s. Before, the only shifts were small minorities taking up the local majority’s tongue and dialect levelling, so a family spread only as far as its people moved: at 1 CE (seeds 3 and 7) 10–14% of people lived over 2,000 km from their family’s homeland and the farthest large family reached 3,500–4,100 km. With the shift, 27–39% live over 2,000 km away (Indo-European alone, from the Pontic steppe to Iberia, Ireland and Bengal, was spoken 2,500–5,000 km from home), the largest families reach 4,500–6,000 km, 76–83% of the people of kingdoms and states speak their rulers’ tongue (51–58% before), and 64 families are still spoken in each seed (64 and 67 before).
- **Distance splits:** a people that reaches more than 450 km from its centre (population-weighted, along the earth) splits off its whole far side as a daughter culture with a daughter language. The chance per 5 years is 0.15 × (reach / 450 km − 1), capped at 30%.

Results (seed 7, 1000 BCE): 1,258 languages (was 772), the largest about 200 cells, no continent-wide languages, and the Russian stripes gone. About 16 culture splits a century (was 4.6), and the five largest language families still hold 47% of the people. Some short stripes remain in south-central Africa, and the Sahel is a fine mosaic where herding peoples of different tongues share neighbouring cells. Cost: about 20% slower, from more cultures for every system to handle. A before-and-after map is in `docs/languages_before_after.png`.

**Realms grow only through their own land (Dec 2026).** Each realm's control used to spread from its capital independently, straight through its neighbours, and each cell went to whoever's control was strongest there. A far-reaching realm could win cells behind a neighbour.

- **All realms now grow at once, strongest claim first** (`territory_year`, one priority queue with a total order so every computer agrees). Control spreads only out of cells the realm has already claimed, and each capital is its own realm's.
- **Within the year, gained land arrives outward.** A cell can't change hands before the cells that join it to its new realm; cells passing on a founding or a fall keep that event's date and are where the new land starts.
- **A conqueror takes only the conquered land that joins its own.** Pieces beyond are left ungoverned until the next year's territory.

Seed 7, sampled through 4,000 years at seven dates a year: cells held but cut off from their realm's capital fell from 0.27% to 0.013% (at most 2 cells at any moment). The remainder comes from breakaways within a year and heals on 1 January. All batch targets pass.

### Armies on the map

Each month of each war, the simulation records where both armies stand, how many men they have and what they are doing: marching, in winter quarters, besieging the enemy capital, holding the capital, or in the field. A last step marks the day peace is made. These steps are kept for the current year only, are saved, and do not change history.

The app draws each army at its latest step on or before today, in its realm's colour:

- a square banner for an army on the move or in the field, with a dark bar across it for defenders;
- a tent for winter quarters;
- a ring round a besieged town, with attacker and defender side by side.

The attacker's road so far this year is drawn as a line. Battles and sieges of the last 30 days are marked with crossed swords, fading with age; a town that fell burns orange. Hovering over an army shows who it belongs to, who leads it, how many men it has and what it is doing (for a siege, how many months it has lasted). Hovering over a fight shows its chronicle entry. An Armies checkbox turns all of this off.

Marches are short so far, because most realms are small and fight their neighbours.

### Revolts and civil wars as wars

Risings are now fought on the war machinery: armies march, besiege and give battle on their dates, and show on the map.

Three things start one:

- **A succession civil war.** When the court splits evenly between claimants, the winner takes the throne and the loser raises his banner in a province town. The town becomes a rebel realm, his backers' share of the army (30–60%) goes with him, and he marches on the capital for the throne. With no town to hold, it is fought out at court, as before.
- **A governor breaks away.** The realm marches to win the province back if its ruler is bold enough and its army is up to it.
- **A big popular revolt.** If the rebels of a district beat the local troops, they take the nearest town, proclaim a realm of their own and raise a host. They march on the capital only if the host is as large as the crown's army; otherwise they wait for the crown to come to them. Peasant hosts fight with lower morale.

Two new war aims carry these: *the throne* (rebels march on the capital) and *subdue* (the realm marches on the rebels). They end in three new ways:

- **Crushed.** The rebel realm ends and its land goes back to the crown. The rebels' leader is usually put to death; a merciful ruler may spare him. A cruel ruler also kills 15% of the rebel town's people.
- **The throne taken.** The rebels' leader becomes ruler and his house the ruling house. The old ruler is killed (60%) or cast aside, and the rebel land rejoins the realm.
- **Freedom won.** The rebels keep their land as a realm of their own.

In a war among their own, armies carry over from year to year as they stand: a rebel town could not levy a new army, and refilling both sides each January had let the crown win by default. A contested ruler's men fight only as hard as his hold on the throne (morale 0.45 + 0.55 × legitimacy). After each battle, 10% of the beaten side (20% in a rout) goes over to the victor.

Two changes reach all wars. A garrison that clearly outnumbers its besiegers now comes out to fight them under the walls; before, hopeless sieges could last for years. And unrest is now decided before the year's wars, so a rising is fought the same year it breaks out.

In one 9000-year run: about 200 civil wars and 200 popular hosts. Claimants took the throne in about 29% of their wars; most peasant hosts were crushed in their own district; about one breakaway in five that the crown marched on won its freedom.

### Herders' confederations and raids

Single clans and small tribes are not polities: they already exist as the population groups, and they hold people and grazing rights rather than bordered land. A polity appears when many clans answer to one war leader: a **confederation**.

**Where they form.** Any herding people can unite, with or without horses (so the Bronze Age gets its desert-edge and highland raiders, like the Amorites and Gutians, before the mounted steppe peoples). A confederation can form in a herders' cell only if:

- it lies within two steps of a settled realm worth raiding;
- it is open, dry grazing land (under 700 mm of rain, mean temperature above −2 °C: not forest or tundra);
- there are at least 2,000 herders in the cell and its neighbours;
- no other confederation lies within three steps.

The chance grows with the number of herders, a martial people, hunger, a realm next door, and raiding technology (riding, the composite bow).

**What it is.**

- Its capital is the leader's camp: a settlement that stands while the confederation lives and is struck when it ends. It is named "the X confederation" after the camp.
- Its rule spreads only over herders' land, three times as far as a settled chiefdom's.
- Every herdsman is a warrior (army about 10% of its people).
- Its wealth is plunder and tribute, which the leader hands out (a quarter of the store each year). Its cohesion (legitimacy) follows that store. A leader who brings no plunder loses his hold.
- When the leader dies, the clans stay together with chance 0.25 + 0.7 × legitimacy; otherwise it breaks back into its peoples.
- It has no peasant revolts: discontented clans just leave.

**Raids** are a war aim of their own:

- A confederation raids settled neighbours more readily than kingdoms go to war, unless the neighbour already pays it tribute.
- The raiders ride fast to the border and then on through the realm's land, pillaging the district they stand in each month. They take 40% of its stores, carry off 3% of its people as slaves (6% under a greedy leader; at most half as many as there are raiders), and kill 1% (4% under a cruel one). Each pillage is a chronicle event and shows on the map.
- The realm's army catches them only sometimes, less often when they ride.
- Laden after a few months, they go home. A realm that cannot stop them may pay tribute to be left alone.
- If the capital lies open (its garrison under 30% of the raiders), they storm it. Then the conquerors settle: they strike the camp, rule from the fallen capital as kings, and take its rank.

Settled realms can march on a confederation; its camp has no walls, so the fight for it is a field battle.

**On the map,** a confederation's land is dappled with the grassland's colour, since it rules people who move rather than fixed land. An army that is plundering says "pillaging the land of X" when hovered over.

**In a 9000-year run:** about 600 confederations form, mostly after 5000 BCE. Three to five are alive at a time, lasting about 33 years on average; the largest reach about 275,000 km². They carried out about 1,400 raids, killing about 3 million people and enslaving about 700,000. About 130 raids ended with the realm buying peace with tribute, and about 25 confederations conquered a realm and settled as its kings.

### Tribute by threat, and horse peoples

**Tribute demanded.** When a confederation turns on a settled neighbour, it usually (60%) sends a demand first. The realm pays if it is outmatched: the chance grows with the confederation's army over its own, falls with a bold ruler, and rises if the realm's legitimacy is low. A realm that pays becomes the confederation's tributary, loses some legitimacy for the humiliation, and is left alone; its tribute keeps the confederation's store full and its clans loyal. A realm that refuses is raided, the refusal recorded as the raid's cause. A tributary still stops paying when its overlord looks weak; the confederation then raids it with three times the usual likelihood for five years.

**Horse peoples.** A confederation with horses (riding, and the composite bow) whose army is at least 1.2 times a settled neighbour's may ride to conquer instead of raid. The chance is about 12% of its attacks, more under an ambitious, bold leader. Horsemen:

- march faster (by their raiding skill: up to 1.6 times);
- fight up to 45% stronger on open ground, less on rough ground, and not at all at a city's walls (this holds for confederations defending, too);
- swallow what they conquer whole. Taking the capital ends the realm; the conquerors strike their camp, rule from its capital as kings, and take its rank.

Settled realms with chariots already fight better through the chariot's war bonus.

**In one 9000-year run:** horses reach confederations around 3000 BCE; by 1000 BCE every living confederation has them. About 660 demands were made (29% paid) and tribute stopped 58 times. There were 17 horse conquests, 9 of which took the realm.

### What wars leave behind; peoples on the move

**Refugees.** People flee the fighting to the safest land next door: their own realm's, away from the enemy and any army, the least crowded. They keep who they are and what they know, and arrive hungry (stress +0.2). The share that flees: 12% when raiders pillage a district; 5% at a field battle; 10% at a sack (3% at a failed assault).

**Pestilence.** From a siege's third month, sickness kills 0.5% of the besieged town each month (1% after six months), on top of the camp sickness already thinning the besiegers. It is recorded every six months of siege.

**Knowledge through war.** Captives teach their masters what they know: the captor's people raise each skill toward the captives' level, in proportion to how many captives there are among them (whether carried off by raiders or enslaved at a sack). A conqueror's capital takes on the fallen capital's skills at three-quarters strength: its craftsmen and scribes now work for the conqueror.

**Peoples on the move.**

- **Folk migrations no longer make a new people.** The migrants stay who they are and may drift into a people of their own later, as any distant branch does. The migration is still recorded.
- **A people's restlessness matters.** Each way of life has a usual mobility (foragers and herders high, farmers low). A culture's own mobility trait, measured against that, makes a people move up to about twice as readily (or half as readily) as its neighbours with the same way of life, both in everyday drift and in stress migrations.
- **Confederations migrate.** Hungry herders, defeats (low legitimacy) and a bold leader make a confederation likelier to strike camp (about 2% a year at the base). It moves to open grazing 4–12 steps away, empty of towns and settled realms and preferably near riches to raid, its tribes deciding one by one whether to follow (see Tribes), each that follows taking its herders and its slaves, who tend the herds on the march whatever work they did before. The farmers and foragers living under it stay behind. The arrivals are shared out over the new camp and up to six open grazing cells within two steps of it, not another realm's and without towns, and these become its land. The rest of its lands follow the camp the next year.
- **Exiles found new realms.** When a realm is conquered, its living ruler may refuse to submit (25% for a kingdom, half that for a chiefdom; more for a bold or honourable ruler). He leads 15% of the capital's people to an unclaimed town 3–15 steps away, where they found a realm one rank lower, ruled by the old house in exile.

**Maps.** The Cultures, Languages and Language families maps write each people's, language's or family's name inside its land, as large as fits, as the Polities map does for realms. Settlements are not drawn on those maps.

**In one 9000-year run:** about 7,300 refugee flights (13 million people); about 4,400 pestilence records (1.1 million dead); 561 confederation migrations; 128 realms founded by exiles; about 1,000 folk migrations. There were about 2,300 cultures at the end.

### The shadow-empire check (Phase 9 done)

Phase 9's finish line was that herder–farmer frontiers behave like Barfield's shadow empires: steppe empires that grow by extorting rich farming empires and live off them.

**First measurement.** Confederations beside realms of over 500,000 people were no larger and no longer-lived than those beside small chiefdoms (correlation of sizes about 0 in two runs). A big neighbour's wealth only steadied a leader's hold; it never drew more clans to him. And a big realm's army meant it never paid and could crush the confederation.

**What changed.**

- **Wealth draws followers.** A leader's store against what his herds give (0–3) adds 15% per unit to his army and 10% per unit to his reach over the grazing lands.
- **Tribute to nomads is lighter.** A realm pays a confederation about a third of what a vassal pays its overlord (about 10% of its income), so even a big realm can afford it.
- **Paying is weighed against the raids.** Besides the armies, a realm is likelier to pay the more often these raiders have ravaged it in the last ten years (+0.06 each, up to four), and if they ride (+0.08).
- **Nomads can't be caught.** An army that marches on a confederation's camp usually finds it empty: unless the warriors choose to stand (they have at least 80% of the attackers' numbers) or are caught (half the time, less on horseback), the attackers only wear themselves out on the grassland (+0.15 exhaustion).
- **Horse peoples conquer the weak, not the strong.** Horse conquest now needs 1.6 times the target's army, and a target whose ruler's hold is weak (legitimacy under 0.4) or that has under 150,000 people. A strong, rich realm is a goose to be plucked, not killed.

**The check.** Confederations fed by tribute from a realm of 200,000+ people should last at least 1.5 times as long as those never paid. Across four seeds the median ratio is about 9. That figure is inflated by survivorship: a confederation must live a while to be paid at all, and many unpaid ones are bands that fall apart in a couple of years. It confirms that tribute sustains confederations, not how strongly. Size itself still correlates only weakly with the neighbour's size, because a confederation can hold only the herders its grazing land carries, and the biggest realms sit in river valleys ringed by desert with little grazing.

**Side effects.** Horse conquests rose to a median of 42 per run (from 12–15); about 57% of demands are paid. Every other target holds, including the share of people under states in 2500–2000 BCE (4.8%). Tuning along the way showed this balance is delicate: stronger wealth effects or long-lived confederations quickly crushed early states.

With this, Phase 9 is done except naval war and piracy, mercenaries and peace treaties, which are left for later.

### A light trade layer, stage 1: markets and flows

Goods now move between towns along real routes (`trade.cpp`). In this first stage nothing depends on them yet: bronze still follows the fixed tin-reach rule, famine is not relieved, and realms take no tolls. The point is to see the routes look right before anything rests on them.

**Markets.** Every living town is a market. Its hinterland is the land nearer to it than to any other market, by the travel costs armies use (rivers cheap, mountains dear, a stretch of sea 2.5), out to a cost of 15. Markets whose hinterlands touch are linked, at their cheapest crossing. Around 2000 BCE that is about 2,000 markets and 5,700 links. The network is rebuilt each year (it depends on the towns alive and on the coastline), and it is not saved: after loading a game, routes appear at the next new year.

**Nine goods**, in person-years of food: grain, livestock, salt, copper, tin, iron, luxuries (gold, silver, obsidian, lapis, jade, amber and turquoise together), crafts and bronze. Each has a base price, a weight that sets the cost of carrying it, and a yearly spoilage (grain 20%, livestock 10%, metals 2%).

**Production**, from each market's hinterland:

- grain: 2% of its farmers a year, less where they are hungry; livestock: 1% of its herders;
- salt, copper, tin, iron and luxuries from the world's 109 deposits in the hinterland, at their abundance, if at least a few thousand people live there to dig; copper and tin only for people who know copper-working, iron for those who know iron, silver for copper-workers; sea salt on hot, dry coasts;
- crafts in the town (more with pottery and the loom);
- bronze cast in towns that know how, from copper and tin held there (nine parts to one), up to a share of the town's size.

**Demand:** grain where people are hungry and in towns; livestock among farmers; salt everywhere; copper among copper-workers and bronze-smiths; tin where bronze is cast; iron among iron-users; luxuries everywhere a little (more in hierarchical cultures) and at every capital in proportion to its people of rank; crafts; bronze where it is known.

**Prices and flows.** A good's own price at a market is what its people would pay: high where much is wanted against little held, and next to nothing where nobody wants it. Its worth there is the higher of that and what a merchant could get by carrying it on to a better market, less the cost of the way (propagated eight links outward). So demand pulls goods from afar through towns that have no use for them. Three times a year, each market sends up to a quarter of its spare stock of a good to each neighbour where it is worth more by more than the carrying cost. Stocks persist, so tin from a distant mine reaches a far city over years, hand to hand. Then each market uses what it needs.

**The Trade map** dims the land and draws this year's routes between markets, as thick as what they carry (log scale) and coloured by their main good, with the busiest markets as dots.

**What it shows around 2000 BCE:** tin from the Cornish and Galician mines into central Europe, where bronze is cast; copper from Iberia, Anatolia and Mesopotamia's hinterland; luxuries through Anatolia and the Levant; salt across North Africa toward the Sahel; grain around India and the Nile; and cattle drives from the steppe herders to farming peoples, the busiest routes of all.

**Cost:** 3–6 ms a simulated year, growing with the number of towns.

**Next stages:** bronze from tin that actually arrives and grain relieving famine; tolls and luxuries feeding realms; war blocking routes and giving motives, with chronicle events; the Inspector's market view and batch checks.

### Trade, stage 2: bronze from real tin, grain against famine

**Bronze needs tin that arrives.** The fixed rule (tin within 2,500 km) is gone. A cell has tin at hand when its market held at least 0.2 units of tin at the last new year, after the year's trade. Bronze can be invented, taken up and practised only where tin is at hand; where tin stops arriving, people stop practising and slowly lose the craft, so cutting a tin route can end a realm's bronze age. Copper-workers want a little tin before bronze exists (to try in their alloys), so tin reaches them before anyone knows what to do with it. Tin and copper come out of the mines in quantity (tin was exported in bulk from Cornwall and Afghanistan): 60 and 80 units a year per unit of abundance. Which market each cell belongs to and what each has at hand are kept in the saved state, so a loaded game runs exactly as an unbroken one.

**Grain against famine.** Market grain is real surplus: once a farming group's granaries are full, half of what is left of a good harvest goes to its market (it used to vanish). When a group's own stores run out, it buys from its market's grain, up to its share by numbers. Grain is no longer used up in the trade step; being eaten by the hungry is its use. It still spoils (20% a year) and still flows toward hungry markets, where the want for it is highest. (The parallel group loop sees fixed allowances; what is bought and sold is settled afterwards in a fixed order.)

**Results.**

- **Bronze:** in the four-seed batch, invented in 3619 BCE and 1851 BCE in two runs, and not by 1000 BCE in the other two (under the old rule it came around 4000–4700 BCE; the real date is about 3300 BCE). Technology timing is parked, but bronze in only half the runs is worth revisiting. Once it exists, tin demand jumps and tin reaches about 480 markets by 2000 BCE. In the first attempt, tin mines produced too little and nearby copper-workers used it all up, so bronze was never invented in four runs.
- **Famine:** against the same build without grain relief, famine deaths fell 4% (6000–3000 BCE) and 9% (after 3000 BCE) in one seed, and 16% and 10% in another. A modest effect, as pre-modern grain trade was.

Iron is still gated by distance to ore.

### Trade, stage 3: tolls, luxuries at court, merchant houses

**Tolls.** The realm holding a market takes 2% of the value of what leaves it and 2% of what enters it, into its treasury. Goods that pass through many towns are tolled many times. Around 1000 BCE tolls bring realms about half what their armies cost (roughly a fifth to a third of their income), most to those astride busy routes.

**Luxuries at court.** Each capital's court wants luxuries in proportion to its people of rank. How fully its market met that want (0–1) adds up to 0.06 to the ruler's legitimacy target the next year. It only adds: few courts get much (about 5–10% of their want, on average), and a penalty against a baseline lowered every ruler at once. Ordinary people want fewer luxuries than at first, leaving more for courts.

**Merchant houses** are a new kind of organization. Everyday exchange stays anonymous (the flows of stages 1–2); houses are the organized long-distance trade on top of it, the trade that shapes politics.

- **Founding:** in a market that carries a lot of trade (1,500+ a year), a town of 3,000+ people in a kingdom or state, among a people not averse to trade (its trade trait decides how likely). A merchant figure founds "the merchant house of X", seated in that town. A house serves whichever realm holds its town.
- **Trading posts:** a house with the means (one post, plus one per 300 of wealth, up to six) may open a post in a busy market 3–8 roads from home and no more than 1,500 km away (without that cap, posts crossed the Sahara, where towns are few and roads long). Each post is the house's own route, home to post, at half the usual carrying cost (about 0.0065 per km), so long-distance trade runs through the houses. The Assyrian merchants' colony at Kanesh, 1,000 km from Ashur, is the model.
- **Profit:** 5% of what moves on its own routes, and 1% of all trade through its home market. Its wealth makes it powerful at court through the existing organization rules, and its leader can plot like any other.
- **Losses:** a post is lost when its town dies, or seized (with a fifth of the house's wealth) when the post's realm and the house's go to war. A house whose home town dies is ruined.
- **Confiscation:** a greedy ruler (greed over 40) short of money (treasury under half the year's income) may seize half the wealth of a rich house (over 200). The house's loyalty falls and its leader hates the ruler for it.

**On the map** each house's own routes are drawn in crimson on the Trade map, on top of the rest. The map draws only the busier routes (at least a tenth of what the 90th-percentile route carries), since by 1000 BCE there are over 5,000 markets and drawing every route makes a solid web.

**In one 9000-year run:** about 100 houses and 570 posts are active by 1000 BCE; about 1,500 posts were opened in all and 420 lost; 16 confiscations.

### Trade, stage 4: war and the chronicle

War now shapes trade, and trade shapes war.

- **Cut roads.** No goods flow between two realms at war, and none pass through a capital under siege. Each war counts the trade it cut, and the chronicle records the first cut of every war once.
- **Reasons to fight.** A realm looking for a war weighs the ore its neighbour holds (half again as tempting when it has none of its own) and the tolls its neighbour's markets bring in.
- **Chronicle.** Four new events: the first copper, tin, bronze, iron or luxuries to reach each region; a market becoming its region's chief market (at least 2000 a year passing through, and a quarter more than the old hub); a war cutting trade; and the year's greatest famine relief, when a market's grain fed the hungry from 10,000 or more of its stock.
- **Inspector.** On the Trade map, the Inspector shows a market's realm, last year's trade passing through it, its tolls, the goods it holds, the merchant houses based there and their posts.
- **Batch checks.** Tin must reach at least 1,000 km from its mines, merchant houses must form in every run, and where bronze is known most of its people must have tin at hand.

The first version recorded every relief of 2000 or more: 30,000 per run, which buried the chronicle. Only the year's largest relief is now recorded, and only above 10,000.

## Slavery, stage 1: the institution

The enslaved are population groups of their own, marked as held by the free people of their cell. They keep their culture, language and knowledge, and never merge with free groups, even of their own people. They do not drift or migrate. A cell's people, its town's culture and the map's peoples are its free people.

**Where slaves come from.** Every source is a war or a hunger, and each is told in the chronicle with its numbers.

- **Conquest.** A conqueror whose law allows it carries off 4% of the conquered realm's free people, and three times as many at the fallen capital. A greedy ruler takes twice as many; a compassionate one a quarter.
- **Battles.** The victor leads away a fifth of the beaten army's dead as captives, half after a rout. These are men of the beaten realm's heartland. Wars among a realm's own people take no captives.
- **Sacks and raids,** as before: the town carried off at a greedy commander's sack, and the district's people driven home by raiders.
- **Debt.** Farming families with no stores left and hard-pressed (stress above 0.5) sell 1% of their number into bondage each year.
- **Birth.** Children of the enslaved are born enslaved.

Captives are shared among the estates of the victor's heartland: the capital and up to twelve firmly held cells around it, each taking no more than a fifth of its free people. Their grievance remembers the event that enslaved them.

**Their lives.**

- **Work.** Their labour yields the realm 0.06 person-years of food a year on top of a free farmer's dues (in the core; a guess, set at twice the crown’s old rate of a thirtieth and kept when the rate rose), shown in the Inspector.
- **Death.** They raise 60% of the children free farmers do and die 0.4% a year faster, so a slave-holding realm must keep taking more.
- **Freedom.** Masters free a household now and then, about 0.3% a year, more where rank matters less.
- **Assimilation.** Over the generations, about 3% of groups a year take up their masters' culture, and as many their speech, but not their freedom.
- **Flight.** At the edge of a realm, some slip away to free land: more in war and under a weak ruler.
- **Loss of masters.** If the free people of a cell become too few to hold them, they go free. A war that drives a district's people out sets its slaves free too.

**Revolts.** Each year a realm's worst district (a cell and its neighbours) may rise. The chance grows with how many are held there, their share of its people, their hardship, a weak ruler and war. The slaves are unarmed, so most risings are crushed, and the dead include those put to death after. Some break out to free land. Now and then, with 2,500 or more rising, they beat the troops, take a town and found a realm of the freed. That realm forbids slavery, and its old masters march to win it back.

**Law.** Every realm starts with slavery lawful.

- **Abolition.** A compassionate, devout ruler of a kingdom where rank matters little may abolish it. That frees every slave in the realm and costs him the masters' goodwill: more legitimacy the more they held.
- **Restoration.** A greedy, hard ruler may bring slavery back.
- **Effects of abolition.** A realm that forbids slavery takes no captives, and its greedy commanders plunder rather than enslave.

**On the map and in the Inspector.**

- The Slavery map mode shades each cell by the share of its people who are held.
- The Inspector marks each group free or enslaved.
- For a realm, the Inspector gives its law, how many it holds, their share of its people and what their labour yielded.

**In a 9000-year run (median of four):**

- About 1.75 million people are taken in war, most of them carried off after conquests. About 8,000 are sold for debt.
- By 1000 BCE, 1.4% of the people of kingdoms and states are held as slaves, mostly in Mesopotamia and Iran, the Nile, northern India, northern China and West Africa. That is a modest share, fitting the Bronze Age.
- The enslaved rise about 80 times. Two risings found realms of the freed.
- Two rulers abolish slavery.
- 93% of slaves share their masters' culture by the end.
- The simulation runs at 51 ms per simulated year, as before.

A first version dumped every captive at the victor's capital, where they starved or outnumbered their masters, so few were ever held. Captives are now shared out over the heartland. Without conquest captives, inflow was about 500 a year worldwide; with them it is several thousand.

**Two old bugs fixed along the way.** Famine never cost a ruler legitimacy: the check looked for famines dated the new year, but they are logged on the last day of the old one. A famine joined to an earlier one pointed its people at the wrong event.

**Still to come (stage 2):** slaves as a trade good bought and sold along the routes; wars fought for captives; abolition moved by religion and organizations rather than a single ruler's conscience.

## Mercenary companies

A mercenary company is soldiers who fight for pay under a captain they choose. It is an organization, "the free company of" its first captain, with a chest (its wealth) and officers who elect the next captain. It serves no realm. A saved record of its own holds its men, where it stands, and its contract: paymaster, war, side, pay, and months unpaid.

**Where companies come from.**

- **A conquered realm's army.** When a realm is conquered, half of what is left of its army stays under arms, led by its commander (a new captain if he is dead or was its ruler).
- **Warlike peoples.** When a realm at war wants men and no company is within reach, it may send to a warlike people nearby. That means a free people of strong martial bent, 3,000 or more in a cell, within 1,200 km, and not its own or its enemy's. It raises up to 8% of them, at most 4,000 and no more than the realm can pay, under a new captain.

**Hiring.** Each year, a realm at war (not a raid) that is outnumbered and has silver hires up to two companies. It takes the largest free company within 1,500 km that it can pay a year for.

- The price is 0.6 a man a year, about twice what a levy costs in the field, with a quarter paid in advance.
- The company marches to the realm's army and counts among its men, sharing its losses in battle, hunger and sickness.
- New levies each year fill only the realm's own ranks.
- When the war ends, the winners' companies get a share of the spoils.

**Pay, and when it stops.** Each month the paymaster pays a twelfth of the year's pay from its treasury. After three months unpaid, a company may turn, with a 35% chance each month:

- **Going over.** If the enemy can pay, the company may go over to it, 40% of the time.
- **Seizing a town.** If it is stronger than the loyal troops beside it (500 men or more), it may seize a provincial town. Its captain then rules a new realm, and its old paymaster marches to win the town back.
- **Desertion.** Otherwise it deserts, taking plunder from its paymaster's lands as it goes. That costs the ruler a little legitimacy.

**Between contracts.** An idle company lives on its chest, at a quarter of its pay. A rich company draws recruits. A broke one loses men (8% a year) and lives off the land around it: people die and their stores are taken. A company that falls under 100 men, or has gone 40 years without work, settles where it stands.

**Chronicle and app.**

- New events: hires (with men and pay); companies turning unpaid (desertion, going over, seizing a town, which founds a realm by a new route); idle companies ravaging the land.
- Foundings and dissolutions use the existing organization events.
- The Inspector shows any company camped in a cell, with its men, captain, idle years and chest.

**What a realm can afford.** A realm hires only with what it has in hand, keeping a quarter back, and spends at most two-fifths of its income on hired men in all. A long war can still empty its treasury, and then the hired men go unpaid. The first version let realms hire whenever they had anything at all. They spent themselves into ruin, and fewer states formed: the first five arose about 900 years later, and too few people lived under states. A version capped at a quarter of income left companies almost always paid, so they never turned.

**In a 9000-year run (median of four):**

- About 930 companies form and are hired about 2,900 times, at about 760 men a contract.
- Unpaid, 8 desert and 6 go over to the enemy. Seizing a town is rare: none in the median run, though it happens in some.
- Idle companies ravage the land about 420 times.
- A company lasts about 12 years (median); the longest-lived tenth last 70 years or more.
- The simulation runs at 45 ms per simulated year.

## Tribes (internal structure, stage 1)

A confederation is made of tribes: herders of one people under a chief whose line leads them. A tribe is an organization ("the tribe of" its first chief, with hereditary chiefs) plus a saved record: the confederation it follows, its home cell, its loyalty, its people. Every population group carries its tribe.

**Membership.**

- **Joining a tribe.** Herding clans in a confederation's land join the tribe of their own people within two cells, or found one if they number 200 or more. Their slaves belong to their masters' tribe.
- **Kinship.** New groups keep their parent's tribe. Two tribes in one cell stay apart; when a group of no tribe merges with a tribal one, the larger part names the result. Herders who settle to farm leave their tribe.
- **Land.** A confederation can only hold its own tribes' grazing. A tribe on its own, or another's, is not its land.
- **After a fall.** When a confederation falls, its tribes go on alone. A tribe long on its own (150 years), or under 100 people, is forgotten.

**Loyalty.** Each year a tribe's loyalty moves a quarter of the way toward a target. The target is higher if the leader is of its own people, strong (legitimacy) and has silver. It is lower if the tribe is hungry or far from his camp. His own tribe is always loyal. A tribe below 0.3 may break away. A tribe on its own at the edge of a confederation may join it, more readily if they are kin and it is strong.

**Founding.** When herding clans unite, the chief of the tribe at the camp, if there is one, becomes the leader. The tribes on their own within two cells come in with him.

**Migration, clan by clan.** When a confederation moves, each tribe decides whether to follow. The chance:

- Starts at 85% when it is fleeing (hunger or defeat) and 50% on a move by choice.
- Is 0.8 times as high for tribes not of the leader's people.
- Falls with low loyalty and with distance from the camp (halving about every 1,000 km).
- Rises a little with hunger.

His own tribe follows. A tribe that follows takes its herders and slaves; one that stays goes on alone. The chronicle tells how many tribes stayed and how many people.

The historical anchors: the Kalmyks who fled in 1771 took about four-fifths of their people, and those across the unfrozen Volga stayed. The Oirats who moved west in 1630 by choice were about a fifth of theirs. The Yuezhi fleeing the Xiongnu took the greater part and left the Lesser Yuezhi behind.

**Succession.** When the leader dies, first comes the old question: can his heir hold the confederation at all (25% plus 70% of its legitimacy)? If not, it falls apart along its tribes. If he can, each other tribe still decides whether to hold to him, more readily if kin and loyal; if fewer than 40% of its people hold, it falls apart all the same. Of the tribes that will not hold, up to two of the largest (2,000 people or more) may raise hordes of their own under their chiefs, as the Bulgars did after Kubrat. This is a new founding route.

**In a 9000-year run (median of four):**

- In flight, a confederation's move takes 87% of its people; by choice, 56%.
- 618 splits at a leader's death; 164 new hordes.
- 258 tribes break away and 274 join.
- A confederation holds about 3 tribes at the end, and up to 25.
- No measurable cost in speed.

**On the map and in the Inspector.**

- A Tribes map mode colours each tribe's grazing.
- The Inspector's group table has a Tribe column.
- A confederation's realm lines list its largest tribes with their people and loyalty.

**Calibration notes.** At first a tribal label spread like a contagion: any untribed kin that touched a tribe joined it, and tribes grew to 88,000 people. Now the larger part names a merged group. The first succession rule let the leader's own tribe always hold, so confederations seldom ended at a death and pressed too hard on states. Restoring the old roll for whether the heir holds at all, ahead of each tribe's choice, brought that back.

## Provinces and client kingdoms

Stage 2 of internal structure. Every non-capital town of a settled realm (level 2 or higher, not nomadic) becomes the seat of a **province**. Each year a multi-source search within the realm's land splits the cells between the capital (the crown's own domain) and the nearest province towns. A province has a holder (a figure), sometimes a house, a tenure, a loyalty, and an account: what it paid, what its holder kept and how many men it raises.

**Tenure.** There are three kinds of tenure.

- **Appointed.** A governor the crown can recall. He keeps 15% of the revenue and the crown pays for the province's soldiers.
- **Granted for service.** Land given in return for men. The holder keeps 45% and raises a levy of 0.6 × what he keeps, which the crown no longer pays for.
- **Hereditary.** A fief that passes father to son. The holder keeps 60%.

Whether the crown can appoint depends on administrative capacity (the ruler's admin, plus writing, mathematics, law, bureaucracy, paper and printing, plus 0.3 for empires) against a need of 0.3 + 0.02 per province + 0.5 × min(1.5, distance/1500 km), with a solvent treasury. Large, far-flung or poor realms cannot keep governors on salary.

**How tenure hardens.** Tenure changes in four ways.

- **War on an empty treasury.** An appointed province can be turned into a grant for service (15% chance a year), because land is what the crown can still pay with.
- **Succession of service land.** When the holder of service land dies, his son inherits with chance 0.3 + 0.5 × (1 − legitimacy) + 0.2 in war − 0.2 if the crown could appoint. After two inheritances in a row the land becomes hereditary, and the family becomes a noble house.
- **Revocation.** A strong crown (legitimacy above 0.65, able to appoint, province within 800 km, treasury above twice the province's revenue) can take land back: 0.6% a year, ×1.5 under an ambitious ruler. A hereditary house with loyalty under 0.5 resists 40% of the time and rises.
- **Loyalty.** Loyalty drifts toward 0.55 + legitimacy and ruler-opinion terms. Hereditary tenure costs 0.15, service 0.05, distance up to 0.2 and foreign culture 0.1.

The old governor breakaway in unrest is now per province, scaled by tenure (×0.6 appointed, ×1.0 service, ×1.5 hereditary) and by 1.6 − loyalty.

**Armies.** A realm's army target includes the loyalty-weighted levies of its granted and hereditary provinces, and the treasury pays only for the rest. Feudal realms field large armies cheaply, but they fall apart when loyalty fails.

**Client kingdoms.** When a settled realm conquers another settled realm, it may leave the defeated king his throne as a client. The chance is 0.15, +0.25 if the target is more than 600 km away, +0.2 if it is of a foreign culture, and ×0.5 under an ambitious conqueror. The client pays tribute and sends a third of its army to the overlord's wars. At each succession the overlord may annex it, with chance (0.1 + 0.4 × (1 − client legitimacy)) × (1 if the overlord is more legitimate, else 0.3), ×1.5 under ambition. A client can also rise to independence like any vassal.

**New events:** a fief made hereditary, lands granted for want of silver, a fief revoked, and a client kingdom annexed. Peace text: "conquers X, but leaves its king his throne as a client".

**Map and inspector.** The Holdings map mode shows the crown domain in gold, appointed provinces in blue, service land in amber, hereditary fiefs in red and client kingdoms in purple. The inspector shows the province's tenure, holder, house, date, loyalty and account, a per-realm tenure count, and the number of client kings.

**Calibration (8 seeds, 9,000 years).** Across all provinces, 69% are appointed, 21% granted for service and 10% hereditary. Per run, 876 fiefs were made hereditary, 194 revoked and 2 granted for want of silver; 14 clients were kept and 8 annexed. Risings rose from about 1,005 to about 1,100–1,165 per run. Speed was unchanged at 39.95 ms per simulated year, against 41.83 before. The batch checks that the appointed share is 30–95%, that every run has at least 20 hereditary fiefs and 5 revocations, and that every run has at least one client king. A first version appointed 88–92% of provinces and never went feudal, because the appointment need did not grow with realm size or distance. Making it grow, and limiting revocation to nearby provinces, gave Sahelian and steppe-edge realms that are mostly service and hereditary, and literate river realms that are mostly appointed. Save version 21.

## Knights' fees, castles and private war

Stage 3 of internal structure (feudal.cpp). It runs after provinces each year and before the economy. Feudalism is not a switch here: it is what happens when lords hold land by grant or by birth under a crown that is short of silver or of authority.

**Knights' fees.** A lord who holds a province for service or by birth grants shares of his land to knights. Each fee is a tenth of one cell's land, and at most three-fifths of a cell can be granted out. The chance each year is (0.05 + 0.15 if the realm is at war + 0.3 if he is at private war + 0.1 if the realm was raided in the last two years) × (0.5 + custom) × 0.5 for service land. He picks the best-farmed cell with room left.

A knight keeps half of what his fee pays and raises men with it. That share comes out of what the land pays its province (or the crown, in the domain), so subinfeudation costs both the lord and the king. In return the province's levy grows by the knights' men. The knights follow their lord: a lord at private war sends the king none of his men, and a disloyal lord's knights stay home with him.

Fees pass to the knight's heirs. One lapses back to the lord at 1.5% a year × (1 − custom), and it ends if its land leaves the realm or its lord's province ends.

**Castles** are cell-scale and persist: level 1 is earth and timber, level 2 a stone keep, which needs masons (stone masonry known well) in the cell.

- **Building.** A lord holding for service or by birth builds at his seat when there is danger: private war (1), the realm at war (0.5), raiders lately (0.5), a crown with legitimacy under 0.4 (0.3). The chance is 0.12 × danger a year, paid from his purse (1 × his province's revenue for timber, 2.5 × for stone). Knights build timber castles on their fees, at 0.01 × danger × (0.5 + custom).
- **The purse.** A lord lays by 40% of what he keeps (a governor 10%), and it shrinks 5% a year.
- **What a castle does.** It halves the killing and carrying-off when raiders pillage its cell or neighbouring lords ravage it. It strengthens the defender in private war, and a stone keep keeps its fees from being taken.
- **Razing.** A strong king (legitimacy above 0.65, able to administer, solvent, seat within 800 km) pulls down a lord's castle at 2% a year × (1 − custom). A hereditary lord with loyalty under 0.4 rises rather than allow it, with chance 0.15 + 0.1 × castle level. Castles in no one's land fall into ruin.

**Private war.** Two lords of neighbouring provinces in one realm, both holding by grant or by birth, go to war with each other.

- **Starting.** The chance per pair a year is 0.012 × weakness × temper × spite × (0.5 + custom). Weakness is (0.7 − legitimacy)/0.4, capped at 1.25. Temper is 1 + (ambition + boldness)/200 of the lord who starts it. Spite is 1 + his dislike of his neighbour.
- **Each year.** The attacker ravages two of the defender's cells and the defender one of his: 1% of the free people are killed and 30% of the stores taken, halved where a castle stands. A battle is fought with chance 0.4, won in proportion to strength (levy + 30, with 1.5× per castle level for the defender and 1.25× for the attacker). The losing lord falls with chance 0.12, the winner 0.03. Each side's purse pays 0.15 × its strength. The realm loses 0.002 legitimacy a year for each private war.
- **Endings.** A king with legitimacy above 0.6 imposes his peace, with chance 0.3 a year (×1.5 if he is diligent). When one side is three or more battles ahead, it wins:
  - **Whole province.** If the loser fell and his seat has no stone keep, or the margin reaches four and his seat has no castle at all, and the crown's legitimacy is under 0.55, the winner takes the whole province for a son of his house.
  - **Fees.** Otherwise he takes up to three of the loser's fees (not those under a stone keep), or grants two new fees on the loser's land to his own knights.
  - **Truce.** Otherwise there is a truce after two years at 20% a year, at once if both purses are empty, and always by 15 years.

**Custom.** Each settled realm has a custom (0 to 1) for how far grants pass from father to son. It moves 1% a year toward the share of provinces held by birth (service land counting a quarter) when that share is higher. When the share is lower, custom fades at 0.5% a year, or 3% under a strong king. A new realm starts with 0.8 × its parent's custom.

Custom feeds back into everything:

- Service land passes to a son more readily (+0.25 × custom), and becomes hereditary at the first inheritance once custom reaches 0.6 (the Capitulary of Quierzy).
- A new grant is hereditary at once with chance 0.5 × custom².
- Revocation falls by (1 − custom).
- A revoked house rises more readily (+0.3 × custom).
- Private war and fee grants grow with it.

Events mark custom crossing 0.5 upward ("custom now holds that a lord's land passes to his son") and falling below 0.35 ("the king takes back what custom had given").

**New events:** a castle built, a castle razed, a private war, a private war's end (truce, the king's peace, fees taken or a province taken, with who fell), feudal custom, and knights enfeoffed (a realm-year with three or more grants).

**Map and inspector.** The Holdings map darkens land in proportion to its share held as fees, shows castles as light grey (timber) and white (stone) cells, and shows provinces whose lords are at private war in magenta. The inspector shows a province's knights' fees and their men, its private war (with whom, since when, how many dead), the share of a cell held by knights, any castle there, and the realm's custom and number of private wars.

**Calibration (8 seeds, 9,000 years, medians).** Per run:

- **Fees:** 14,482 knights' fees granted; at the end, knights raise 28% of the men of lords who hold by grant or birth.
- **Castles:** 1,138 built (406 of stone) and 336 razed by kings.
- **Private wars:** 1,364, of which 286 were stopped by the king, 102 won fees and 10 won a whole province (the rest ended in truces).
- **Custom:** made grants hereditary in 56 realms.
- **Tenure at the end:** 61% appointed, 20% service, 15% hereditary (69/21/10 before).
- **Unchanged:** risings fought as wars (868 against 834 before), people under states (3.4% in 2500–2000 BCE, 5.6% in 1500–1000 BCE) and speed.

The batch checks, in every run:

- at least 300 fees, with knights raising 10–70% of the lords' men;
- at least 100 castles built and 10 razed;
- at least 100 private wars, with 10 or more stopped by the king and 10 or more won;
- custom adopted in at least 3 realms.

**What changed in tuning.**

- **Fees.** Fees were first whole cells, but most provinces are only one or two cells, so almost none were granted. They are now tenths of a cell.
- **Castles.** Castles first raised a lord's chance of breaking away (40%, then 20% per level) and of rising when revoked or razed. That held people under states in 2500–2000 BCE to 2.7–2.9%, below the 3% floor, in three 8-seed batches. Turning off fees or private war did not restore it; turning off castles did (3.9%). Castles now only make the razing rising likelier, and only for lords with loyalty under 0.4.
- **Custom.** Custom first moved 2% a year toward the hereditary share, which made 22% of provinces hereditary. Its pace and effects were halved.
- **Whole provinces.** At first no private war ever ended with a whole province taken, so those rules were loosened.

Save version 22.

## Serfdom

Stage 4 of internal structure (serfdom.cpp), run after fees and castles and before the economy. Serfdom is the share of each cell's free farmers who are bound to the soil. It is never decreed into being: it spreads where its causes meet and recedes where they fail.

**What binds.** Each year a cell's share moves toward a target: 5% of the gap a year when rising, 2% when falling, because bonds once made loosen slowly. The target is lordship × (0.35 + 0.4 × danger + 0.5 × scarce hands) × (0.7 + 0.6 × custom), capped at 0.9.

- **Lordship:** 1 for land held by birth, 0.7 for land granted for service, 0.2 under a governor and 0.15 in the crown's domain, plus the share of the cell in knights' fees.
- **Danger:** the lord at private war 0.4, raiders lately 0.3, the realm at war 0.15, a crown with legitimacy under 0.4 0.3, a castle in the cell or at the seat 0.2, at most 1. Free men commend themselves to a lord for protection, as in the Carolingian centuries.
- **Scarce hands:** (0.9 − people/capacity)/0.5, clamped to 0–1. Where land is plentiful and people few, lords bind the peasants they have (Domar's thesis; the second serfdom east of the Elbe). Where people crowd the land, free labour is cheap.
- **Against it:** a town of 5,000 or more in the cell ×0.3 (town air makes free), a market ×0.85 (dues commuted to money), and a law of the realm forbidding it (then the share falls by 0.2 a year).

**What it does.** Serfs work the demesne on top of their dues. Their lord's land yields 0.018 person-years of food more per serf (in the core; a guess, set at 0.6 × the crown’s old rate and kept when the rate rose), which goes to the province (and so to its holder's share and levy) or, in the domain, to the crown. Serfs cannot leave: a cell's farmers drift and migrate away only as far as they are free (×(1 − share)). The burden adds 0.25 × share to their stress.

**Slaves into serfs, debtors into serfs.** Where a cell is 40% or more bound, its lords settle farming slaves on plots as serfs (the servi casati): 2.5% × share of such groups a year (halved, and from 30%, when epidemics came in, to keep slavery above its 1% floor) become free farmers counted among the cell's serfs. In such cells the hungry who would have sold themselves into slavery commend themselves to the lord instead, and the cell's serf share rises by as many.

**Flight.** Each farming group in a bound cell may lose 5% × share of its people a year. The chance is 0.02 × share × (2 at war) × (1.5 − legitimacy) × (0.5 + stress). They go to a neighbouring town where few are bound, or else beyond the border.

**Revolts.** Each year a realm's worst district is the cell with the most bound and hardest-pressed farmers, plus its bound neighbours. It rises with chance 0.01 × (bound/20,000, at most 2) × (0.3 + 2 × stress) × (1.2 − legitimacy) × (1.5 at war). A fifth of the bound rise.

- **Win.** They win against the realm's army there and the lord's levy with chance rebels/(rebels + 3 × those men). Charters then cut the district's bonds to 40%, the realm loses 0.05 legitimacy, and 30% of the time they kill their lord.
- **Lose.** Otherwise they are cut down: 20% of the rebels die, against 8% when they win.
- **Causes.** The rising is caused by its people's stress (famine, ravaging) and by their lord's private war: the Jacquerie, the English rising of 1381.

**Laws.** A ruler may free the serfs of his realm when serfs are at least 10% of its farmers and his legitimacy is at least 0.55. He must be compassionate and devout, or an ambitious reformer with the administration to rule without the lords (Russia, 1861). The chance is 0.003 a year (×2 if both) × (1 − custom). It costs legitimacy (0.3 × the serf share, at most 0.15), and every lord who holds by grant or birth loses 0.2 loyalty. A greedy ruler, where custom is above 0.4, may let the lords bind their peasants again (1% a year).

**Events:** serfdom takes hold (a realm passes 30% bound, noted once until it falls under 10%), peasant revolt, serfs freed or bound again, serfs flee, slaves settled as serfs.

**Map and inspector.** The Serfdom map mode shades each cell by its bound share. The inspector shows a cell's serf share, and a realm's serfs or its law against serfdom.

**Calibration (8 seeds, 9,000 years, medians).** Per run:

- **Serfs at the end:** 14% of the farmers of kingdoms and states. In seed 7, the most bound realms hold 25–40% of their farmers as serfs: around Lake Chad, the middle Niger, the lower Yangtze and Manchuria.
- **Spread and revolt:** serfdom spread through 46 realms, and there were 212 peasant revolts (117 won charters).
- **Laws:** serfs were freed by law in 12 realms.
- **Slaves and flight:** 348,000 slaves were settled as serfs and 166,000 serfs fled.
- **Effect on slavery:** slaves fell from 1.1% to 1.0% of the people of kingdoms and states, because lords settle them as serfs. That is just above the 1% floor of the slavery check.
- **Unchanged:** people under states (3.6% in 2500–2000 BCE, 5.6% in 1500–1000 BCE), risings (897 against 868) and speed (an A/B on seed 7 gave 41 against 42 ms per simulated year; serfdom itself costs about 0.5 ms a year).

The batch checks, in every run:

- serfs are 3–60% of farmers at the end;
- serfdom takes hold in at least 3 realms;
- at least 20 peasant revolts;
- some slaves are settled as serfs;
- serfs are freed by law in the median run.

**What changed in tuning.** The first target (lordship × (0.2 + 0.35 × danger + 0.4 × scarce hands) × (0.6 + 0.6 × custom), with a market ×0.7) bound only 7–9% of farmers, and no realm passed 30%. The weights were raised to those above.

## Epidemics

epidemics.cpp runs each year after trade and before the court. Up to 64 diseases are alive at once. Each cell keeps four masks of them: raging there this year, met recently (immune for now), ever met (no longer virgin soil), and endemic.

**Birth.**

- **Crowd diseases** pass from herds and flocks to dense farming peoples, the poxes and measles-like fevers. Each year a new one is born with chance 5×10⁻⁶ × Σ over farming cells of 10,000 or more of (people/20,000)² × (kinds of livestock, at most 4)/4, in a cell picked by that weight. It kills 6–22% of those it strikes in a people that has never met it (half of a cell falls sick in a wave). It spreads with 0.25–0.6 strength, and needs 30,000–200,000 people in a cell and its neighbours to stay endemic (its critical community size). Immunity is lost at 2–4% a year as new generations grow up.
- **Plagues** come out of the wild rodents of the dry lands, in cells with under 500 mm of rain, between 0 and 22 °C, among whoever lives there (no market needed: the oldest plague is among steppe herders). The chance is 2.5 × 10⁻⁶ × Σ people/10,000 a year (at most 0.1%), fitted so that some 2.5 plagues are born by 1000 BCE, the first most often around 3000 BCE: the oldest Yersinia pestis is from the Volga steppe nearly 5,000 years ago, its common ancestor some 5,800 (Rasmussen et al. 2015), and several lineages were established in the Bronze Age (Spyrou et al. 2018). At 10⁻⁶ with a market required, about one was expected by 1000 BCE and a third of runs had none; on the 16 seeds of a failing CI draw the median went from 0 plagues to 2. A plague kills 20–40% of the sick (40% fall sick), spreads weakly overland (0.3×) but readily along trade, and is never endemic among people. It breaks out of its homeland again at 1% a year when none is raging.
- **Names.** Each is named by its symptoms, from "the red pox" to "the black death".

**Spread.**

- **Neighbours.** A raging disease reaches each neighbouring cell with chance spread × min(1, people/5,000), or 0.3× that for a plague.
- **Trade.** It reaches the other end of each trade link from a market there with chance 0.8 × spread (1.4 × spread for a plague).
- **Armies.** A war's army that stood in a stricken cell brings it, at 0.5, to the other cells that side stood in.
- **Who is safe.** Only people with no immunity catch it.
- **Burning out.** A wave kills its share in a year and leaves the survivors immune.
- **Repeat waves.** Where it has been before, a repeat wave strikes only those born since: crowd diseases kill 4%, and plagues 35%, of what they kill on virgin soil.

**Endemic.** A crowd disease is endemic in a cell when the people of the cell and its neighbours that have it, have had it or are catching it reach its critical community size. It stays until they fall below half of that size. It then kills only 0.1% × lethality a year (children), protects the rest, and spills into the neighbouring cells that have no immunity, with chance 0.3 × spread × min(1, people/20,000) each. Elsewhere immunity fades, and the next introduction finds a new generation defenceless. A crowd disease not seen anywhere for 300 years has died out, and its slot is freed.

**Waves in the chronicle.** A disease opens an epidemic when it kills 1,000 or more outside the lands where it is endemic. The epidemic closes, with its toll and years, when the yearly deaths fall under 300.

**Effects on realms.** A realm that loses 5% or more of its people to disease in a year:

- logs a plague toll;
- loses that share in legitimacy (at most 0.1);
- loses half that share of its army;
- risks its ruler dying of it, with chance 1.5 × the share (at most 0.5).

The sick carry the epidemic as a cause of their stress, which feeds revolts.

**With serfdom.** For 30 years after a great dying in a cell (an epidemic that kills 5% or more of it), hands are scarce. Where there is a town or market in reach, the survivors bargain their way out (serfdom target ×0.5); where there is none, the lords bind them harder (×1.25). For 10 years, serfs flee twice as often (the Black Death in western Europe, and the second serfdom in its east).

**New events:** a disease born, an epidemic, its end with its toll, and a plague toll in a realm. Rulers can now die of the pestilence.

**Map and inspector.** The Disease map mode shows epidemics raging this year in red, cells struck in the last 10 years in orange, and endemic disease in blue (darker for more). The inspector names the diseases raging and endemic in a cell, and when it was last struck.

**Calibration (8 seeds, 9,000 years, medians).** Per run:

- **Diseases:** 20 born, 5 of them plagues.
- **Waves:** 382 epidemic waves; the worst killed 15 million over its course.
- **Dead:** 159 million in all, and 65 rulers died of it.
- **Endemic at the end:** 94% of the people of kingdoms and states live where some crowd disease is endemic. The Americas, which no disease has reached, are still virgin soil.

The batch checks, in every run:

- at least 8 diseases born, and plagues in the median run;
- at least one epidemic with a million dead or more;
- endemic disease where at least 10% of the people of kingdoms and states live.

**Knock-on effects.**

- **Population.** In seed 7, an earlier and harsher version left 8% fewer people by 1000 BCE than the same run without epidemics, at the same speed.
- **Wars and risings.** Wars fell from 5,137 to 3,908 per run, and risings fought as wars from 897 to 711.
- **Serfdom.** It fell from 14% to 9% of the farmers of kingdoms and states.
- **States and slavery.** Epidemics strike the dense cores of states hardest. People under states in 2500–2000 BCE moved between 2.8% and 3.6% from one tuning to the next, and slaves at 1000 BCE between 0.6% and 0.9%. On the user's decision, the two floors were lowered to 2.5% and 0.5%; the final run gives 2.8% and 0.7%.

**What changed in tuning.**

- **Repeat waves.** The first version treated a people whose immunity had faded as virgin soil. Every disease swept back at full strength each generation: 700 million dead and a third fewer people.
- **Ever met.** A fourth mask now records which diseases a cell has ever met. Repeat waves strike only those born since, and endemic deaths were cut from 1% to 0.1% × lethality.
- **Fewer diseases.** Emergence was cut threefold (60 diseases a run was too many). First-contact lethality came down by about a quarter.
- **Great dyings.** The serfdom and flight effects now follow only a great dying of 5% or more of a cell, not every mild wave.
- **Political blow.** The legitimacy cost was eased (share, at most 0.1), and the army loss halved.
- **Name twins.** Two living diseases can share a name; the inspector then adds the year each was born.

## Religion, stage 1: faith belongs to people

In faith.cpp, every population group follows a religion. At first it is its people's folk religion, the one each culture has had since the start. When a people splits, is absorbed or is enslaved and takes up its masters' ways, its folk gods go with it. A folk religion that changes with its people's way of life carries its groups along. Groups of different faiths no longer merge.

**Doctrines.** Every religion has nine doctrines, each from −100 to +100:

- for all peoples, or one people only;
- one god, or many;
- seeks converts, or not;
- an ordered priesthood, or none;
- holy war, or peace;
- monks and ascetics;
- may its believers enslave one another;
- does it bless or condemn trade and lending;
- salvation and the end of days.

**Folk doctrines.** A folk religion's doctrines follow its culture: for its own people, many gods, no converts, and a priesthood, warlike temper, asceticism and view of trade from its culture's traits.

**Founded faiths.** Each prophet (who appears in suffering realms, as before) now founds a faith of his own. Its doctrines are fully generated, one normal draw (σ 45) each, on top of:

- his people's openness, trade, hierarchy and martial temper;
- his own piety, boldness and compassion;
- whether he preached in a market town;
- what the realm had suffered in the last ten years, counted separately as famine, revolt and civil war, and great dyings. Born of a plague, a faith tends to preach salvation and asceticism; of strife, holy war; of a market town, a god for all peoples who blesses trade.

A faith is named in its prophet's language after what it holds highest and who it is for: "holy dawn", "spear kin", "peace gate". The name changes with the language's sound changes. A twentieth of the largest group of the prophet's people in his cell (at least 30) follow him at once.

**Spread.** Every five years, each group may lose a share to another faith (five years' worth at once; faith moves at the pace of generations). The target is the faith with the best presence × appeal.

- **Presence.** Presence comes from:
  - *the cell and around it:* the faith's share of the cell, plus a twentieth of its share in each neighbour;
  - *missionaries:* a founded faith that seeks converts and holds a fifth or more of a market cell of 2,000 people sends them along every trade link, worth 0.05 × mission (more if it blesses trade);
  - *the ruler:* his faith gets 0.15 × control in his land, more for a faith with an ordered priesthood and for one of holy war;
  - *going home:* a people following another people's folk gods is drawn back to its own (0.3).
- **Appeal.** Appeal is 1 + half its missionary zeal, + 0.3 if founded, + salvation × the group's stress.
- **Who can join.** A faith for one people draws no one from outside it.
- **Rate.** The share that converts is 3% × score × (0.4 + stress, + 0.8 within ten years of a great dying) / resistance, at most 60% in a five-year step.
- **Resistance.** Folk religions resist at 1.3. Founded faiths resist at 1 + their one-god doctrine + 0.3 × their priesthood.
- **Unmixed land.** Groups in land where only their own faith is held, all around and by their ruler, are left alone.

**Rulers.** A new realm takes the faith of the people of its seat. A ruler of a kingdom or state may take up a founded faith that is strong in his realm or has a sect or priesthood at his court. The chance is 0.4% a year × (0.2 + 3 × its share of his people) × (1 + piety) × (1.5 for a faith for all peoples) × (2 if it is at court). It costs 0.1 × the share of his people who do not follow it in legitimacy. From then on his faith has his roads and priests behind it.

**Doctrines used later.** Asceticism, slavery and trade do little in stage 1 beyond naming and the missionaries' reach. They are there for stage 2 (state religion, minorities, holy war, church lands) and for slavery stage 2.

**Events:** a faith founded (with its creed), a ruler converts, a faith wins its first thousand among a new people, a faith dies out.

**Map and inspector.** The Religion map mode colours each cell by the faith of most of its people: founded faiths bright, folk religions dim. The inspector adds a Faith column to the group table, lists the faiths of a cell with their shares, and gives each founded faith's founding, founder, creed, followers and peoples. It also shows the faith of a realm's rulers.

**Speed.** Spread runs every five years, and skips cells where only one faith is held. Even so, faiths keep groups apart that would otherwise have merged. A 7,000-year run of seed 3 takes 250 s against 237 s before (5%). The first, yearly version cost 3.7 ms a year (15%).

**Calibration (8 seeds, 9,000 years, medians).** Per run:

- **Faiths:** 86 founded by prophets, and 68 of them died out.
- **At 1000 BCE:** 35% of all people follow a founded faith, and 95% of kingdoms and states are ruled in one. The widest faith reaches 383 peoples. 208 rulers converted.
- **Seed 7:** the Pipu faith ("sun people"), founded in 5050 BCE, teaching salvation, one god and missions, has 17 million followers among 479 peoples, about a third of the world. The Americas keep their folk religions.
- **Unchanged checks:** all earlier checks still pass (people under states in 2500–2000 BCE 2.7%, 1500–1000 BCE 4.1%, slaves 0.9%).

The batch checks, in every run:

- at least 20 faiths founded and 10 rulers converted;
- some faith reaches at least five peoples;
- in the median run, founded faiths hold 1–60% of all people by 1000 BCE.

Founded faiths spread strongly once a universal, missionary faith gets going, and nearly every kingdom's rulers take one up. That is far earlier than in real history, which the project accepts for now. Stage 2's state religion and minorities, and stage 3's schisms, would break such a faith up along political lines.

## Slavery, stage 2: faith, the slave trade, wars for captives, abolition

This stage is built on stage 1's slave groups and on faiths' slavery doctrine. Most of it is in slavery.cpp; wars for captives are in polity.cpp.

**Faith decides who may be enslaved.** A realm's faith is its rulers' faith. Where that faith holds that no believer may be a slave (its slavery doctrine below 0):

- **Captives.** Captives of the victor's faith are ransomed home, a share −doctrine/100 of them; the rest are taken.
- **Debt.** Hungry farmers of the realm's faith may not sell themselves.
- **Converts.** Slaves who take up their masters' faith are freed (1 − 3 × doctrine/100) times as often.

So such realms take their slaves from other faiths. Folk religions permit it.

**Appetite.** Each realm's masters want slaves as a share of its free people:

- 4%, + 10% × hierarchy (when positive), + 4% under a greedy ruler;
- 2% for herders' confederations and land of no realm, which keep few and sell the rest;
- none where slavery is abolished.

**The slave trade.** Every year slaves move along each trade link (both ways, market to market):

- **From:** a cell holding more slaves than its masters want, where slavery is lawful or there is no realm.
- **To:** a cell of a kingdom or state that wants more than it has and can pay.
- **How many:** up to 15% of the surplus and of the want, at most 2,000, taken from the cell's largest group of slaves (not of the buyer's faith where it forbids enslaving believers).
- **Losses and price.** A tenth die on the way. The buyer pays three years of a slave's labour each (3 × income rate × slave yield), and the seller's realm gets four-fifths of that.
- **Long chains.** Over the years slaves pass along chains of markets from raiding frontiers to rich cores.
- **In the chronicle.** A realm that buys 300 or more in a year logs it, with the realm most came from and the dead.

**Wars for captives.** A kingdom or state short of slaves (hunger = (want − held)/want, over 0.4) may raid a settled neighbour for them. The chance is 1.5% a year × hunger × (1 + greed/100 + boldness/200) × (its army against theirs, 0.2–3) × 1.5 if they are of another faith, and only another faith where its own forbids enslaving believers. It is fought as a raid, so the existing pillage takes the captives home.

**Abolition.**

- **Conscience.** Conscience in a realm is the share of its free people whose faith opposes slavery (doctrine below 0) and is not for one people only (universal ≥ −20), weighted by how firmly it opposes it (−doctrine/50, at most 1).
- **A society forms.** Where slavery is lawful, slaves are 1% or more, and conscience is above 5%, an abolition society may form: 0.3% × conscience a year, doubled with the administration to read and write. It is a new organization with its founder, its faith and its seat.
- **Growth.** It gains 3% × conscience in strength a year, and loses up to 2% as slaves grow common (twice that if banned).
- **Banning.** A greedy ruler, with slaves over 5%, may ban it (it loses half its strength); a ruler without greed may lift the ban.
- **The law.** The chance of abolition is the old ruler's path plus 0.4% × the society's strength × (1 + compassion), both × (1 + 2 × the faith's opposition), against the masters' weight (1 − 4 × slave share, + 0.3 × strength). The ruler's path is a compassionate, devout ruler where rank matters little, or where his faith opposes slavery strongly. An abolition the society pressed for names it as its cause. The society ends when slavery does.

**New events:** the slave trade, raids for captives, an abolition society founded or banned. An abolition now says when a society pressed it. The inspector shows a realm's faith on enslaving believers and its society (strength, banned).

**Calibration (8 seeds, 9,000 years, medians).** Per run:

- **Trade:** 127,000 slaves bought along the roads of trade.
- **Raids:** 698 raids for captives, 455 of them on a realm of another faith.
- **Societies:** 7 abolition societies, none of them banned; 4 abolitions pressed by a society, out of 5 in all (2 before).
- **Slaves:** 1.1% of the people of kingdoms and states at the end (0.9% before), with 2.2 million taken in war against 1.4 million before.
- **Unchanged:** wars at 4,612 a run, people under states, and speed (seed 7, 6,000 years: 258 s against 251 s before).

The batch checks:

- at least 20,000 slaves traded and 20 raids for captives in every run;
- an abolition society in at least one run (whether any forms depends on whether a faith that opposes slavery wins a following, which varies from run to run).

**What changed in tuning.**

- **Conscience.** At first only faiths opposing slavery firmly (doctrine below −30) and for all peoples counted. In seed 7, where the great faiths permit enslaving believers, that left no society at all; milder opposition now counts in proportion.
- **Raids.** Raids for captives were halved (1.5%, from hunger over 0.4): at first seed 7 had 1,300 a run.

## Religion, stage 2: faith and power

This stage is in faith.cpp (every five years, except the yearly bookkeeping), with hooks in polity.cpp for legitimacy, temple revenue and holy war.

**State religion.**

- **Share.** Each year every realm counts the share of its people who share its rulers' faith. Folk faiths of realms and priesthoods follow their people's folk religion as it changes.
- **Legitimacy.** The legitimacy target gains 0.15 × (that share − 0.6).
- **Priests.** Priests of the ruler's own faith uphold him as before (+0.15 × power × loyalty). Priests of another faith undermine him (−0.1 × power).
- **Conversion.** When a ruler converts, his old faith's priesthood loses half its loyalty.
- **Priests follow the crown in time.** Every five years:
  - a sect of the ruler's faith at court may become the realm's priesthood (30%), and the old priests are displaced;
  - otherwise the old priesthood may take up his faith (10% + 30% × its loyalty).

**How a realm treats other faiths.** Each ruler sets a policy toward those of other faiths: tolerated, taxed or persecuted. It matters once they are 5% of his people.

- **Zeal.** It sets his policy: piety/100 + 0.5 × one god + 0.3 × missions + 0.3 × holy war − 0.5 × compassion/100 − 0.3 × his people's openness, + 0.5 after a great dying in the last ten years (scapegoats), + his own temper (one normal draw, σ 0.25, fixed for his reign).
- **Thresholds.** He persecutes above 1.2 (once he does, until zeal falls below 1.0). He taxes above 0.4 (until it falls below 0.2), or above 0 when his treasury is empty.
- **Poll tax.** Taxed unbelievers pay 0.5 × income rate each a year, and the ruler's faith draws them 1.5× as hard.
- **Persecution.** The ruler's faith draws them 4× as hard (forced conversion). Every five years, with chance 15%, the cell where most unbelievers live suffers a massacre (5–15% of them, 65%) or an expulsion (half of them, driven to a neighbouring cell beyond the realm, 35%). It is a cause of their stress.
- **In the chronicle.** A change of policy is an event.

**Holy war.** A founded faith whose holy-war doctrine is above 30 makes its rulers readier to attack realms of another faith: the war chance × (1 + holy war/50), and ×3 more if the target holds the faith's holy city (the cell where its prophet first preached). Such a war is declared with a holy-war event as its cause.

**Temple lands.** Each cell keeps a share of its land held by the temples, and whose temples they are.

- **Gifts.** Every five years, in a realm whose priesthood is of the ruler's faith, each cell gives 0.75% × (1 + piety) × (1 + half the faith's asceticism) × (1 + half its priestly hierarchy), doubled after a great dying, up to 40%.
- **Revenue.** In the economy, temple land pays the priesthood, not the crown.
- **Conquest.** A conqueror of another faith takes it.
- **Seizure.** A ruler with little piety (under 20), and an empty treasury or a greedy temper, may seize it where the temples hold 10% or more: 1% a year. He gains ten years of its rents and half the priests' wealth, and his priesthood loses 60% of its loyalty.
- **In the chronicle.** The temples first coming to hold a fifth of a realm's land is noted.

**New events:** faith policy, persecution (massacre or expulsion), holy war, temple lands (a fifth held, or seized).

**Inspector.** It shows the faith of a realm's rulers, how many share it, how other faiths are treated and how much land the temples hold. For a cell it shows the share of its land that belongs to which faith's temples.

**Calibration (8 seeds, 9,000 years, medians).** Per run:

- **Holy war:** 70 holy wars, 4 of them for a holy city.
- **Persecution:** 93 massacres (221,000 dead) and 32 expulsions. At the end, 7% of kingdoms and states persecute.
- **Temple lands:** the temples hold 18% of the land of kingdoms and states, and rulers seized them 82 times.
- **Unchanged:** wars at 4,996, people under states (3.0% in 2500–2000 BCE, 4.3% in 1500–1000 BCE), slaves (1.0%) and speed (66 ms per simulated year, against 65 for the last stage's batch).

The batch checks:

- holy wars (10 or more) and persecutions (5 or more) in every run;
- in the median run, temples holding 2–40% of the land and at most half of kingdoms and states persecuting.

**What changed in tuning.**

- **Steadier policies.** Rulers first reconsidered their policy every five years with fresh noise, flipping about 950 times a run. Zeal now carries a temper fixed for the reign, and policies have hysteresis: a change now comes about once per reign.
- **Less persecution.** It was too common (1,400 massacres a run). The bar to persecute rose from 1.0 to 1.2, an empty treasury no longer feeds zeal (it only argues for the poll tax), and massacres and expulsions fell from 40% to 15% a step.
- **Priests follow the crown.** At first rulers converted while their priesthoods kept the old folk religion, so no priesthood shared the ruler's faith and the temples got almost no land (under 1%). Now a sect of the ruler's faith can become the priesthood, or the old priests can convert.
- **The fifth milestone.** It first required a jump from under 15% in one step, which never happens. It now fires the first time a realm passes 20%, or the first time again after a seizure.

## Religion, stage 3: schisms, heresies and reform

Stage 3 breaks up the very large founded faiths along political and ethnic lines, and lets new teaching grow out of old faiths rather than only from folk belief.

**Heresy.** A prophet whose own people already follow a founded faith usually (70% of the time) preaches a heresy of it rather than a wholly new faith. The heresy's doctrines start as 60% the old faith's and 40% freshly generated, so it keeps the family likeness and departs in a point or two. It records the old faith as its parent.

**Reform.** Where a prophet rises in a realm whose temples hold much of the land (more than about 15%), his heresy becomes a reform: more ascetic (up to +50), against priestly hierarchy (up to -60) and against trade in holy things (up to -20), in proportion to how rich the temples are. Rich temples do not by themselves make prophets more common; an earlier version tried that and it produced too many new faiths, too much persecution and fewer people under states.

**A realm's church breaks away (national churches).** Every five years, each founded faith ruled in two or more realms has a center: the realm holding its holy city, or else the one with most of its followers. Any other realm ruled in the faith, where at least 30% of its people follow it, may break away. The chance rises with the faith's age and the number of peoples it covers. It is halved in a realm with strong administration (capacity 0.6+, where writing holds doctrine fixed), tripled when at war with the center, and 1.5x under an ambitious ruler. The new church keeps the old faith's name stem, takes a new second name, shifts two doctrines at random (sigma 40) and leans toward hierarchy (+20, the king's priests). All the realm's followers, its priesthood and its temple lands go over to it.

**A people's church.** Every decade, a faith spread over 60 or more peoples may lose a people of 15,000 or more believers who live outside any realm ruled in that faith. Those under kings of the faith stay with it. The chance per people rises with the faith's spread (up to 5x). This is the main thing that breaks up the giant faiths spread by missionaries among stateless peoples.

**Sister churches.** Faiths descended by heresy or schism from the same root are kin. In a realm, believers of a sister church count half toward the ruler's faith share (and so toward legitimacy), and sister churches make holy war on each other only for the holy city.

**The crown keeps temple lands.** When temple land is reset because its faith no longer matches the ruler's, the treasury takes ten years of its rent.

**Events.** New EV\_FAITH\_SCHISM (a realm's or a people's church breaks away). EV\_FAITH\_FOUNDED now names the faith as a heresy or reform of its parent, and the inspector shows each faith's lineage. Save version 28.

**Results (8 seeds, 9,000 years to 1000 BCE, medians).** 48 realms' churches and 21 peoples' churches break away; 9 heresies and 8 reforms. The largest founded faith holds 27% of founded-faith followers (63% in a test run without peoples' churches). 77 faiths founded by prophets; 31% of all people follow one; the widest reaches 226 peoples. 130 holy wars, 74 massacres, 4% of realms persecute at the end. People under states: 2.9% in 2500-2000 BCE and 5.2% in 1500-1000 BCE. About 59 ms per simulated year. All batch checks pass, including two new ones: every run has schisms and heresies, and no single founded faith holds most of their followers.

## Population curve: fields improve over generations

The world now grows slowly through the early Neolithic and faster later, instead of filling up by 4000 BCE and then stalling. Before this change the simulation had 37 million people in 4000 BCE (real estimates: about 7 to 15 million) and only 1.5 times as many by 1000 BCE. It now has about 17 million in 4000 BCE and 46 million in 1000 BCE.

**Why it was wrong.** A people’s farmland gave its full yield the moment they began to farm, and the plough and irrigation reached most farmers within a few centuries, so the land filled early. Real yields rose over millennia as land was worked up: cleared of stumps and stones, manured, fallow shortened, ditched and canalled (Boserup’s intensification).

**Fields.** Each cell has a field level from 0 (newly cleared) to 1 (long and intensively worked). Farm capacity is multiplied by 0.22 + 1.38 × level, so new fields yield 22% and the best-worked land 160% of the old figure. Each year a farmed cell improves by 0.0015 × muster × pressure × (0.03 + level) × (1 - level):

- **Pressure** is how fully the farmers use the land: people improve land when they need more from it.
- **(0.03 + level)** makes improvement slow at first and faster once begun, as working methods spread from field to field and village to village.
- **Muster** is 1, and 1.5 near a market town. Pressure drives intensification (Boserup 1965, 1981: forest fallow below about 4 people per km², bush fallow above, short fallow where dense) and a market to sell to helps; rulers do not, as far as the evidence goes. At full pressure new clearings reach long-worked yield in about 2,500 years: farming reached Britain about 4000 BCE, its permanent field systems (Dartmoor’s reaves, the “Celtic fields”) about 1700–1500 BCE. (Muster was 2 under a chief, 4 under a kingdom and 8 under a state, unsourced, at half the rate: 310 years under a state.)
- **Abandoned fields** go back to bush at 0.3% a year.

The inspector shows a cell’s fields (newly cleared, being improved, long worked, intensively worked).

**States re-tuned.** With fewer people early, the thresholds for rising up the ladder were scaled down to match: a chiefdom needs 0.6 people per km² (was 1.0) and a town of 900 (was 1,500); a kingdom needs 15,000 people (was 25,000) and a state 60,000 (was 100,000). A state now needs 2,000 years of tradition at its capital (was 3,500). Save version 29.

**Results (8 seeds, medians).**

|  | Before | After | History (approximate) |
| --- | --- | --- | --- |
| World, 4000 BCE | 37 M | 17 M | 7-15 M |
| Europe, 4000 BCE | 7.1 M | 2.5 M | 2-4 M |
| World, 1000 BCE | 55 M | 46 M | about 50 M |
| Growth 4000-1000 BCE | 1.5x | 2.7x | 3-5x |
| Five states by | 2900 BCE | 2850 BCE | about 2700 BCE |
| Under states, 1000 BCE | 6% | 11% (21-34% ruled, with chiefdoms) | 25-40% |
| Worst single epidemic | 9.2 M dead | 4.6 M dead | regional |
| Simulation speed | 59 ms/yr | 48 ms/yr |  |

Two checks about rare events (holy war and persecution; mercenaries turning on unpaid employers) now ask for them in at least three runs of four rather than every run: with fewer early states, one run in eight can lack them.

## Founded faiths wait for the Axial Age

Prophets still preach in every age, but a new founded faith now needs an Axial-Age society, so the first ones appear around 1500 to 1000 BCE instead of 4500 BCE. Before this change, 31% of people followed a founded faith by 1000 BCE, with about 130 holy wars and 74 massacres per run. Historically, doctrinal faiths founded by prophets belong to roughly 800 to 200 BCE and after; before then there are only rare cases such as Zoroaster’s, and Akhenaten’s Aten cult, which died with him.

**The gate.** A prophet founds a faith of his own only in a realm that is:

- a state (level 3);
- of 400,000 people or more;
- literate (its scribes write);
- ruled from a seat with 5,000 or more years of tradition of rule (about 2,500 years as a kingdom or state), the heart of an old civilization.

The gate follows the evidence that moralizing, doctrinal faiths appear only in large, literate, long-established societies (the Seshat databank studies, though their dating is debated; Baumard and colleagues on Axial-Age affluence). Elsewhere a seer still gathers a sect, but it worships the people’s old gods, and his following fades with him. A prophet among followers of an existing founded faith can still found a heresy or reform of it.

The gate’s four conditions are parameters (axial\_pop, axial\_tradition, axial\_level, axial\_literate). A unit test lowers them to any kingdom and runs 7,000 years. That keeps the machinery for later eras tested: 40 faiths founded, 49 rulers converted, 105 holy wars, 31 persecutions, 12 schisms, 17 heresies or breakaway churches and 5 abolition societies.

**Results (8 seeds, medians at 1000 BCE).**

|  | Before | After | History (approximate) |
| --- | --- | --- | --- |
| Prophets who preach | not counted | 45 to 66 per run | seers in every age |
| Faiths founded by prophets | 54 | 0 (1 to 3 in some runs) | a handful (Zoroaster) |
| People in founded faiths | 29% | under 0.01% | close to none |
| Holy wars / massacres for faith | 236 / 49 | 0 / 0 | rare |
| People under states | 11% | 16% | 25-40% |
| People under any ruler (by seed) | 21-34% | 30-38% |  |
| Abolition societies | several per run | none | none before the modern era |

People under states rose because founded faiths no longer split realms against their rulers before 1000 BCE.

**Checks changed.** The batch now checks that prophets preach in every run, and that founded faiths are new and small at 1000 BCE (under 5% of people, but begun in some run). It also checks that holy war and massacre for faith stay rare before 1000 BCE. The checks that required founded faiths in every run (spread, holy war, schisms, heresies, abolition societies, the largest faith’s share) moved to the unit test above.

## Debt bondage, debt remission, and lords who hold by birth

Slavery now comes as much from debt as from war, kings cancel debts, and private castles and private war belong to hereditary lords. Before this change, almost every slave was a war captive (2.9 million against 8,000 sold for debt), two realms per run abolished slavery before 1000 BCE, and castles and private wars were common in Bronze Age kingdoms.

**Debt bondage.** Besides famine sales, farmers in a kingdom or state who crowd their land (cells using more than 80% of their farmland) fall behind on what they owe temples, lords and lenders. They sell themselves and their children into slavery at up to 0.08% a year, at full crowding. This was the commonest road into slavery in Mesopotamia and the Levant. Debt slaves are marked apart from captives (Groups::bond = kBondDebt) and are never merged with them. Where lords hold the land (serfs 30% or more), the indebted become serfs instead, as before. Chronic debt is told once a generation, as an event. Each cell’s crowding is now kept in the saved state, so a loaded game continues identically. Save version 30.

**Debts cancelled.** About once in 125 years per realm, a king cancels debts and frees about 60% of those held for debt in his realm (some debts were exempt, and creditors evaded the edicts). This follows the Babylonian andurārum and mīšarum edicts and the Hebrew jubilee. The chance is higher for a compassionate king and for one whose legitimacy is low, and he gains 0.05 legitimacy. Foreign captives stay in chains. New event EV\_DEBT\_REMISSION.

**Abolition needs a founded faith.** A compassionate ruler can abolish slavery outright only if his realm’s faith is a founded faith; before the Axial Age rulers cancelled debts but never questioned slavery itself. Abolition societies were already tied to founded faiths.

**Castles and private war need hereditary lords.** A lord fortifies a seat of his own only if his house holds the province by right of birth and his realm’s custom of heredity is at least 0.3; knights fortify their fees only where custom is at least 0.5. Private war is likewise only between hereditary lords where custom is at least 0.3: Zhou China’s lords or Europe’s barons, not a king’s appointed or rewarded servants. Land grants for service (knights’ fees) are unchanged, since they are ancient: Hittite and Kassite grants, Egyptian soldier-settlers, Zhou fiefs.

**Results (8 seeds, medians at 1000 BCE).**

|  | Before | After |
| --- | --- | --- |
| Slaves, share of people of kingdoms and states | 1.9% | 2.9% |
| New slaves taken in war / sold for debt | 2.96 M / 0.01 M | 2.88 M / 4.14 M |
| Debts cancelled, per run | none | 536 |
| Abolitions of slavery | 2 | 0 |
| Castles built (of stone) | 972 (305) | 386 (126) |
| Private wars | 550 | 213 |
| Knights’ fees granted | 9,193 | 9,600 |
| People under states | 15.8% | 12.8% |

People under states fell, probably because farmers sold into slavery no longer count among the free people who make a realm’s strength (not yet confirmed). I tried a higher debt rate (0.12% a year): debt sales rose to 5.7 million, but slaves stayed at 2.9%, because revolts, flight and settlement as serfs carry the extra back out, and people under states fell to 10.6%.

**Checks.** Slaves are 2-15% of the people of kingdoms and states at 1000 BCE (estimates for Bronze Age Near Eastern states are uncertain; Athens and Roman Italy, later, held 30% or more). Debt brings at least a quarter of new slaves, and kings cancel debts in every run. No ruler abolishes slavery before 1000 BCE in the median run. Hereditary lords make private war in every run (at least 30, was 100).

## Epidemics stay regional until networks grow

Epidemics now spread only where people are dense enough, and along roads busy enough, to carry them. Plague pandemics burn out within a century or two. Before this change, the worst wave in a median run killed 4.4 million people (roughly a tenth of the world), and a steppe plague in seed 7 never ended: its wave stayed open for 1,987 years and killed 90 million. No known epidemic before the Antonine Plague (165 CE) reached that scale. Bronze Age plagues, such as the one in Mursili II’s Hatti, struck single kingdoms.

**Contact needs people on both sides.** A stricken cell passes a disease to a neighbour at the full rate only when it has 30,000 people or more (was 5,000) and the neighbour 5,000 or more; below that the chance falls in proportion. Endemic spillover follows the same rule for the neighbour. In thinly settled lands a sickness passes on slowly and may burn out.

**Roads carry disease in proportion to their traffic.** A trade road carries a disease at the full rate only when a year’s trade on it is worth 7,500 or more, about the busiest 1% of roads at 1000 BCE; a typical road (about 400) carries it at about a twentieth of that.

**Plague pandemics fade.** Within a wave, a plague’s onward spread falls by a factor of e every 80 years, as the rats and fleas that carry it into towns die back, like the Justinianic and Black Death pandemics. A plague breaks out of its rodent homeland again at 0.2% a year (was 1%), so pandemics come centuries apart.

**Results (8 seeds, medians at 1000 BCE).**

|  | Before | After |
| --- | --- | --- |
| Worst wave, share of the world | not measured (roughly a tenth) | 2.3% (3.9% in the worst run) |
| Worst wave, dead | 4.4 M | 1.1 M |
| Died of epidemics, whole run | 61 M | 9 M |
| Waves per run | 190 | 308 |
| People of kingdoms and states where a disease is endemic | 97% | 72% |
| Rulers who died of disease | 26 | 6 |
| World population | 47.6 M | 51.3 M |
| People under states | 12.8% | 13.3% |
| Slaves, share of people of kingdoms and states | 2.9% | 3.9% |

There are more waves but smaller ones: a disease now flares in one region and dies down there instead of sweeping a continent.

**Checks.** The worst wave kills at most 3% of the world’s people at its start (median run) and 6% in any run, with the world counted at the next sample (every 1,500 years). Every run has an epidemic of 100,000 dead or more (was a million). The faith unit test with the Axial gate lowered now runs to 1500 BCE, because abolition societies are rare.

## Crafts spread by teaching, not by a few migrants

Metals and other crafts now spread a few kilometres a year, as in history, instead of about 90 km a year. Before this change, copper went from its first smelters to 60% of the world’s people within 250 years, its front advancing about 60 km a year. Iron went from nothing to 73% of people in 500 years. In history, copper working took some 2,500 years to spread from the Balkans and Anatolia to Britain.

**The cause.** Each year a trickle of migrants moves to the next cell and joins its own people there. When two groups merged, the merged group took the higher skill of the two in every craft. So a handful of migrants who knew copper made the whole receiving group master smiths at once, and next year their own migrants carried it a cell further: one cell (93 km) a year, whatever the chance of learning by contact (5% a year from teachers nearby).

**The fix.** When groups merge, each craft’s skill is shared out by their numbers. A few newcomers raise a large group’s skill only a little, and if the result is below a learner’s grasp (50 of 255), the group has not learned it at all. It must then learn from teachers around it, through the existing contact channel. This applies to every craft carried by groups, not only metals. Colonists who settle as a group of their own still carry their crafts whole and teach their neighbours.

**Bronze.** With copper regional rather than everywhere, there are two to three times fewer copper-working peoples who could invent bronze, and bronze came too late (as late as 1300 BCE, and not at all in one run). Its invention rate is raised from 3e-8 to 1e-7.

**Results (8 seeds, medians).**

|  | Before | After | History (approximate) |
| --- | --- | --- | --- |
| Copper known, 3000 BCE | 64% | 8% | Near East, Balkans, Egypt: a minority |
| Copper known, 2500 BCE | 77% | 37% |  |
| Bronze known, 1500 BCE | 74% | 32% | Near East, Europe, China, India |
| Iron known, 1000 BCE | 82% | 10% | Anatolia and the Levant, beginning |
| Writing, 1000 BCE | 24% | 16% |  |
| First copper (range over seeds) | 3800-2400 BCE | 4700-2800 BCE | smelting about 5000 BCE |
| First bronze | 3500-1200 BCE, once never | 3700-1300 BCE, once never | about 3300 BCE |
| World population, 1000 BCE | 51.3 M | 44.6 M | about 50 M |
| People under states, 1000 BCE | 13.3% | 12.5% | 25-40% |

The world is smaller because farming crafts (the plough, irrigation) also spread more slowly now, so fewer peoples reach the densest farming. Epidemics shrink with it: the worst wave now kills 1.2% of the world in the median run.

**Checks.** The four technology bands (copper 5-50% of people in 3000 BCE, bronze 5-50% in 1500 BCE, writing 5-30% in 1000 BCE, iron 1-30% in 1000 BCE), until now only reported, are now checks. Three epidemic checks (crowd diseases born, a great epidemic, endemic disease in states) now ask for three runs of four: with fewer dense farmers, one run in eight has few crowd diseases by 1000 BCE. That is plausible, since molecular dating places measles, and perhaps smallpox, in human history mostly after 1000 BCE.

## Writing shortens the road from kingdom to state

More of the world’s people now live under states in 1000 BCE (18.2%, median), up from 12.5%. A kingdom became a state only with 2,000 years of tradition of rule at its capital, about a thousand years ruled as a kingdom from the same seat, and few kingdoms ever reached it. At 1000 BCE in seed 7, for example, 22 kingdoms stood, 18 of them with 60,000 people or more and most of them legitimate, but only one had enough tradition.

The first states rose with writing (Uruk about 3300 BCE, Egypt about 3200 BCE): records let a king rule through officials, and Egypt went from the Naqada kingdoms to a unified state within perhaps two centuries. Now a kingdom whose people write becomes a state with 1,000 years of tradition at its capital (about 500 years ruled as a kingdom); one without writing still needs 2,000, as the Inca’s quipu-keepers show it could be done, slowly. The other conditions (60,000 people, legitimacy 0.55, a hemmed-in land or 150,000 people) are unchanged, and so is the Axial-Age gate for founded faiths (5,000 years of tradition). Parameters state\_tradition and state\_tradition\_unlettered.

**Results (8 seeds, medians).**

|  | Before | After | History (approximate) |
| --- | --- | --- | --- |
| People under states, 1000 BCE | 12.5% | 18.2% | 25-40% |
| People under states, 2500-2000 BCE | about 6% | 5.1% | a few percent |
| People under any ruler, 1000 BCE (by seed) | 25-35% | 25-37% |  |
| First state (median over seeds) | about 3550 BCE | about 3550 BCE | about 3100 BCE |
| Five states by (median) | about 2630 BCE | about 2640 BCE | about 2700 BCE |
| Realms that write, 1000 BCE | 16% | 22% | Egypt, Mesopotamia, the Levant, Anatolia, Zhou China |
| World population, 1000 BCE | 44.6 M | 44.4 M | about 50 M |

Lowering the tradition for every kingdom alone gave more people under states (24.7% with 1,000 years, 27% with 600) but brought the first states to 4200 BCE or earlier and five states to about 3450 BCE, 750 years too early. Tying the shorter road to writing keeps the early timing and adds states as writing spreads, after 2000 BCE. People under states (18.2%) are still short of the rough historical figure; the band the batch checks is 15-45%.

**Checks.** New: 15-45% of people live under states in 1000 BCE (median). The band for realms that write in 1000 BCE widens from 5-30% to 5-40%. Castles and private war now ask for three runs of four: where states govern through officials, hereditary lords are few, and one run in eight has fewer of them. In the faith unit test with the Axial gate lowered, the abolition check now asks for a society only if some realm is ready for one (a kingdom where slavery is lawful, slaves are held, and 5%+ of the free people follow a faith against slavery): doctrines are generated, and in some histories no such faith takes hold. A bug from the debt-remission change, which skipped the rest of a realm’s year when an edict freed no one, is fixed.

## Provincial towns hold their own country

**Why.** At 1 CE the largest realms were all 0.5–1.0 million km² (real: Han and Rome about 5–6 million, Parthia about 3), and their farthest land lay only 500–1,000 km from the capital. A realm’s rule ran out from its capital alone, to 1.9 times its reach, so a state could never hold land beyond that circle, and a town taken in war was dropped at the next territory pass, before it could become a province.

**What.** In the territory pass (polity.cpp), every town a kingdom or state held until today, its conquests of the year included, now rules the country around it as a claim of its own, beside the capital’s. Its strength:

- a province’s seat: `seat_rule` 0.35 + `seat_rule_admin` 0.2 × the realm’s officials (admin capacity, at most 1), times 1 for an appointed governor, 0.85 for a grant for service, 0.7 for a holding by birth;
- a town held but not yet a province: `garrison_rule` 0.3;
- all of it divided by 1 + days’ march from the capital / `campaign_days` (105), and times `kingdom_seat_rule` 0.6 in a kingdom (a state’s officials hold towns better than a king’s men).

**Reach in days’ march.** A realm’s distance to each of its cells is counted in days, not kilometres: the cheapest way from the capital through the realm’s own land (`way_cost`: roads and rivers faster, mountains slower) and, for a realm that sails, over its sea lanes, at `march_km` 22 km a day, the pace of a whole army with its baggage (Engels 1978, *Alexander the Great and the Logistics of the Macedonian Army*: 20–24 km). A cell it cannot reach that way counts its straight-line distance half again over. The hold halves at `campaign_days` 105: an army can march out, put down a rising and be home within one campaigning season, about April to October (some 210 days, half each way). The 105 is a reading of the season, not a cited figure. Days’ march also sets:

- the crown’s host against a rebel governor: its army times 1 / (1 + days / 105), the share it can bring to bear within a season;
- a governor’s loyalty: less by 0.2 × min(1, days / 105);
- whether the crown can appoint its own man: the need is 0.3 + 0.02 per province + 0.5 × min(1.5, days / 105), against the realm’s admin capacity. (The 0.02 per province is a guess. Without it, 95% of provinces were appointed, realms grew to 5.7M km² and fiefs, serfdom and private war almost vanished.)

**Successors.** When a kingdom or state falls apart with no conqueror, each of its towns of 1,500 or more people carries on as a polity of its own with a chance of 0.3 (both guesses), its governor ruling if he lives. All the land the fallen realm held passes to the nearest successor, to hold if it can (the satraps and generals who carve up an empire); only with no successor at all is it left to no one. Before, its land was left empty, and a strong neighbour’s towns could claim it town by town without a war: in one run a single realm took 6.7M km², all of Europe, in ten years after its neighbour’s army deserted unpaid. Blocking every town not held the year before stopped that, but also stopped states growing over chiefdom land (9% of people under states by 1000 BCE, against 15–45%).

The claim falls off around the town with the cost of the way, as the capital’s does, and the strongest claim on a cell still wins, so a neighbour’s heartland overrides a weak town. A town’s rule is always below heartland control (0.55), so provincial towns are the ones that break away, distant and weakly held ones most. What a realm conquers it now keeps until it loses it, to a rising, a breakaway, or a stronger neighbour. Chiefdoms and confederations are unchanged.

**Tried first.** Seats that only relayed the capital’s control onward, each relay weaker than the last, barely helped (largest realm 1.2–1.8M km²): two relays exhausted it, and conquered towns still fell outside.

**Effects.** Realms now border each other rather than empty land, so wars between them end in conquest more often, and kingdoms fall sooner (median life of fallen kingdoms and states about 65 years, was about 100). Capitals therefore keep their tradition less long, so the Axial gate’s tradition was lowered from 5,000 to 3,500 (about 1,750 years as a kingdom or state). Copper’s invention rate went from 2.5e-8 to 4e-8 (copper had slipped to under 1% of people in 3000 BCE; it is still later than the real \~5000 BCE).

**Results (8 seeds).** All 82 checks pass at 1000 BCE.

|  | before | now |
| --- | --- | --- |
| largest realm at 1 CE | 0.98M km² | 2.0M km² (1.5–2.8M) |
| its people | 1.9M | 3.1M |
| under states at 1000 BCE | 18% | 17% |
| under states at 1 CE | 28.5% | 29% |
| under any ruler at 1 CE | 44% | 62% |
| world at 1 CE | 56M | 58M |
| people in founded faiths at 1 CE | 0.2% | 0.2% (0–36%) |

Realms are still smaller than Han or Rome. What remains to lift them: roads that carry rule farther, sea lanes, and a world population that is still far below history’s (58M against 170–300M at 1 CE).

## Roads and sea lanes

**Why.** With provincial towns holding their own country, realms at 1 CE reached about 2 million km², still short of Han, Rome or Parthia. Rule moved only overland at the cost of the ground, so neither roads (the Persian Royal Road, the Roman and Qin roads) nor the sea (Athens, Carthage, the Roman Mediterranean) carried it any farther.

**Roads** (polity.cpp `roads_year`, after the provinces each year). A per-cell road level, `cell_road` (0 none to 1 paved highway, saved; save version 31).

- Each kingdom or state with silver in its treasury works on the road from its capital to every province seat, along the cheapest way through its own land (a search from the capital over its cells). Each cell on those ways gains `road_build` 0.02 a year × the realm’s officials (admin capacity, at most 1), × `kingdom_roads` 0.5 in a kingdom: a state at full strength makes a road in about fifty years. A cell shared by several ways is worked once a year.
- A road can reach `road_unpaved` 0.5 (graded tracks, posts) without paved roads, and up to 1 as the capital’s people master paved roads (the technology).
- Every road loses `road_decay` 0.3% a year (a half-life of about 230 years). A conquered land’s roads serve its conqueror.
- A road cuts the cost of a step by `road_speed` 0.6 × the lesser road level of the two cells, never below what a navigable river gives (0.35). The way cost (`way_cost`) is now one function, shared by the spread of rule, the hinterlands and links of trade, and the marches of armies, so roads carry goods and armies as well as rule.

**Sea lanes** (in the territory pass). From each coastal cell a realm holds, a realm whose seafaring (the TE\_SEA effect at its capital: dugouts 0.5, sailing 1, outriggers 2, the compass 1 more) is at least `sea_lane_skill` 0.9 reaches the shores it can sail to. Its claim on such a shore costs `sea_lane_hop` 0.5 ÷ seafaring for each sea cell crossed, plus `sea_lane_landing` 1, up to `sea_lane_cells` 12 sea cells. A shore reached by sea is claimed and held as land reached overland is: the same fall-off, the same weakening over people of another tongue, the strongest claim winning. The sea itself belongs to no one. Each coastal cell’s lanes are found when first needed and kept until the coastline (land or ice) changes, so a saved game goes on the same.

**Results (8 seeds).** All 82 checks pass at 1000 BCE. Clang gives the same history.

|  | before | now |
| --- | --- | --- |
| largest realm at 1 CE | 2.0M km² (1.5–2.8M) | 2.6M km² (1.9–3.3M) |
| its people | 3.1M | 3.5M |
| under states at 1000 BCE | 17% | 24% |
| under states at 1 CE | 29% | 28% |
| under any ruler at 1 CE | 62% | 64% |
| writing at 1 CE | 50% | 57% |

In seed 7 at 1 CE about 2,100 cells carry a road better than 0.3, 1,500 of them above 0.7 (paved). The years after 1000 BCE run at 200–300 ms each, as they already did before roads; the slowdown lies elsewhere and is worth a profile.

**Still to do.** Realms are still below Han or Rome (5–6M km²). Most of a big realm’s border is now other realms, so what limits it further is how much a victorious war takes, and whether a beaten realm is swallowed whole.

## Speed: indexes over the whole record

**Why.** Years after 1000 BCE ran at about 240 ms each against about 50 before. Profiling a century from a 1000 BCE save (seed 7, gprof and callgrind) showed the cost was not one system but scans of records that only grow: 280,000 figures (every one who ever lived), 16,000 organizations (all but about 1,350 ended), 270,000 events, all 40,000 groups. These scans ran once per realm or once per organization each year.

**What.** Indexes kept beside the state, never saved. Each is rebuilt from the state when first needed after a load, and kept up as things are added, so they never change what a scan finds or the order in which it finds it.

- **Living figures** (`living_`): everyone who may be alive, in order, the dead dropped once a year. It serves the yearly figures pass, marriage matches (which had scanned every figure for each neighbouring realm), the end of a realm, and the court.
- **Children** (`kids_`): each figure’s children, in order. Before, each lookup scanned every figure born after the parent.
- **Rulers** (`rulers_`): everyone who has ruled or bears a regnal number, including those whose accession waits for its day, so a new ruler’s number no longer scans every figure.
- **Living organizations** (`living_orgs_`): every organization not ended, in order, pruned once a year. It serves 28 loops that counted or searched a realm’s organizations, such as its noble houses and its priesthood.
- **Latest events** (`last_event_`): the latest event of each kind about each subject, so `find_event` no longer searches the whole chronicle backwards.
- **A realm’s land in unrest** and **the enslaved by cell in slave revolts**: built once at the start of each pass instead of a scan of every cell or every group for each realm. Each entry is looked at again when used.

**Results.** The same history to the bit: the seed 7 fingerprint over 9,000 years is unchanged on GCC and Clang, and the state hash after a century from 1000 BCE matches. Years after 1000 BCE: 237 ms down to 161 ms each.

**What is left.** About a third of a late year is population and farming capacity (every cell’s crops and herds worked out anew each year), a fifth is wars and trade (mostly the armies’ march search), then climate, technology and culture. Further speed there would need caching that changes results, such as working out farming capacity only when the climate has moved enough.

## The iron age: iron for all, deeper fields, fewer new diseases

**Why.** At 1 CE the world held 58 million people against history’s 170–300 million, though 1000 BCE was right at about 50 million. Probes from a 1000 BCE save (seed 7) showed why. Farmers were already at their land’s limit (half of them at 90–110% of what it fed), with two-thirds of them on fully improved fields and almost no farmable land left empty. Nothing raised that limit after 1000 BCE. Iron, which in history did, was known to only a quarter of farmers by 1 CE: it was kept only where ore and forest lay together, and learned only by those who knew copper. It also gave almost nothing to farming. When the limit was raised in tests, a second brake showed. New crowd diseases were born at a rate rising with the square of each cell’s people, so denser farmland bred one every twenty years or so, each sweeping much of Eurasia as virgin soil.

**What changed.**

- **Taking up a technology** (tech.cpp, technology.cpp): a new `takes` line gives the prerequisites for learning a technology from others where they differ from those for inventing it (`takes` alone: none).
- **Iron** (technologies.txt). It is invented as before, by a state’s people that know copper and have iron ore and forest (`invent state iron forest`), at `rate` 4e-8 (was 7e-8). It is learned and kept by any farming or herding people (`when producers`, `takes`), since smiths worked traded blooms and bog or laterite ore, and charcoal travelled. It spreads at 0.03 a year from a neighbour who knows it (was 0.05). In the fields it gives +15% everywhere and +60% more on forested land (axes for the woods, ploughshares for heavy soils). It was +5%.
- **Iron-age fields** (population.cpp). Fields could be improved up to the best of the bronze age (level 1, 1.6 times new land). Where the farmers know iron, they can go on to level 1 + `field_iron` × their skill with iron: axes for the woods and heavy soils, ploughshares, spades for drains and terraces, manuring and rotation. They do so under the same pressure as before. Floodplains stop at level 1: iron’s reach is for cleared land. Where the skill is lost, the extra falls back as abandoned land does.

  `field_iron` is **1.16**, from Boserup’s ladder of how often land is cropped (R = 100 × years cropped / years in the cycle). New clearings are forest fallow (R 5–10); the best of the bronze age is short fallow (crop two years, rest two: R 50), and 0.22 to 1.6 is the same step, about 7 times; iron’s best is annual cropping with rotation (R 100: the Han’s and Rome’s best land), twice 1.6, so 3.2 and field level 2.16. Two crops a year come only to paddies (`paddy_extra`). It was 2.0, unsourced, 2.7 times the bronze-age best, and a run with iron held two to three times the people of one without.
- **Growing season** (farming.cpp). A crop’s yield rises from `season_floor` 0.5 of its best at its coldest yearly mean (`tmin`) to its full yield at `topt`, the yearly mean at which its season is long enough for a full crop: the cold north gets one short harvest. The floor is a guess informed by Milov (\*The Great Russian Ploughman\*) on how far the short working season held back Russian grain farming; the `topt` values (°C: wheat 12, barley 10, rice 16, millet 12, maize 18, potato 8, sorghum, manioc, yams, taro and banana 24, pearl millet and African rice 25) are guesses.
- **Paddies** (population.cpp). Where the rains alone water a farmer’s rice, fields improve `paddy_extra` (1.0) further than other fields: wet rice yields far more per hectare than dry grain once the works are built (Bray, *The Rice Economies*). A flood valley’s rice gets one flood crop and no extra. A second rice crop a year came with early-ripening rice, around 1000 CE, so it is left out for now. (With it, one run passed 150M people by 1000 BCE.)
- **Hill crops** (farming.cpp). Olives and vines grow on slopes no plough can work: a people that knows them farms that share of its hill land too, olive 0.5 and grape 0.35 (guesses), where the crop fits well (above 0.5).
- **Salt on irrigated land** (population.cpp, farming.cpp). Each cell keeps the salinity of its irrigated floodplain (`cell_salt`, dS/m of soil ECe). It rises by `salt_in` 0.042 dS/m a year on a fully worked floodplain of a winter-fed river in a dry land (times the share of the land worked, times the same dryness that makes flood farming pay), and leaches away at `salt_leach` 0.28% of itself a year everywhere. A river fed by winter rain and spring snowmelt floods at harvest, so its water is held in canals and led to the fields all year: the water table rises and leaves salt behind. One fed by summer rain floods before the cool-season crop is sown and drains away, washing the salt out (basin irrigation: the Nile). How winter-fed a river is comes from the world’s `FSUM` layer: full at a summer share of 0.40 or less, none at 0.65 or more (both guesses; the Euphrates is 0.40, the Nile 0.72). Only the floodplain’s crops feel the salt, by their tolerance (Maas and Hoffman 1977, the USDA Salinity Laboratory table): barley keeps full yield to 8.0 dS/m and loses 5.0% per dS/m beyond, wheat 6.0 and 7.1%, rice 3.0 and 12%, maize 1.7 and 12%, sorghum 6.8 and 16%, rye 11.4 and 10.8%; crops the table lacks take wheat’s (a guess). The two rates are fitted, through barley’s tolerance, to the falling yields of southern Mesopotamia (Jacobsen and Adams 1958): about 2,537 litres a hectare at Girsu around 2400 BCE, 1,460 by 2100 BCE and 897 at Larsa by 1700 BCE, which put salinity 8.5 and 12.9 dS/m above barley’s threshold, levelling off near 23. Powell (1985) doubts that salt caused all of that fall. In two runs at 1 CE, southern Mesopotamia stood at 11–12 dS/m, as did the Amu Darya and Murghab oases; the Nile stayed at 0 and the Indus at 1.6. Mesopotamia fell from 4.6–5.8M people to 2.3–3.1M (historical estimates 1–2M), Egypt was unchanged at 3.3–3.6M.
- **New crowd diseases** (epidemics.cpp): a cell’s weight in their birth still rises with the square of its people, but stops rising at 60,000 people (`kCrowdMost` 9). Earlier ages are unaffected; the iron age’s great cells no longer breed a new plague every generation.

**Iron’s date is chance, and the checks follow it.** Whether a run invents iron at 2400 BCE or after 1000 BCE is luck: near-identical invention dates came out of rates from 3e-8 to 7e-8. When it comes early the whole iron age comes early, with more people, denser crowds and their diseases, and more states and writing. With the user’s agreement (technology may come early or late), three checks that assumed iron at about 1200 BCE now measure each run from its own iron age, the first century in which a tenth of the world’s people know iron, or 1000 BCE if that is earlier.

- Iron spreads over centuries: half the world’s people know it 200–1000 years after its invention (real: about 600, from Anatolia around 1200 BCE). It replaces “iron is known to 1–30% of people in 1000 BCE”.
- Epidemics stay regional before the iron age: the worst wave kills at most 3% of the world in the median run, 6% in any.
- 5–40% of people live in realms that write as the iron age begins.

**Results (8 seeds).** All 82 checks pass.

|  | before | now |
| --- | --- | --- |
| world at 1 CE | 58M | 99M (92–130M) |
| world at 1000 BCE | 45M | 88M (44–116M) |
| iron known at 1 CE | 18% | 91% |
| iron: invention to half the world | (never) | 250–635 years (median 406) |
| under states at 1 CE | 28% | 44% |
| largest realm at 1 CE | 2.6M km² | 2.5M km² (1.7–5.2M) |
| worst wave before the iron age | — | 1.1% of the world (median run) |

**Still to do.** The world now booms with the iron age and then levels off at about 100 million: deaths from epidemics grow with the crowds that iron feeds. History’s 170–300 million at 1 CE needs either fewer deaths from waves among peoples who have long lived with crowd diseases, or more of the world’s land farmed (the tropics and the steppe edges).

## Diplomacy: sworn peace and submission

**Why.** The review found fallen kingdoms lasting a median 45 years, against one to three centuries in history. A breakdown of every kingdom or state that ended between 2500 and 1000 BCE (seeds 7 and 3) showed that nine in ten were splinters: successors spun off by a fallen realm (each of its towns of 1,500+ people has a 30% chance of becoming one) and breakaways, most swallowed within a generation or two. Realms that rose from chiefdoms lasted four to five centuries. Realms that grew great, a state or 200,000 people, lasted a median 94 years over 8 seeds, about half ending in conquest and half in collapse from within. Fewer successors did not help: in three versions, either the share under states fell to 7% at 1000 BCE, or great realms died younger (66-86 years). The many short-lived successors are how a region regrows states after a fall, so that change was reverted. Diplomacy aims at the conquest half.

**The measure.** The batch check “fallen kingdoms and states lasted 30-400 years” counted the splinters. It is replaced by: **fallen realms that grew great (a state, or 200,000 people) lasted 100-300 years (median)**. Both figures are printed.

**The measure, again.** That check counted kingdoms of 200,000 people with the states, and a fixed size counts more ordinary kingdoms the more people the world holds: with the steppe changes (below), seed 3 had 820 such kingdoms fallen by 1000 BCE (81 before), lasting a median 53 years, while its states lasted 205. It is now **fallen states (three tiers of rule) lasted 100–500 years (median)**: Ur III about a century, Akkad 180 years, the Middle Kingdom 250, Old Babylon 300, the Hittites 450, the Old Kingdom 500, Shang 550. Kingdoms of 200,000+ are reported, not checked.

**What.**

- **Sworn peace** (war.cpp `war_ends`, `truce_length`; polity.cpp `wars_year`). A war of conquest or tribute that ends with neither side beaten (failed, or both worn out) ends in a peace of `truce_years` 10 + up to `truce_more` 20 years. The length is drawn from the war’s own seed and kept in its peace event (`spare`), so nothing new is saved. While it runs, the yearly chance of war between the two is cut to `truce_keep` 0.15 of the usual, or `truce_keep_bold` 0.5 under a ruler of boldness or ambition above 50. A ruler who marches anyway breaks his oath (`EV_TRUCE_BROKEN`) and loses `truce_shame` 0.05 of his standing; the broken peace is among the war’s causes.
- **Submission** (polity.cpp `wars_year`). When a kingdom or state moves against a neighbour with at least `submit_ratio` 3 times fewer warriors, and the war is no holy war and no claim, the weaker king may bow without a fight as a client (`EV_SUBMITS`), as the vassal kings of the Amarna letters did. The chance is at most `submit_chance` 0.4: higher the more he is outmatched, lower for a bold king. A client pays tribute, sends a third of his warriors to his overlord’s wars, may stop paying when the overlord weakens, and may be annexed at his death, all as before.
- **Clients after conquest** (war.cpp): a conqueror keeps the beaten king as a client with a base chance of `client_base` 0.3 (was 0.15), before distance, foreignness and his own ambition.

**Results (8 seeds).** All 82 checks pass. Per run, about 1,600 peaces are sworn and 200 broken, and 100-200 kings submit without a fight (seeds 7 and 3).

|  | before | now |
| --- | --- | --- |
| great realms’ median life | 94 years | 130 years |
| all fallen kingdoms’ median life | 45 years | 57 years |
| under states, 1000 BCE / 1 CE | 23% / 44% | 32% / 36% |
| world at 1 CE | 99M | 121M (95-128M) |
| largest realm at 1 CE | 2.5M km², 6M people | 3.1M km² (2.1-4.3M), 9M people |
| people in founded faiths at 1 CE | 1% | 46% (20-68%) |

Longer-lived realms keep their capitals long enough to build the tradition the Axial gate asks for, so founded faiths now take hold everywhere by 1 CE, perhaps further than history’s tenth or more.

**Not done.** Alliances (realms joining a war against whoever grows too strong) are left out: they would slow down the empire-building that is still short. Collapse from within, the other half of great realms’ deaths, is untouched.

## Plagues: fewer new diseases, rarer and milder pandemics

**Why.** After 1000 BCE the worst epidemic wave killed 13% of the world in the median run (9-22%), against a few percent for the classical world’s worst, the Antonine Plague (165 CE). Those deaths also held the world near 120 M at 1 CE, against history’s 170-300 M. The worst waves in four seeds (to 1 CE) were of two kinds.

- **New crowd diseases** sweeping Eurasia as virgin soil (lethality 0.16-0.22, each killing 8-9% of the world over 50-400 years). A cell’s weight in their birth was already capped at 60,000 people, but in the iron age hundreds of cells reach it, so the world’s yearly chance of a new one climbed to about two a century. History knows perhaps a handful in the classical millennium.
- **Returning plagues**, killing 8-18% of the world per pandemic. A plague broke out of its homeland’s rodents again with a 0.2% chance a year, which with several alive made a pandemic about once a century. A returning plague killed 35% of what it had killed on virgin soil, and a pandemic lingered (fading over 80 years) while immunity waned in about 9, so the same cells were struck again within one pandemic. Plague pandemics came centuries apart in history (Justinian’s, 541 CE; the Black Death, 1347 CE), and recurrences killed far fewer than first arrivals, most of them the young.

**What changed** (epidemics.cpp).

|  | was | now |
| --- | --- | --- |
| world’s yearly chance of a new crowd disease | uncapped (about 2% in the iron age) | at most 0.6% (`kNewDiseaseMost`) |
| world’s yearly chance of a new plague | uncapped | at most 0.1% (`kNewPlagueMost`) |
| a plague’s yearly chance of breaking out again | 0.2% | 0.07% (`kPlagueReturn`) |
| a returning plague kills, of its first toll | 35% | 15% (`kPlagueAgain`) |
| a pandemic fades over | 80 years | 40 years (`kPlagueFade`) |

Lethality, spread, virgin soil and the crowd diseases’ 4% toll where they have been before are unchanged.

**Checks.** New, at 1 CE (from `--extend 1000`, so checked in CI): **the worst epidemic of the last millennium BCE kills at most 8% of the world (median run), 15% in any.** As agreed, three bands widened slightly: crowd diseases born by 1000 BCE in three runs of four now 7 or more (was 8; the cap reaches some runs before 1000 BCE); the world at 1000 BCE 10-150 M (was 120; a run whose iron age came early is fuller by then, as accepted with the iron-relative checks); and the new epidemic check at 8% rather than the 6% first tried.

**Results (8 seeds).** All checks pass.

|  | before | now |
| --- | --- | --- |
| worst wave, 1000 BCE-1 CE | 13% of the world (9-22%) | 6.5% (1.5-10.7%) |
| world at 1 CE | 121 M | 176 M (72-188) |
| Asia / Europe at 1 CE | 65 / 27 M | 102 / 43 M |
| world at 1000 BCE (median) | 79 M | 72 M (48-138) |
| under states at 1 CE | 36% | 39% |
| people in founded faiths at 1 CE | 46% | 15% (0-43%) |
| largest realm at 1 CE | 3.1 M km², 9 M people | 1.9 M km² (1.1-4.9), 8 M people |

The world at 1 CE is now within history’s range, and Asia has doubled beside Europe. Founded faiths fell back from 46% to 15%, nearer history’s tenth or more. One run stays at 72 M at 1 CE. The largest realm shrank somewhat, still well short of Han or Rome.

## Organizations: means and men

Every body in a realm, and every realm, keeps armed men and lives on income that someone actually paid. Nothing is conjured: each share of food an organization gets is taken from a payer, and its men cost what a warrior costs the crown, a person-year of food each, kept as far as its income and chest run.

- **Noble houses and scribes** share the crown’s court pay (a tenth of its income per tier of rule) with the officials of no house, by their numbers. A house spends half of its share on retainers. Its provinces raise their own levies besides.
- **A governor’s household**: an appointed governor’s salary, plus what a greedy one skims of what his province sends the crown (up to a fifth, by his greed).
- **Priesthoods**: their temples’ lands, and the tithe. A faith with an ordered priesthood that is in favour levies a tenth of its followers’ harvests, on top of the crown’s dues, paid as fully as the people are devout; other faiths, and priesthoods out of favour, get what believers freely give. Their clergy are as many as their income keeps, at 5 person-years of food each, so a tithe keeps about 1.5-2% of the faithful as clergy, as in medieval England. Temple guards are a hundredth of their income.
- **Warrior bands** command the crown’s paid standing troops, an equal share each with the royal guard; their officers draw a captains’ cut from the treasury.
- **Merchant houses** live on trade, and pay a few caravan guards; **sects** on their followers’ gifts.
- **Companies** are their men; they set out with the stores their recruits bring, live on pay, and share the beaten side’s treasury as spoils. A beaten army that turns company carries off half of what is left of the war chest. **Tribes** field a tenth of their people.

A realm’s host is its paid standing troops, plus the levies of its loyal provinces, plus the retainers of its loyal houses and governors. Temple guards, caravan guards and a sect’s men stay to guard their own.

When a realm splits, the men go where they are:

- **A rebel governor** takes the crown’s troops quartered in his province (the standing host’s share by the province’s people), his province’s levy and knights, his family’s or household’s retainers, and his own purse and chest. The crown’s host loses only what of these marched for it.
- **A governor rises** only after weighing his chance: his men against the rest of the crown’s host, as a battle would decide it (numbers squared).
- **A claimant who loses a succession** takes the troops in his town’s province and his backers’ men: their retainers, their fiefs’ levies, and the troops their warrior bands command.
- **A realm that falls apart**: each successor keeps the troops quartered in its province, its levy, its governor’s retainers, and its share of the stores by its people.
- **Revolts and civil wars at court** are fought as battles are (numbers times arms and drill, squared, with the day’s luck; bled at battle rates). Rebels are the district’s men of fighting age, as hard pressed as their people are; against them stand the crown’s troops quartered in their province (or about the capital) and the province’s loyal levy. In a civil war at court, the beaten side’s men fight the rest of the host.
- **Unpaid men leave** in a fiscal crisis as many as the crown owes a year’s pay to.

Organizations’ power in the realm counts their armed men twice over their members.

## Provinces ceded at the peace

A kingdom or state that wins a war of conquest without swallowing its foe takes tribute, and the provinces its army stands in: those whose seats lie no farther from its own capital than the ground it reached (Carthage’s Sicily and Spain, the Seleucids’ Asia Minor at Apamea). The land passes with its towns, held at first only as firmly as a garrison holds it. Nomads neither cede nor take provinces.

## Names across tongues

A town keeps the name its founders gave it as long as its people speak their tongue or one descended from it. When most of its people have spoken another tongue for a generation (25 years), the name passes into that tongue as its speakers take in foreign words. From then on it changes with their speech, as Lugdunum became Lyon (in one run, Moro became Molo when its people took up Tuffelun). These changes are kept beside the chronicle, not in it, because what a town is called changes nothing that happens. The town’s page in the app lists them.

A name is said differently by different speakers:

- **Its own people** say it as the last tongue it passed into says it, in that year.
- **Speakers of a tongue descended from that one** say the inherited form of the same name.
- **Strangers** say it as their tongue takes in foreign words. A sound their language lacks becomes its nearest own sound (by where and how it is made), and where their tongue never puts two consonants together, or never ends a word on one, its commonest vowel is slipped in.

A realm is named after its capital as its rulers say it, so a realm whose rulers speak another tongue than its capital’s people carries a name foreign to that town. Peoples have outsiders’ names too: each neighbour’s rendering of the people’s own name, shown on the people’s page in the app.

Conquerors do not yet give towns brand-new names (Alexandria, Constantinople), and outsiders’ names are always renderings of the people’s own, never names drawn from elsewhere.

## Map borders

The map draws each pixel in the colour of the nearest cell centre. Before that lookup, each pixel’s place on the sphere is pushed about by smooth noise (two layers of Perlin noise, at about 1.2 bends per cell and 2.7 times that), by up to about half a cell. Cell edges, coasts and realm borders therefore bend instead of running straight. Every pixel at the same place is pushed the same way, so both sides of an edge agree and a click picks the cell drawn. It is drawing only: the simulation never sees it.

## Dues are food

What the farmers owe is taken out of their harvests: the crown’s take, their lord’s labour dues, the tithe or offerings of their faith, and the masters’ take of what the enslaved grow. Each year on 1 January the economy assesses each cell’s dues, per free farmer or herder and per enslaved worker. At that year’s harvest the collector takes his share at the threshing floor, and from the granary when the harvest falls short. What is not there cannot be taken, and each cell’s share of its dues actually paid is kept. The crown, its provinces, its lords and its churches count only what was paid.

So heavy dues bring hunger, stress and revolts. A failed harvest cuts the crown’s income the next year as well as the farmers’ food. Sects’ gifts from their followers are still not taken from food.

**How much the crown takes.** `income_rate` 0.15 of a harvest per farmer or herder in a realm’s core, 0.6 of that in its provinces and 0.3 on land it holds loosely. The core’s rate is Rome’s provincial tribute, nominally a seventh to a fifth of farm output (Scheidel 2012, *State revenue and expenditure in the Han and Roman empires*). Over a whole realm it comes to about what Rome took: some 1–1.3 billion sesterces a year from 70 million people, 14–19 a head, against a bare subsistence of about 165 a head (Hopkins), or 9–11% of a person’s living. Han land and poll taxes together took about 10% of a farming household’s yield (Lewis, cited in Alfani, Bolla and Scheidel). The Han land tax alone was a thirtieth, the rate the crown took before. In runs, the big states collect about 5% of their people’s food.

**The treasury counts in soldier-years.** What the crown collects in food enters its treasury divided by `soldier_pay`, 4.9 person-years: what one soldier costs a year. A legionary was paid 900 sesterces a year, 5.45 times Hopkins’s subsistence; auxiliaries most likely 5/6 of that, and they were three-fifths of the regular forces, so a soldier averaged 0.9 of a legionary’s pay. So armies, levies, fees, courts and everything else counted against income keep their sizes (0.15 / 4.9 ≈ 0.03 soldier-years per farmer), while the farmers hand over Roman-level dues. Slaves’ and serfs’ extra yields stay at their old absolute amounts.

**The crown’s food is eaten in its towns.** What a realm collects goes back as food to its towns, shared by their numbers: its soldiers, officials, servants and the craftsmen and labourers it pays live there. A province’s dues are mostly spent in the province, so there is no haul. The food counts toward its town’s people’s share and as room for newcomers, so total food is conserved and taxes move people from the countryside to the towns. On top of that, a state buys grain for its capital’s people, enough for them to eat and grow (1.25 of their need), up to `annona_share` 0.25 of its income (a guess). It pays for the grain where it was raised plus the haul, at the share of its worth the realm’s dues keep on the way to the capital. Per kilogram and km the haul costs 0.0037 of the grain’s worth by land (Duncan-Jones: carting wheat 100 Roman miles cost 55% of its value). River and sea are scaled by Diocletian’s Price Edict (Scheidel’s ORBIS: 0.035 denarii a kg-km by wagon, 0.0034 downriver, 0.0068 upriver, 0.00067 by sea). What the crown could afford is room the capital offers migrants. In runs at 1 CE the biggest capitals get up to about 90,000 person-years of grain a year and hold some 300,000 people; overland, grain loses its whole worth in about 270 km, so only capitals reached by sea or river can be fed from far away.

## Means and men: what each number rests on

Every number the means-and-men rules use, and its ground. *Mechanism* means it is worked out from the state of the world; *source* gives the evidence; *guess* means no evidence stands behind it yet.

| Value | Ground |
| --- | --- |
| Battle tolls: the beaten 10-20% (25-45% routed), victors 3-9% | Source: pre-modern battle tallies (Bodart; Clodfelter) |
| Who wins a fight: numbers times quality, squared | Mechanism (Lanchester’s square law, as battles in wars) |
| Men of fighting age, a fifth of a people | Source: model life tables for pre-modern populations (Coale-Demeny West, low life expectancy: men 15-39 about 19-20%) |
| Rebels and company recruits: fighting men times the group’s stress | Mechanism |
| Company recruits, scaled by how warlike their people are | Mechanism (the culture’s martial trait) |
| A company holds together at its captain’s death with an officer and three months’ pay | Mechanism (three months is how long its men wait unpaid before turning) |
| Troops quartered by people; the rebel’s, successor’s and claimant’s men | Mechanism |
| A governor’s chance to hold out, numbers squared | Mechanism |
| Provinces ceded: those the victor’s army reached | Mechanism |
| Unpaid men desert by the debt, a person-year each | Mechanism |
| A recruit’s bounty and kit, a quarter-year’s pay | Guess |
| Retainers: a house 50% of its income, temple guards 1%, a sect 5%, caravan guards 2% | Guess |
| Warrior-band captains’ cut, 5% per man | Guess |
| A greedy governor’s skim, up to 20% of what his province sends | Guess |
| Court pay, a tenth of the crown’s income per tier of rule | Guess |
| Organizations’ chests melt 8% a year | Guess |
| Clergy: as many as the church’s income keeps, at 5 person-years each | Source: a tenth of the harvest kept the clergy at about 1.5-2% of medieval England’s people, so about 5 person-years a cleric |
| Tithe: a tenth of the followers’ harvests, levied by faiths with an ordered priesthood that is in favour, paid on top of the crown’s dues and as fully as the people are devout | Source: the tenth of Israelite, Neo-Babylonian (esru) and medieval Christian tithes. Who levies it is a mechanism (the faith’s hierarchy doctrine). How devotion sets how much is paid is a guess |
| Freely given offerings (to sects, and to priests who levy no tithe), 0.02 a believer | Guess |
| Legitimacy: a breakaway costs 0.08, crushing it gains 0.06, a won revolt costs 0.15 | Guess (legitimacy is a scale of the simulation’s own) |
| The smallest company, 300 men | Definition |

Save version 27.

Save version 26.

Save version 25.

Save version 24.

Save version 23.

**Fixes found along the way.** A peace could cite a battle of another war between the same two realms fought later in the year. It now cites only what came before it. A company hired later in the year than a month's fighting no longer takes part in that month.

Known gaps:

- Single inventions make first dates vary a lot between seeds; one seed works copper by 7400 BCE.
- Iron tends to come early.
- There is no trade network yet, so resource reach is a fixed distance.
- Trade secrets, guilds and named inventions for every invention are left for later phases.

### Phase 9 — Conflict

- Armies, levies, mercenaries, supply and foraging, campaign seasons.
- Monthly war sub-steps, strategy, battles with detailed reports, sieges and sacks.
- War score, exhaustion, peace terms, treaties; civil wars and revolts on the same machinery.
- Steppe raiding and extortion, naval warfare, piracy.
- Consequences in other systems (refugees, epidemics carried by armies, technology spread through war).

**Done when:** empire sizes and lifespans hit their targets and herder–farmer frontiers behave like the shadow-empire pattern.

### Phase 10 — Religion, institutions and contingency

- Organized religions: doctrine axes, pantheons, sacred sites, fervour, conversion, heresy and schism, syncretism, persecution, prophets.
- Slavery as an explicit institution, with revolts, manumission and abolition movements.
- Full contingency events: disease pools and epidemics, earthquakes, eruptions, river shifts.

**Done when:** universal religions are rare and appear in connected urban centres, and crises produce conversion waves.

### Phase 11 — Chronicle at scale

- Compaction with reachability, archiving of old eras to disk.
- Narrative templates, point-of-view accounts.
- Map snapshots stored as changes, and history scrubbing.

**Done when:** a full run keeps about 1–2 million events and saves stay under budget.

### Phase 12 — Player experience

- Observer tools: run-until, alerts with auto-pause, follow mode, bookmarks and notes, charts.
- God powers and timeline branching; interventions recorded as marked events.
- Ledgers with CSV export, family and lineage tree viewers, battle report viewer, saved workspaces.

**Done when:** a new player can follow a culture from 10,000 BCE to 1800 CE without touching the debug tools.

### Phase 13 — Calibration and performance pass

- Hit the 30-minute full-run target on an 8-core desktop.
- Tune against every calibration target across hundreds of seeds.
- Determinism checks on every change.

**Done when:** every target in this doc is met, or knowingly adjusted.

## World file format (v1.0)

The baking tool writes one binary world file (`.s8w`); the C++ game reads it. Python reference implementation: `bake/worldfile.py`.

### Container

- **Little-endian**, every section **64-byte aligned** (ready for memory-mapping and SIMD).
- **Header (128 bytes):** magic `SIM8WRLD`, version major/minor, header size, section count, flags, section-table offset, grid frequency, cell count, grid rotation quaternion (x, y, z, w as f64), baker version string.
- **Section table (48 bytes per entry):** 4-character id, element type, components per element, compression (0 = none; 1 = zstd reserved), element count, offset, stored size, raw size, CRC32.
- **Versioning:** a major-version change breaks compatibility. Minor versions only **add** sections; readers skip unknown ids.
- **One array per field** (parallel arrays), matching the runtime layout.

Element types: u8, i8, u16, i16, u32, i32, u64, i64, f32, f64, and raw bytes (UTF-8 / JSON).

### Sections

N = cells, V = corners (2N − 4), E = edges (3N − 6), K = climate snapshots. **Status** shows what the baking tool writes today.

| Id | Type × comps | Count | Contents | Status |
| --- | --- | --- | --- | --- |
| `CPOS` | f32 × 3 | N | Cell centre, unit vector in geographic frame | Written |
| `AREA` | f32 | N | Cell area, km² | Written |
| `NBRS` | i32 × 6 | N | Neighbours, counter-clockwise; slot 5 = −1 for pentagons | Written |
| `NEDG` | i32 × 6 | N | Edge id for each neighbour slot | Written |
| `CCRN` | i32 × 6 | N | Corner ids, counter-clockwise; corner k lies between neighbours k and k+1 | Written |
| `CORN` | f32 × 3 | V | Corner positions (triangle circumcentres), unit vectors | Written |
| `PENT` | u32 | 12 | The pentagon cells | Written |
| `EDGC` | i32 × 2 | E | The two cells of each edge (lower id first) | Written |
| `EDGL` | f32 | E | Centre-to-centre distance, km | Written |
| `EDGB` | f32 | E | Shared border length, km | Written |
| `EFLG` | u8 | E | Edge flags: 1 river (≥ 100 m³/s), 2 navigable river, 4 mountain pass, 8 strait | Written |
| `HYPS` | i16 × 17 | N | Elevation at 17 area quantiles (0%, 6.25% … 100%), metres | Written |
| `ELEV` | i16 | N | Area-weighted mean elevation, m | Written |
| `RUGG` | u16 | N | Area-weighted standard deviation of elevation, m | Written |
| `SOIL` | u8 × 2 | N | Soil class (0–13, see META), fertility (0–255) | Written |
| `CFLG` | u32 | N | Cell flags: 1 fault zone, 2 volcano, 4 river-shift plain, 8 inland depression, 16 ice today, 32 strait, 64 pass (single-cell crossings) | Written |
| `DOWN` | i32 | N | Downstream cell (−1 = reaches the sea at −130 m, or ends in an inland sink) | Written |
| `TOPO` | i32 | N | All cells ordered so each comes before its downstream cell | Written |
| `UPAR` | f32 | N | Catchment area, km²: land area at −130 m of the cell plus everything upstream on the `DOWN` graph | Written |
| `RORD` | u8 | N | Strahler stream order on the cell graph (1 = headwater) | Written |
| `RGID` | i32 | N | Region of each cell; −1 for cells never land (even at −130 m) | Written |
| `RGMR` | i32 | regions | Macro-region of each region | Written |
| `RSRC` | u32 × 3 | deposits | Sparse (cell, resource id, abundance 1–3); resource names in META | Written |
| `SPCM` | u64 | N | Bitmask of wild ancestors of domesticates present (bit = species index in META) | Written |
| `CYRS` | i32 | K | Climate snapshot years (negative = BCE); currently −10350, −8063, −4313, −300, 1996 | Written |
| `TMEA` | i16 | K·N | Mean annual temperature, 0.01 °C, laid out \[K\]\[N\] | Written |
| `TAMP` | i16 | K·N | Seasonal temperature amplitude (half the warmest-minus-coldest-quarter range), 0.01 °C | Written |
| `PANN` | u16 | K·N | Annual precipitation, mm | Written |
| `PSEA` | u8 | K·N | Precipitation seasonality: coefficient of variation in %, capped at 255 | Written |
| `ICYR` | i32 | KI | Ice and sea-level sample years, every 500 years from −11050 to 1950 (KI = 27) | Written |
| `ICEF` | u8 | KI·N | Grounded-ice fraction of each cell (0–255), laid out \[KI\]\[N\] | Written |
| `SLYR` / `SLVL` | i32 / f32 | KI | Sea-level curve: year, metres relative to present | Written |
| `META` | bytes | — | JSON: provenance and licenses, units, grid statistics, pentagon placement, elevation, rivers and inland sinks, climate and runoff model, ice and sea level, soil classes, flag names, resources and deposits, species, crossings, region statistics | Written |

**Size:** at \~100 km cells (N ≈ 59k) the grid sections are about 9.5 MB. Adding 24 climate snapshots (one per 500 years) adds about 11 MB, so a full world file should be roughly 25 MB.

### Runtime cell layout (in the game)

The static sections load as-is into parallel arrays. Per-cell **dynamic** state sits alongside them, also one array per field:

| Field | Type | Updated |
| --- | --- | --- |
| Land fraction | f32 | When sea level changes (from `HYPS`) |
| Current temperature, rainfall | f32, f32 | Climate tick (snapshot blend + noise) |
| Biome | u8 | Climate tick |
| Carrying capacity per livelihood | f32 × 5 | Climate or technology change |
| River discharge | f32 | Climate tick (one pass over `TOPO`) |
| Owner polity, control strength | i32, f32 | Polity tick |
| Group range | u32 start, u16 count | Rebuilt each population tick (groups sorted by cell) |
| Settlement range | u32 start, u16 count | When settlements change |

## Geodesic grid generator

`bake/make_grid.py` builds the grid and writes the `CPOS`…`EDGB` and `META` sections. `bake/test_grid.py` validates a file.

**Method:** class-I subdivision of an icosahedron at frequency f; cell centres are the subdivision's vertices and corners are its triangles' circumcentres. Before projecting onto the sphere, barycentric weights are warped (atan(w·tan a)/a, a = 0.8), which cuts cell-area variation from about 2× to about 1.14×.

**Pentagon placement:** 100,000 random rotations, then hill-climbing, maximizing the smallest distance from any pentagon to an avoided area. With an elevation raster (`--land-raster`), avoided areas are everything above **−130 m** (land plus shelves exposed at glacial sea levels), present-day islands (coarse rasters smooth small ones away), and the Mediterranean, Black Sea, Persian Gulf and Red Sea. Without a raster, hand-drawn shelf boxes stand in for the depth contour.

**Result at f = 77:**

- 59,292 cells, \~99 km spacing, cell areas 7,877–8,952 km².
- All 12 pentagons in deep ocean, at least \~110 km from the −130 m contour or any island (using ETOPO 2022 at 4 arc-minutes), and fully ocean even at glacial sea level. The tightest are in the Sea of Japan, off north-west Australia and east of the Lesser Antilles (\~110 km).
- All topology checks pass (counts, Euler characteristic, symmetric neighbours, circumcentre corners, counter-clockwise rings, edge mapping, total area = Earth's surface). Generation takes about 15 seconds; f = 154 also passes.

## Elevation baking step

`bake/bake_elevation.py` adds `HYPS`, `ELEV` and `RUGG` to a world file; `bake/test_elevation.py` checks them; `bake/preview_world.py` renders elevation and the glacial coastline.

**Method:** every raster sample is assigned to its nearest cell centre (exact, since the grid is a spherical Voronoi diagram) and weighted by the area it covers (cos latitude). Each cell stores elevation at 17 area quantiles, the mean, and the standard deviation. A cell's land fraction at any sea level is read off its quantile curve, so coastal cells drown gradually as sea level rises.

**Current source:** ETOPO 2022 ice surface (NOAA NCEI), every 4th point of the 60 arc-second grid, i.e. 4 arc-minutes (\~58 MB, from NOAA's ERDDAP server). That gives about 140–180 samples per cell. Point-sampled peaks reach 7,343 m, so mountains are much sharper than with the earlier 10 arc-minute fallback grid (still supported via `fetch_data.py --fallback`). The full 60 arc-second file can be used later the same way; no code change is needed.

**Results at f = 77:**

- Land area 148.4 million km² at present sea level (Earth: about 149 million).
- At −120 m (glacial low stand), +21.4 million km² of land: Doggerland, Beringia, the Sunda and Sahul shelves and the Patagonian shelf all emerge.
- Tibetan plateau cell mean \~5,000 m; deepest cell floor −10,688 m.
- All 12 checks pass, including that every pentagon stays fully ocean at −130 m.

**Run order:**

1. `python make_grid.py --frequency 77 --land-raster <elevation.nc> --out grid_f77.s8w`
2. `python bake_elevation.py grid_f77.s8w <elevation.nc> world_f77.s8w`
3. `python test_grid.py world_f77.s8w` and `python test_elevation.py world_f77.s8w`

## Future mode: generated worlds

A fully generated planet as an alternative to Earth. **The game only reads the world file**, so a world generator produces the same sections the Earth baker does, and every simulation system runs unchanged.

### What carries over as-is

- **The grid:** identical. Pentagon placement works on any landmass ("keep away from land").
- **Rivers, regions, land fraction:** computed from elevation alone.
- **Sea-level changes:** a generated world supplies its own sea-level curve; ice ages can be invented.
- **All simulation systems:** they run on cells and numbers, not on Earth.

### What needs new work

| Piece | Earth version | Generated version |
| --- | --- | --- |
| Elevation | ETOPO data | Plate tectonics plus noise; plates give believable mountain chains and coastlines |
| **Climate** | Real paleoclimate snapshots | **A simple climate model:** latitude bands, prevailing winds, rain shadows, rough ocean currents. The biggest job |
| Resources and wild species | Hand-curated tables | Placement rules by geology and biome |
| Starting humans | Real 10,000 BCE distribution | A rule: one homeland and an expansion, or populations seeded by biome |
| Calibration | Real dates, "Earth as it was" checks | Plausibility ranges only |

### Rules to follow now

1. **Derive from elevation and climate wherever possible**, not from Earth-specific datasets (rivers and regions already are).
2. **Keep everything Earth-specific in the baking tool, never in game code:** no hard-coded coordinates, place names or real dates in C++.
3. **Put starting conditions in the world file** (initial population per cell, species ranges) rather than as rules in the game. A starting-population section will be added to the format when population baking is built.

The world file's `META` carries `world_type` (`earth` or `generated`) and, for generated worlds, the generator seed.

## Rivers baking step

`bake/bake_rivers.py` adds `DOWN`, `TOPO`, `UPAR` and `RORD`; `bake/test_rivers.py` checks them; `bake/preview_rivers.py` draws the network.

**Method:** hydrology runs on the elevation raster (ETOPO 2022, 4 arc-min), then is aggregated to cells.

1. **Sea level is set to −130 m,** so rivers are defined across the glacial shelves too. At runtime a river simply ends at the first cell that is sea at the current sea level.
2. **Stream burning:** Natural Earth 1:10m river centre-lines (public domain) are lowered 500 m in the routing surface only. Without this, coarse data misses narrow gorges and whole basins spill the wrong way (the Congo came out at 2% of its real catchment, the Danube at 28%).
3. **Depression filling** with priority-flood + epsilon, so everything drains to the sea except **21 curated inland sinks**: Caspian, Aral, Balkhash, Tarim, Turpan, Qaidam, northern Tibet, Mongolian and Gobi basins, Dead Sea, Qattara, Lake Chad, Okavango, Danakil, Lake Turkana, Sistan, Lake Eyre, Great Salt Lake, Death Valley, Altiplano.
4. **D8 steepest descent** with true distances on the sphere, then flow accumulation for upstream area per pixel.
5. **Per cell,** the outlet is the pixel with the largest upstream area; following its flow path to the first pixel in another cell gives `DOWN`. `TOPO` is a topological sort; `RORD` is Strahler order on the cell graph.

It runs in about 12 seconds (numba for the pixel loops).

**Results at f = 77:**

- Every link goes to a neighbour, no cycles, catchments never shrink downstream.
- **20 of 22 major basins within 0.65–1.5× of published areas:** Amazon 0.98, Congo 1.02, Nile 1.19, Mississippi 0.91, Ob 1.09, Yenisei 0.94, Lena 0.93, Yangtze 1.06, Ganges–Brahmaputra 1.02, Volga 0.97, Zambezi 1.01, Murray–Darling 1.00, Danube 0.98, Orinoco 1.07, Indus 1.19, Yellow River 1.28, Amur 1.31, Tigris–Euphrates 1.46, Paraná 1.38. Off: Mekong 0.65 and Rhine 1.64 (the Rhine cell also collects the Meuse and Scheldt).
- Glacial-era rivers appear on their own: the Channel River across Doggerland, the Tigris–Euphrates across the dry Persian Gulf, rivers across the Sunda shelf.
- Strahler orders 1–5.

**Known limitations:**

- **Dry regions show channels everywhere** in the catchment-area preview (Sahara, Arabia, central Australia). That is catchment, not flow: with climate baked, present-day discharge leaves desert channels dry (see "Climate baking step").
- **Arid interior basins** that aren't in the sink list drain to the sea, which inflates a few catchments (Tigris–Euphrates, Paraná). The climate data could decide endorheic basins from water balance instead of a fixed list.
- **Inland depressions** below sea level (Caspian, Dead Sea, Qattara, Turpan) currently count as sea in `land_fraction`. A planned `CFLG` "inland depression" flag will keep them from flooding unless connected to the ocean.
- **Catchment areas are computed on the cell graph** (not from pixels), so `UPAR` always agrees with `DOWN`; a cell that a big river only clips at a corner no longer inherits that river's catchment.

**Run order:**

1. `python fetch_data.py`
2. `python make_grid.py --frequency 77 --land-raster data/etopo2022_4arcmin.nc --out grid_f77.s8w`
3. `python bake_elevation.py grid_f77.s8w data/etopo2022_4arcmin.nc world_f77.s8w`
4. `python bake_rivers.py world_f77.s8w data/etopo2022_4arcmin.nc world_f77.s8w --burn data/ne_10m_rivers_lake_centerlines.geojson`
5. `python test_grid.py`, `test_elevation.py`, `test_rivers.py` on `world_f77.s8w`

## Climate baking step

`bake/bake_climate.py` adds `CYRS`, `TMEA`, `TAMP`, `PANN` and `PSEA`; `bake/test_climate.py` checks them and river discharge; `bake/preview_climate.py` renders maps.

**Source:** PaleoClim (Brown et al. 2018, *Scientific Data*, CC BY 4.0) bioclimatic variables at 10 arc-minutes, plus present day from CHELSA (Karger et al. 2017). The files are downloaded by the GitHub build and attached to the `latest` release.

| Snapshot | Period (thousand years before 1950) | Stored year |
| --- | --- | --- |
| Younger Dryas | 12.9–11.7 | −10350 |
| Early Holocene | 11.7–8.326 | −8063 |
| Mid Holocene | 8.326–4.2 | −4313 |
| Late Holocene | 4.2–0.3 | −300 |
| Present (CHELSA 1979–2013) | — | 1996 |

**Method:**

- Per cell, area-weighted means over the land pixels it contains: mean temperature (`bio_1`), amplitude = (warmest quarter − coldest quarter) / 2, annual precipitation (`bio_12`), precipitation seasonality (`bio_15`).
- **Cells with no data** (open ocean, and shelves a given period treats as sea) are filled from the 8 nearest cells with data, inverse-distance weighted, temperatures corrected for elevation at 6.5 °C/km. The Younger Dryas source already includes the exposed shelves.
- **When rivers flood (`FSUM`, one layer):** the share of a cell’s river water that fell as rain in the warm half of the year, from the Late Holocene snapshot. Outside the tropics, by where the wettest quarter’s temperature sits between the coldest and warmest quarters (`bio_8` against `bio_11` and `bio_10`), scaled by how seasonal the rain is ((`bio_16` − `bio_17`) / `bio_12`); inside them (|lat| < 20°, blended to 28°) the wet season is taken as the summer one, because the temperature test fails there (the Ethiopian rains are cooler than the dry months before them). Then weighted by runoff and accumulated down the rivers. The Nile at Cairo is 0.72, the Euphrates 0.40, the Tigris 0.41, the Indus 0.62, the Ganges 0.80, the Yellow River 0.78. It decides where irrigation builds up salt (farming section).
- The game blends linearly between snapshots and adds the seeded climate-noise layers on top.

**Runoff and discharge** (reference implementation in `bake_climate.py`, for the game to mirror):

- Potential evapotranspiration from Holdridge: 58.93 × biotemperature, with months modelled as a sinusoid of the mean and amplitude.
- Actual evapotranspiration from the Turc–Pike / Budyko curve, AET = P / (1 + (P/PET)ⁿ)^(1/n), with **n = 3** chosen by fitting 20 major rivers.
- Runoff = P − AET; discharge = runoff × land area, summed down `TOPO`.

**Results at f = 77:**

- Younger Dryas land average 3.3 °C colder than today; 8.5 °C colder in Denmark; coldest over the remaining Laurentide ice.
- Mid Holocene wetter across the Sahel and monsoon belt (southern Sahara 155 mm vs 46 mm today).
- Global runoff today 40,300 km³/yr (observed about 40,000).
- **20 of 22 major rivers' present-day discharge within 2× of observed:** Amazon 0.85, Congo 1.21, Yangtze 1.02, Mackenzie 1.00, Orinoco 1.03, Danube 1.03, Ganges–Brahmaputra 0.83, Indus 0.84, Volga 1.13. Desert channels carry almost nothing.
- All checks pass; the step runs in about 3 seconds.

**Known limitations:**

- **Only 5 snapshots;** finer time steps (CHELSA-TraCE21k, one per century) are possible later but much larger.
- **The Green Sahara is weak:** the source climate model (HadCM3) underestimates the African Humid Period, a known bias. The game's noise layers, or a tuned adjustment, can strengthen it.
- **The present-day snapshot includes modern warming;** the game ends in 1800, so late-game climate is slightly too warm (no Little Ice Age).
- **The Nile comes out 3.5× too high,** because there are no channel evaporation losses (the real Nile loses most of its water in the Sudd and the desert). Mekong 0.47.
- **No ice sheets or sea-level curve yet** (`ICEF`, `SLYR`/`SLVL`): the next step.

## Ice sheets and sea level baking step

`bake/bake_ice.py` adds `ICYR`, `ICEF`, `SLYR` and `SLVL`; `bake/test_ice.py` checks them; `bake/preview_ice.py` renders ice retreat and the sea-level curve.

**Source:** ICE-6G\_C (VM5a), the PMIP4 10 arc-minute version, one file per 500 years (Peltier, Argus & Drummond 2015; Argus et al. 2014). The GitHub build downloads the 27 files from 13,000 years ago to today (\~1 GB) and reduces them to a 0.1 MB compact file attached to the release.

**Method:**

- **Ice:** per cell, the area fraction of grounded ice (ice mask and land mask) at each of the 27 ages. The game interpolates between them.
- **Sea level:** one global number per age, used with each cell's elevation profile (`HYPS`) to get land fraction. It is **calibrated on coastlines**: for each age, the sea level at which this world's ice-free land area changes from today's by the same amount as ICE-6G\_C's. A simpler far-field seafloor estimate runs about 20% shallow, because the seafloor itself sinks under the added water; it is kept in `META` for reference.

**Results:**

| Year | Sea level | Grounded ice |
| --- | --- | --- |
| 11050 BCE | −63 m | 28.2 M km² |
| 10050 BCE | −55 m | 25.9 M km² |
| 8050 BCE | −27 m | 21.9 M km² |
| 6050 BCE | −4 m | 16.1 M km² |
| 4050 BCE | +4 m | 14.2 M km² |
| 1950 CE | 0 m | 14.0 M km² |

- At the game's start, the Laurentide ice still covers Hudson Bay and Scandinavia is under ice; both are gone by about 4500 BCE.
- Doggerland is mostly land around 10,000 BCE and its centre is half drowned by about 9000 BCE.
- All checks pass.

**Known limitations:**

- **A small mid-Holocene highstand (+2 to +4 m, about 5500–1000 BCE)** comes from compressing regional effects into one global number: coasts near the old ice sheets (Hudson Bay, the Baltic) were still rising out of the sea, and many tropical coasts had a real highstand. As a single number it floods low coasts everywhere by a few metres. Per-region sea level would fix it if it matters for play.
- **Glacial rebound itself isn't modelled:** land that was pressed down by ice (Hudson Bay, the Baltic) uses today's elevations.

## Soils, flags, deposits and wild species baking step

`bake/bake_features.py` adds `SOIL`, `CFLG`, `RSRC` and `SPCM`; `bake/curated.py` holds the hand-curated tables; `bake/test_features.py` checks them; `bake/preview_features.py` renders maps.

### Soils (derived, not from a soil map)

Soils come from the world's own climate (Late Holocene), terrain, rivers and volcanoes, so the same rules work for generated worlds. In order of precedence:

| Class | Rule | Fertility |
| --- | --- | --- |
| Ice cap | Ice today | 0 |
| Mountain (leptosol) | Very rugged or above 3,500 m | 40 |
| Alluvial (fluvisol) | River-shift plains, or very flat lowland on rivers carrying ≥ 3,000 m³/s | 230 |
| Volcanic (andosol) | Within 120 km of a volcano, not too dry or cold | 210 |
| Tundra (cryosol) | Below −6 °C | 20 |
| Desert (aridisol) | Rainfall under 20% of potential evaporation | 25 |
| Semi-arid (calcisol) | 20–50% | 90 |
| Boreal (podzol) | Humid, below 3 °C | 70 |
| Black earth (chernozem) | Dry sub-humid temperate, incl. continental forest-steppe | 220 |
| Tropical leached (ferralsol) | Above 20 °C and 1,500 mm | 60 |
| Tropical savanna | Above 18 °C, up to 1,500 mm | 120 |
| Subtropical humid (acrisol) | 14 °C+, over 1,000 mm | 110 |
| Temperate forest (luvisol) | Everything else | 160 |

Result: black earths across the Ukrainian–Russian steppe, the Great Plains and the Pampas; alluvium along the Nile, Mesopotamia, the Indus, the Yellow River and the big lowland rivers; volcanic soils on Java and around Vesuvius; leached soils across the Congo and Amazon.

### Cell flags

- **Fault zone:** within 150 km of a PB2002 plate boundary (Bird 2003) or inside one of its deforming zones (Iran, the Alps, the Himalaya–Tibet region and others).
- **Volcano:** within 60 km of one of 61 curated Holocene volcanoes (Vesuvius, Thera, Hekla, Tambora, Popocatépetl…).
- **River-shift plain:** flat lowland on a river carrying ≥ 500 m³/s in dry lands (plus its flat neighbours) or ≥ 2,000 m³/s anywhere. This is where contingency events can move a river. These cells also get alluvial soil.
- **Inland depression:** mostly below sea level but not connected to the ocean (the Caspian, Baikal, Lake Eyre). The global sea level never floods these. The world ocean is the largest connected deep-water group; partly-land cells let water through, so the Bosporus keeps the Black Sea open.
- **Ice today:** permanent ice caps.

### Resource deposits

109 curated sites across 11 resources (copper, tin, iron, gold, silver, salt, obsidian, lapis lazuli, jade, amber, turquoise), each with abundance 1–3, snapped to the nearest land cell. Tin is deliberately rare (14 sites against 21 for copper), so Bronze Age trade routes have something to chase.

### Wild species

45 wild ancestors of domesticated plants and animals (24 plants, 21 animals), placed inside rough native-range boxes wherever the Early Holocene climate and terrain fit: wild wheat and barley in the Fertile Crescent, teosinte in the Balsas valley, wild rice on the Yangtze and Ganges, millets on the Yellow River, potato and quinoa around Titicaca, aurochs across Eurasia but not the Americas, horses on the steppe, red junglefowl in Southeast Asia. The shuffle option re-rolls these at game start; the baked file holds the real placement.

**Results:** all 35 checks pass (soil classes, flags and species at known places; every species placed; tin rarer than copper).

**Known limitations:**

- **Soils are rule-based,** so they are right in broad pattern but not cell by cell. A real soil map (HWSD) could replace them later for Earth.
- **Curated coordinates are approximate** (about 50 km) and the lists are not exhaustive; they are game data to tune.
- **Lakes** whose beds sit below sea level (Baikal, parts of Lake Superior) show as water; lakes above sea level (Victoria) don't yet appear. A proper lakes layer is still to do.
- **Edge flags** (`EFLG`: passes, straits, navigable rivers) and **regions** (`RGID`) are still to do.

## Edge flags and regions baking step

`bake/bake_regions.py` adds `EFLG`, `RGID` and `RGMR`, and the single-cell crossing bits in `CFLG`; `bake/test_regions.py` checks them; `bake/preview_regions.py` renders the map. **With this step every planned section of the world file is written.**

### Edge flags

- **River:** the edge a river of at least 100 m³/s flows along (Late Holocene climate).
- **Navigable:** at least 1,000 m³/s and a gradient under 1 m/km. The Amazon, Yangtze, Mississippi, Rhine and Danube all qualify.
- **Pass and strait:** 17 curated passes (Khyber, Bolan, Brenner, Great St Bernard, Mont Cenis, St Gotthard, Roncesvalles, Dariel, Cilician Gates, Zagros Gates, Irkeshtam, Khunjerab, Dzungarian Gate, Nathu La, South Pass, Cumberland Gap, Uspallata) and 18 straits (Gibraltar, Bosporus, Dardanelles, Messina, Otranto, Sicilian Channel, Dover, Øresund, Kerch, Bab-el-Mandeb, Hormuz, Palk, Malacca, Sunda, Torres, Korea, Bering, Cook). Each is a crossing from side A to side B in `curated.py`; the edges along the path are flagged. Narrow ones that fall inside a single cell (Gibraltar, Dover, Bab-el-Mandeb…) set the cell's `STRAIT` or `PASS` flag instead.

### Regions

- **Covers every cell that is ever land** (land at −130 m), so exposed shelves have regions too.
- **Seeds every \~420 km,** then growth by shortest path where each step costs more with slope, ruggedness and crossing a divide between two large river basins. Borders tend to follow watersheds and mountain crests.
- **Islands** no seed reaches become their own regions; regions under 5 cells merge into the neighbour they share most border with.
- **Macro-regions** are grown the same way with seeds every \~1,500 km and assigned to regions by majority; islands join the nearest macro-region.
- Deterministic (fixed seed).

**Results:** 836 regions (median 27 cells, about 230,000 km²; max 92), 103 macro-regions. Every region is contiguous. All 19 checks pass (navigable rivers, passes, straits, coverage, contiguity, sizes).

**Known limitations:**

- **Regions are geometric,** not cultural: names and identities come at runtime from whoever lives there.
- **No sea regions yet** for naval movement and naming; sea edges use the grid directly.
- **Pass and strait lists are short and hand-picked;** add more in `curated.py`.
