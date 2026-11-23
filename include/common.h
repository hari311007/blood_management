#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace lifeline {

enum class Group { O_NEG, O_POS, A_NEG, A_POS, B_NEG, B_POS, AB_NEG, AB_POS };
enum class Component { RBC, PLATELETS, PLASMA };
enum class Urgency { ROUTINE, URGENT, CRITICAL };
enum class Status { AVAILABLE, QUARANTINED };

constexpr int GROUP_COUNT = 8;
constexpr int COMPONENT_COUNT = 3;
// Rough population share per group (ASSUMPTION: replace with an Indian source and cite it)
constexpr double GROUP_WEIGHT[GROUP_COUNT] = {2, 37, 1.5, 21, 2, 31, 0.5, 5};

inline const char* groupName(Group g) {
    static const char* n[] = {"O-", "O+", "A-", "A+", "B-", "B+", "AB-", "AB+"};
    return n[static_cast<int>(g)];
}
inline const char* componentName(Component c) {
    static const char* n[] = {"RBC", "PLATELETS", "PLASMA"};
    return n[static_cast<int>(c)];
}
inline const char* urgencyName(Urgency u) {
    static const char* n[] = {"ROUTINE", "URGENT", "CRITICAL"};
    return n[static_cast<int>(u)];
}
inline const char* statusName(Status s) {
    static const char* n[] = {"AVAILABLE", "QUARANTINED"};
    return n[static_cast<int>(s)];
}

// Unit IV: generic function template used by all the parse functions
template <typename E, int N>
bool parseEnum(const std::string& s, const char* (*namer)(E), E& out) {
    for (int i = 0; i < N; ++i) {
        E e = static_cast<E>(i);
        if (s == namer(e)) { out = e; return true; }
    }
    return false;
}
inline bool parseGroup(std::string s, Group& out) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return parseEnum<Group, GROUP_COUNT>(s, groupName, out);
}
inline bool parseComponent(const std::string& s, Component& out) { return parseEnum<Component, COMPONENT_COUNT>(s, componentName, out); }
inline bool parseUrgency(const std::string& s, Urgency& out) { return parseEnum<Urgency, 3>(s, urgencyName, out); }
inline bool parseStatus(const std::string& s, Status& out) { return parseEnum<Status, 2>(s, statusName, out); }

// ABO/Rh helpers. bit0 = has A antigen, bit1 = has B antigen
inline int antigens(Group g) {
    switch (g) {
        case Group::A_NEG: case Group::A_POS: return 1;
        case Group::B_NEG: case Group::B_POS: return 2;
        case Group::AB_NEG: case Group::AB_POS: return 3;
        default: return 0;
    }
}
inline bool rhPositive(Group g) { return static_cast<int>(g) % 2 == 1; }

// All tunable numbers live here and are loaded from config/lifeline.cfg
struct Config {
    double wE = 0.35, wM = 0.25, wD = 0.15, wR = 0.25;
    double rbcMin = 2, rbcMax = 6, pltMin = 20, pltMax = 24, plasmaMin = -80, plasmaMax = -18;
    double maxDistanceKm = 30, agingPerDay = 0.5;
    double baseRoutine = 1, baseUrgent = 5, baseCritical = 20;
    double emergencyDistMult = 2.0, emergencyRarityMult = 0.2, transferKmPerDay = 50;
    int shelfRBC = 42, shelfPLT = 5, shelfPLASMA = 365, shelfApheresisExtra = 2;
    int lowCoverDays = 3, critCoverDays = 1, donorCooldownDays = 90;
    int seed = 42, benchmarkRuns = 30, benchmarkDays = 60;

    std::vector<std::pair<const char*, double*>> doubles() {
        return {{"wE", &wE}, {"wM", &wM}, {"wD", &wD}, {"wR", &wR},
                {"rbcMin", &rbcMin}, {"rbcMax", &rbcMax}, {"pltMin", &pltMin}, {"pltMax", &pltMax},
                {"plasmaMin", &plasmaMin}, {"plasmaMax", &plasmaMax},
                {"maxDistanceKm", &maxDistanceKm}, {"agingPerDay", &agingPerDay},
                {"baseRoutine", &baseRoutine}, {"baseUrgent", &baseUrgent}, {"baseCritical", &baseCritical},
                {"emergencyDistMult", &emergencyDistMult}, {"emergencyRarityMult", &emergencyRarityMult},
                {"transferKmPerDay", &transferKmPerDay}};
    }
    std::vector<std::pair<const char*, int*>> ints() {
        return {{"shelfRBC", &shelfRBC}, {"shelfPLT", &shelfPLT}, {"shelfPLASMA", &shelfPLASMA},
                {"shelfApheresisExtra", &shelfApheresisExtra}, {"lowCoverDays", &lowCoverDays},
                {"critCoverDays", &critCoverDays}, {"donorCooldownDays", &donorCooldownDays},
                {"seed", &seed}, {"benchmarkRuns", &benchmarkRuns}, {"benchmarkDays", &benchmarkDays}};
    }
};
inline Config cfg;

inline std::pair<double, double> tempRange(Component c) {
    switch (c) {
        case Component::RBC: return {cfg.rbcMin, cfg.rbcMax};
        case Component::PLATELETS: return {cfg.pltMin, cfg.pltMax};
        default: return {cfg.plasmaMin, cfg.plasmaMax};
    }
}

// Unit II: prefix and postfix ++ on SimClock
class SimClock {
    int day_;
public:
    explicit SimClock(int d = 0) : day_(d) {}
    int day() const { return day_; }
    void set(int d) { day_ = d; }
    SimClock& operator++() { ++day_; return *this; }
    SimClock operator++(int) { SimClock old(*this); ++day_; return old; }
};

inline double dist(double x1, double y1, double x2, double y2) { return std::sqrt((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2)); }

inline std::string fmt(double v, int prec = 1) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(prec) << v;
    return s.str();
}

// Reads the next non-empty, non-comment CSV row. Returns false at end of file.
inline bool readCsvRow(std::istream& is, std::vector<std::string>& f) {
    std::string line;
    while (std::getline(is, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        f.clear();
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        return true;
    }
    return false;
}

}  // namespace lifeline