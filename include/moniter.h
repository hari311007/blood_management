#pragma once
#include <map>
#include "Bank.h"
#include "Templates.h"

namespace lifeline {

// Simulated fridge thermometers. Default reading = middle of the safe range.
class SensorFeed {
    std::map<std::pair<int, int>, double> temps_;
public:
    double read(int bankId, Component c) const {
        auto it = temps_.find({bankId, static_cast<int>(c)});
        if (it != temps_.end()) return it->second;
        auto r = tempRange(c);
        return (r.first + r.second) / 2.0;
    }
    void set(int bankId, Component c, double t) { temps_[{bankId, static_cast<int>(c)}] = t; }
    void reset(int bankId, Component c) { temps_.erase({bankId, static_cast<int>(c)}); }
};

struct Alert { Group group; Component comp; int stock; double cover; bool critical; };

// Learns daily usage of each (component, group) over a 7-day moving window.
class Forecaster {
    std::map<int, MovingWindow<>> windows_;  // MovingWindow<double, 7> via default template arguments
    std::map<int, double> today_;
    static int key(Group g, Component c) { return static_cast<int>(c) * GROUP_COUNT + static_cast<int>(g); }
public:
    static double coverOf(int stock, double perDay) { return perDay < 0.005 ? 999.0 : stock / perDay; }

    void recordUse(Group g, Component c, int n) { today_[key(g, c)] += n; }
    void seed(Group g, Component c, double perDay) {
        for (int i = 0; i < MovingWindow<>::capacity(); ++i) windows_[key(g, c)].add(perDay);
    }
    void endDay() {  // push today's usage into the windows
        for (int k = 0; k < COMPONENT_COUNT * GROUP_COUNT; ++k) {
            auto it = today_.find(k);
            windows_[k].add(it == today_.end() ? 0.0 : it->second);
        }
        today_.clear();
    }
    double avgUse(Group g, Component c) const {
        auto it = windows_.find(key(g, c));
        return it == windows_.end() ? 0.0 : it->second.average();
    }
    double cover(int stock, Group g, Component c) const { return coverOf(stock, avgUse(g, c)); }

    std::vector<Alert> alerts(const std::vector<Bank*>& banks) const {
        std::vector<Alert> out;
        for (int ci = 0; ci < COMPONENT_COUNT; ++ci)
            for (int gi = 0; gi < GROUP_COUNT; ++gi) {
                Component c = static_cast<Component>(ci);
                Group g = static_cast<Group>(gi);
                if (avgUse(g, c) < 0.01) continue;
                int stock = 0;
                for (const Bank* b : banks) stock += b->count(g, c);
                double cov = cover(stock, g, c);
                if (cov < cfg.lowCoverDays) out.push_back({g, c, stock, cov, cov < cfg.critCoverDays});
            }
        return out;
    }
};

struct Suggestion { int unitId; int fromBank; int toBank; Group group; Component comp; double km; int daysLeftAfter; };

// Finds units that will probably expire unused and a nearby bank that is running low on that type.
class TransferAdvisor {
public:
    std::vector<Suggestion> suggest(const std::vector<Bank*>& banks, const Forecaster& fc, int today) const {
        std::vector<Suggestion> out;
        if (banks.size() < 2) return out;
        const double n = static_cast<double>(banks.size());
        for (Bank* from : banks)
            for (int ci = 0; ci < COMPONENT_COUNT; ++ci)
                for (int gi = 0; gi < GROUP_COUNT; ++gi) {
                    Component c = static_cast<Component>(ci);
                    Group g = static_cast<Group>(gi);
                    double share = fc.avgUse(g, c) / n;  // ASSUMPTION: demand is split evenly across banks
                    if (share <= 0.0) continue;
                    std::vector<BloodUnit*> list;
                    for (BloodUnit* u : from->units())
                        if (u->status() == Status::AVAILABLE && u->component() == c && u->group() == g && u->daysLeft(today) > 0)
                            list.push_back(u);
                    std::sort(list.begin(), list.end(), [&](BloodUnit* a, BloodUnit* b) { return a->daysLeft(today) < b->daysLeft(today); });
                    for (size_t i = 0; i < list.size(); ++i) {
                        BloodUnit* u = list[i];
                        // the unit at position i is used in time only if i < avgUse * daysLeft
                        if (static_cast<double>(i) < share * u->daysLeft(today)) continue;
                        Bank* best = nullptr;
                        double bestKm = 1e18;
                        for (Bank* to : banks) {
                            if (to == from) continue;
                            if (Forecaster::coverOf(to->count(g, c), share) >= cfg.lowCoverDays) continue;
                            double km = dist(from->x(), from->y(), to->x(), to->y());
                            int travel = static_cast<int>(std::ceil(km / cfg.transferKmPerDay));
                            if (u->daysLeft(today) - travel < 1) continue;  // would expire on the way
                            if (km < bestKm) { bestKm = km; best = to; }
                        }
                        if (best) {
                            int after = u->daysLeft(today) - static_cast<int>(std::ceil(bestKm / cfg.transferKmPerDay));
                            out.push_back({u->id(), from->id(), best->id(), g, c, bestKm, after});
                        }
                    }
                }
        return out;
    }
};

}  // namespace lifeline