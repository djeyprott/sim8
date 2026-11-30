"""Hand-curated tables for the Earth world: resource deposits, Holocene volcanoes,
and the native ranges of wild species that were domesticated.

Coordinates are approximate (to roughly 50 km), which is well inside a 100 km
cell. These are game data compiled from general historical and archaeological
knowledge, not survey-grade references; tune them freely.

Everything here is Earth-specific. A generated world supplies its own versions
of these tables (see "Future mode: generated worlds" in the design doc).
"""

# --------------------------------------------------------------------------
# Resource deposits: resource -> list of (site, lon, lat, abundance 1-3)
# Abundance: 1 = minor or locally important, 2 = regionally important,
# 3 = major (traded over long distances in history).

RESOURCES = {
    "copper": [
        ("Faynan / Timna", 35.4, 30.6, 2), ("Cyprus (Troodos)", 33.0, 35.0, 3),
        ("Ergani (Anatolia)", 39.7, 38.3, 3), ("Sinai", 33.4, 29.0, 2), ("Oman (Magan)", 56.5, 24.0, 3),
        ("Anarak (Iran)", 53.7, 33.3, 2), ("Mes Aynak (Afghanistan)", 69.3, 34.3, 2),
        ("Rudna Glava (Serbia)", 22.0, 44.3, 2), ("Ai Bunar (Bulgaria)", 25.6, 42.5, 2),
        ("Mitterberg (Alps)", 13.1, 47.4, 2), ("Rio Tinto (Iberia)", -6.6, 37.7, 3),
        ("Great Orme (Wales)", -3.85, 53.33, 1), ("Ross Island (Ireland)", -9.5, 52.05, 1),
        ("Kargaly (Urals)", 55.3, 52.0, 3), ("Altai", 86.0, 50.0, 2), ("Tonglushan (Hubei)", 114.9, 30.1, 3),
        ("Khetri (Rajasthan)", 75.8, 28.0, 2), ("Copperbelt", 27.9, -12.8, 3), ("Akjoujt (Mauritania)", -14.4, 19.75, 1),
        ("Lake Superior", -88.5, 47.2, 3), ("Atacama", -68.9, -22.3, 3),
    ],
    "tin": [
        ("Cornwall", -5.2, 50.3, 3), ("Erzgebirge", 13.0, 50.5, 3), ("Galicia / N Portugal", -8.0, 42.0, 2),
        ("Brittany", -2.5, 47.5, 1), ("Tuscany (Campiglia)", 10.6, 43.06, 1), ("Kestel (Anatolia)", 34.9, 37.4, 1),
        ("Eastern Desert (Egypt)", 34.5, 25.0, 1), ("Deh Hosein (Iran)", 48.9, 33.7, 1),
        ("Mushiston (Tajikistan)", 68.4, 39.3, 2), ("Gejiu (Yunnan)", 103.2, 23.4, 3),
        ("Kinta Valley (Malaya)", 101.0, 4.5, 3), ("Phuket", 98.4, 8.0, 2), ("Jos Plateau", 8.9, 9.9, 2),
        ("Bolivian tin belt", -66.9, -18.5, 3),
    ],
    "iron": [
        ("Pontic Anatolia (Chalybes)", 39.0, 41.0, 3), ("Noricum", 14.5, 47.0, 3), ("Elba", 10.3, 42.8, 3),
        ("Meroe", 33.75, 16.9, 2), ("Nok / Taruga", 7.5, 8.9, 2), ("Lake Victoria (Buhaya)", 31.5, -1.5, 2),
        ("Shanxi / Hebei", 113.0, 37.5, 3), ("Bihar / Jharkhand", 85.5, 23.0, 3), ("Sri Lanka", 80.7, 6.8, 2),
        ("Chugoku iron sands (Japan)", 133.0, 35.2, 2), ("Bergslagen (Sweden)", 15.0, 60.0, 3),
        ("Lorraine", 6.0, 49.2, 2), ("Siegerland", 8.0, 50.9, 2), ("Holy Cross Mountains", 21.0, 50.9, 2),
        ("Urals", 59.9, 57.9, 3), ("Mesabi (Great Lakes)", -92.5, 47.5, 3),
    ],
    "gold": [
        ("Nubia", 33.5, 21.0, 3), ("Eastern Desert (Egypt)", 34.3, 25.5, 2), ("Lydia (Pactolus)", 28.0, 38.5, 2),
        ("Colchis", 42.0, 42.5, 2), ("Transylvania", 23.0, 46.2, 3), ("Las Medulas (Iberia)", -6.75, 42.45, 3),
        ("Dolaucothi (Wales)", -3.95, 52.04, 1), ("Bambuk / Bure", -11.0, 13.0, 3), ("Akan (Ghana)", -1.8, 6.3, 3),
        ("Zimbabwe", 30.0, -19.0, 3), ("Kolar (India)", 78.3, 12.95, 2), ("Altai", 86.5, 51.0, 2),
        ("Lena (Siberia)", 115.0, 59.0, 1), ("Colombian Andes", -75.5, 6.0, 3), ("Peruvian Andes", -77.0, -8.0, 2),
        ("Sierra Nevada (California)", -120.8, 38.5, 2),
    ],
    "silver": [
        ("Laurion", 24.05, 37.7, 3), ("Siphnos", 24.7, 36.98, 1), ("Cartagena / SE Iberia", -1.0, 37.6, 3),
        ("Taurus (Bolkardag)", 34.6, 37.4, 2), ("Harz (Rammelsberg)", 10.4, 51.9, 2), ("Kutna Hora", 15.3, 49.95, 2),
        ("Panjshir", 69.6, 35.4, 2), ("Iwami (Japan)", 132.4, 35.1, 3), ("Potosi", -65.75, -19.6, 3),
        ("Zacatecas", -102.6, 22.8, 3),
    ],
    "salt": [
        ("Hallstatt", 13.65, 47.56, 3), ("Wieliczka", 20.05, 49.98, 3), ("Cheshire", -2.5, 53.25, 2),
        ("Dead Sea", 35.5, 31.5, 3), ("Lake Tuz", 33.4, 38.8, 2), ("Taghaza", -4.95, 23.6, 3), ("Bilma", 12.9, 18.7, 2),
        ("Danakil", 40.3, 14.2, 3), ("Zigong brine wells", 104.8, 29.35, 3), ("Lake Texcoco", -99.0, 19.45, 2),
        ("Salar de Uyuni", -67.5, -20.2, 2), ("Salinas Grandes", -65.0, -29.8, 1),
    ],
    "obsidian": [
        ("Melos", 24.43, 36.69, 3), ("Lipari", 14.95, 38.48, 3), ("Monte Arci (Sardinia)", 8.75, 39.75, 2),
        ("Gollu Dag (Cappadocia)", 34.55, 38.25, 3), ("Nemrut Dag", 42.23, 38.65, 3), ("Armenian highlands", 44.8, 40.5, 2),
        ("Ethiopian Rift", 39.0, 8.5, 2), ("Kozushima (Japan)", 139.15, 34.2, 2), ("Mayor Island (NZ)", 176.25, -37.28, 2),
        ("Pachuca", -98.7, 20.1, 3), ("El Chayal", -90.4, 14.7, 3), ("Glass Buttes", -120.0, 43.55, 2),
        ("Obsidian Cliff (Yellowstone)", -110.7, 44.8, 2),
    ],
    "lapis lazuli": [("Badakhshan", 70.9, 36.1, 3)],
    "jade": [("Khotan (nephrite)", 79.9, 37.1, 3), ("Motagua (jadeite)", -89.5, 15.0, 3)],
    "amber": [("Baltic (Sambia)", 20.2, 54.9, 3)],
    "turquoise": [("Sinai", 33.4, 29.0, 2), ("Nishapur", 58.5, 36.3, 3), ("Cerrillos", -106.1, 35.45, 2)],
}

RESOURCE_IDS = {name: i for i, name in enumerate(RESOURCES)}

# --------------------------------------------------------------------------
# Holocene volcanoes that matter to people: (name, lon, lat)

VOLCANOES = [
    ("Vesuvius", 14.43, 40.82), ("Campi Flegrei", 14.14, 40.83), ("Etna", 15.0, 37.75), ("Stromboli", 15.21, 38.79),
    ("Thera (Santorini)", 25.4, 36.4), ("Hasan Dag", 34.17, 38.13), ("Nemrut Dag", 42.23, 38.65), ("Ararat", 44.3, 39.7),
    ("Elbrus", 42.45, 43.35), ("Damavand", 52.1, 35.95), ("Laacher See", 7.27, 50.41), ("Teide", -16.64, 28.27),
    ("Hekla", -19.7, 63.98), ("Laki", -18.2, 64.07), ("Katla", -19.1, 63.63), ("Erta Ale", 40.67, 13.6),
    ("Ol Doinyo Lengai", 35.9, -2.76), ("Nyiragongo", 29.25, -1.52), ("Mount Cameroon", 9.17, 4.2),
    ("Fuji", 138.73, 35.36), ("Aso", 131.1, 32.88), ("Kikai", 130.3, 30.8), ("Sakurajima", 130.66, 31.58),
    ("Unzen", 130.3, 32.76), ("Paektu (Changbaishan)", 128.06, 42.0), ("Kliuchevskoi", 160.64, 56.06),
    ("Pinatubo", 120.35, 15.13), ("Taal", 120.99, 14.0), ("Mayon", 123.69, 13.26), ("Krakatau", 105.42, -6.1),
    ("Merapi", 110.44, -7.54), ("Kelud", 112.31, -7.93), ("Tambora", 118.0, -8.25), ("Samalas (Rinjani)", 116.46, -8.41),
    ("Agung", 115.51, -8.34), ("Toba", 98.8, 2.7), ("Rabaul", 152.2, -4.27), ("Lamington", 148.15, -8.95),
    ("Kuwae", 168.54, -16.83), ("Taupo", 176.0, -38.8), ("Ruapehu", 175.57, -39.28), ("Tarawera", 176.5, -38.23),
    ("Kilauea", -155.29, 19.41), ("Novarupta", -155.16, 58.27), ("Aniakchak", -158.17, 56.88), ("Okmok", -168.13, 53.43),
    ("Mount St. Helens", -122.18, 46.2), ("Mazama (Crater Lake)", -122.1, 42.93), ("Popocatepetl", -98.62, 19.02),
    ("Xitle", -99.22, 19.25), ("El Chichon", -93.23, 17.36), ("Ilopango", -89.05, 13.67), ("Masaya", -86.16, 11.98),
    ("Mont Pelee", -61.17, 14.81), ("Soufriere Hills", -62.18, 16.72), ("Galeras", -77.37, 1.22),
    ("Cotopaxi", -78.44, -0.68), ("Tungurahua", -78.44, -1.47), ("Huaynaputina", -70.85, -16.61),
    ("Villarrica", -71.93, -39.42), ("Chaiten", -72.65, -42.83),
]

# --------------------------------------------------------------------------
# Wild ancestors of domesticated plants and animals, with rough native ranges.
# Each entry: (key, wild species, becomes, kind, boxes, envelope)
#   boxes: list of (lon_min, lon_max, lat_min, lat_max) roughly covering the
#          wild range in the early Holocene
#   envelope: climate/terrain limits applied inside the boxes, using the Early
#          Holocene snapshot: keys t (mean annual C, min..max), p (annual mm,
#          min..max), elev (mean m, min..max). Missing keys = no limit.
# Bit index = position in this list (max 64).

SPECIES = [
    # ---- plants
    ("wheat", "wild einkorn and emmer", "wheat", "plant", [(35, 48, 31, 39)], dict(t=(8, 22), p=(200, 1000))),
    ("barley", "wild barley", "barley", "plant", [(30, 70, 28, 40), (20, 25, 31, 33)], dict(t=(6, 24), p=(150, 1000))),
    ("legumes", "wild lentil, pea, chickpea, bitter vetch", "Near Eastern pulses", "plant",
     [(35, 46, 34, 39)], dict(t=(8, 20), p=(250, 900))),
    ("flax", "pale flax", "flax", "plant", [(30, 50, 30, 42)], dict(t=(6, 22), p=(250, 1000))),
    ("rice", "Oryza rufipogon", "Asian rice", "plant", [(108, 122, 22, 32), (80, 92, 20, 28)],
     dict(t=(14, 30), p=(1000, 4000))),
    ("millet", "wild foxtail and broomcorn millet", "millets", "plant", [(105, 120, 33, 42)],
     dict(t=(4, 16), p=(300, 900))),
    ("soybean", "wild soybean", "soybean", "plant", [(110, 130, 30, 45)], dict(t=(4, 18), p=(500, 1600))),
    ("maize", "Balsas teosinte", "maize", "plant", [(-103, -97, 17, 20)], dict(t=(18, 30), p=(500, 1600))),
    ("squash", "wild Cucurbita", "squash", "plant", [(-105, -90, 15, 22), (-82, -74, -12, 2), (-92, -80, 32, 40)],
     dict(t=(10, 30), p=(400, 2500))),
    ("beans", "wild common bean", "beans", "plant", [(-105, -90, 15, 22), (-80, -63, -20, 0)],
     dict(t=(10, 28), p=(500, 2000))),
    ("potato", "wild Solanum", "potato", "plant", [(-72, -66, -18, -13)], dict(elev=(2500, 4500))),
    ("quinoa", "wild Chenopodium", "quinoa", "plant", [(-72, -64, -22, -13)], dict(elev=(2500, 4500))),
    ("manioc", "wild Manihot", "manioc", "plant", [(-66, -56, -15, -8)], dict(t=(20, 30), p=(1200, 3000))),
    ("sorghum", "wild sorghum", "sorghum", "plant", [(20, 40, 8, 18)], dict(t=(20, 32), p=(300, 1200))),
    ("pearl millet", "wild Pennisetum", "pearl millet", "plant", [(-12, 10, 12, 20)], dict(t=(22, 32), p=(200, 800))),
    ("african rice", "Oryza barthii", "African rice", "plant", [(-6, 0, 13, 17)], dict(t=(22, 32), p=(300, 1500))),
    ("yams", "wild Dioscorea", "yams", "plant", [(-8, 10, 5, 10), (95, 110, 10, 22)], dict(t=(22, 30), p=(1000, 3000))),
    ("taro & banana", "wild taro and Musa", "taro and banana", "plant", [(140, 150, -8, -3)], dict(t=(20, 30))),
    ("sugarcane", "Saccharum robustum", "sugarcane", "plant", [(140, 152, -10, -2)], dict(t=(20, 30))),
    ("cotton", "wild Gossypium", "cotton", "plant", [(68, 78, 22, 30), (-82, -76, -10, -3), (-92, -87, 15, 21)],
     dict(t=(18, 32))),
    ("grape", "wild grapevine", "grape", "plant", [(38, 50, 38, 43), (20, 40, 36, 42)], dict(t=(8, 18), p=(300, 1200))),
    ("olive", "wild olive", "olive", "plant", [(-8, 40, 30, 42)], dict(t=(13, 20), p=(300, 900))),
    ("date palm", "wild date palm", "date palm", "plant", [(44, 60, 22, 32)], dict(t=(20, 32))),
    ("sunflower", "wild sunflower, sumpweed, goosefoot", "Eastern Agricultural Complex", "plant",
     [(-95, -82, 32, 42)], dict(t=(8, 20), p=(600, 1500))),
    # ---- animals
    ("aurochs", "aurochs", "taurine cattle", "animal", [(-10, 140, 25, 60), (-10, 40, 25, 37)],
     dict(t=(-5, 26), p=(250, 3000))),
    ("zebu", "Indian aurochs", "zebu cattle", "animal", [(65, 90, 8, 32)], dict(p=(200, 4000))),
    ("goat", "bezoar ibex", "goat", "animal", [(35, 60, 28, 40)], dict(t=(0, 24))),
    ("sheep", "Asiatic mouflon", "sheep", "animal", [(30, 60, 30, 42)], dict(t=(0, 22))),
    ("pig", "wild boar", "pig", "animal", [(-10, 145, 10, 60), (-10, 12, 28, 37)], dict(t=(-8, 30), p=(300, 4000))),
    ("dog", "grey wolf", "dog", "animal", [(-170, 180, 15, 75)], dict(p=(100, 5000))),
    ("horse", "wild horse", "horse", "animal", [(30, 90, 42, 55)], dict(t=(-6, 14), p=(150, 700))),
    ("bactrian camel", "wild Bactrian camel", "Bactrian camel", "animal", [(75, 110, 36, 48)], dict(p=(0, 400))),
    ("dromedary", "wild dromedary", "dromedary", "animal", [(35, 60, 13, 30)], dict(p=(0, 400))),
    ("llama & alpaca", "guanaco and vicuna", "llama and alpaca", "animal", [(-78, -64, -25, -8)],
     dict(elev=(2500, 5000))),
    ("donkey", "African wild ass", "donkey", "animal", [(28, 52, 5, 25)], dict(p=(50, 700))),
    ("water buffalo", "wild water buffalo", "water buffalo", "animal", [(75, 110, 5, 30)], dict(p=(800, 4000))),
    ("yak", "wild yak", "yak", "animal", [(78, 100, 28, 40)], dict(elev=(3500, 6000))),
    ("chicken", "red junglefowl", "chicken", "animal", [(78, 122, 5, 28)], dict(t=(18, 30), p=(1000, 4000))),
    ("turkey", "wild turkey", "turkey", "animal", [(-110, -70, 15, 45)], dict(t=(4, 26), p=(300, 2000))),
    ("guinea pig", "wild cavy", "guinea pig", "animal", [(-78, -63, -22, -5)], dict(elev=(1500, 4500))),
    ("reindeer", "reindeer", "reindeer", "animal", [(-170, 180, 55, 78)], dict(t=(-20, 0))),
    ("silkworm", "wild silk moth", "silkworm", "animal", [(100, 125, 25, 40)], dict(t=(8, 22), p=(600, 2000))),
    ("honeybee", "western honeybee", "honeybee", "animal", [(-18, 60, -35, 55)], dict(p=(200, 3000))),
    ("banteng & gaur", "banteng and gaur", "Bali cattle and mithun", "animal", [(90, 120, -9, 25)],
     dict(t=(18, 30), p=(1000, 4000))),
    ("muscovy duck", "wild muscovy duck", "muscovy duck", "animal", [(-90, -50, -30, 20)], dict(t=(18, 30))),
]

assert len(SPECIES) <= 64

# --------------------------------------------------------------------------
# Mountain passes and straits: (name, lon_a, lat_a, lon_b, lat_b), from one side
# to the other. The baker flags the grid edges along the crossing (or the cell,
# if both sides fall in one cell).

PASSES = [
    ("Khyber Pass", 71.6, 34.0, 69.2, 34.5), ("Bolan Pass", 67.6, 29.5, 67.0, 30.2),
    ("Brenner Pass", 11.4, 47.27, 11.35, 46.5), ("Great St Bernard", 7.07, 46.1, 7.32, 45.74),
    ("Mont Cenis", 6.4, 45.25, 7.05, 45.14), ("St Gotthard", 8.6, 46.9, 8.95, 46.2),
    ("Roncesvalles", -1.47, 43.48, -1.64, 42.82), ("Dariel Gorge", 44.68, 43.03, 44.79, 41.72),
    ("Cilician Gates", 34.65, 37.6, 34.9, 36.92), ("Zagros Gates", 45.9, 34.5, 47.1, 34.3),
    ("Irkeshtam / Alai", 73.9, 39.7, 75.9, 39.5), ("Khunjerab", 74.6, 36.3, 75.4, 36.95),
    ("Dzungarian Gate", 81.6, 45.6, 82.6, 45.05), ("Nathu La", 88.6, 27.33, 89.0, 27.6),
    ("South Pass", -110.0, 42.3, -107.0, 42.4), ("Cumberland Gap", -83.4, 36.4, -84.2, 36.9),
    ("Uspallata", -68.8, -32.9, -70.6, -32.8),
]

STRAITS = [
    ("Strait of Gibraltar", -5.6, 36.0, -5.6, 35.8), ("Bosporus", 29.0, 41.0, 29.1, 41.25),
    ("Dardanelles", 26.3, 40.1, 26.5, 40.3), ("Strait of Messina", 15.6, 38.25, 15.65, 38.1),
    ("Strait of Otranto", 18.5, 40.1, 19.4, 40.4), ("Sicilian Channel", 12.4, 37.7, 11.0, 36.85),
    ("Strait of Dover", 1.3, 51.1, 1.85, 50.95), ("Oresund", 12.6, 56.03, 12.7, 56.05),
    ("Kerch Strait", 36.5, 45.3, 36.6, 45.4), ("Bab-el-Mandeb", 43.4, 12.7, 43.3, 12.45),
    ("Strait of Hormuz", 56.3, 26.9, 56.3, 26.3), ("Palk Strait", 79.4, 9.15, 79.9, 9.0),
    ("Strait of Malacca", 101.8, 2.5, 101.0, 2.1), ("Sunda Strait", 105.9, -6.0, 105.6, -5.8),
    ("Torres Strait", 142.5, -10.7, 142.6, -9.4), ("Korea Strait", 129.0, 35.1, 130.4, 33.6),
    ("Bering Strait", -168.1, 65.6, -169.7, 66.08), ("Cook Strait", 174.8, -41.3, 174.3, -41.25),
]
