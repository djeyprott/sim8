#pragma once
// What people call a disease (design doc: "Epidemics"): an adjective and a noun, packed adj << 4 | noun.
#include <string>

namespace sim8 {

inline const char* const kDiseaseAdj[16] = {"red",    "spotted", "sweating", "coughing", "bloody",   "black",   "wasting", "burning",
                                            "yellow", "shaking", "grey",     "weeping",  "purple",   "swelling", "falling", "white"};
// 0-7: crowd diseases passed from person to person; 8-11: plagues carried by fleas and rats.
inline const char* const kDiseaseNoun[16] = {"pox",   "fever",  "flux",       "cough",    "sickness", "rash", "spots", "ague",
                                             "death", "plague", "pestilence", "swelling", "sickness", "sickness", "sickness", "sickness"};

inline std::string disease_name(unsigned packed) {
    return std::string("the ") + kDiseaseAdj[(packed >> 4) & 15] + " " + kDiseaseNoun[packed & 15];
}

}  // namespace sim8
