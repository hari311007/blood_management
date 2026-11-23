#pragma once
#include <map>
#include "Bank.h"
#include "moniter.h"
#include "People.h"
#include "Policy.h"

namespace lifeline {

struct Allocation {
    int unitId, bankId;
    std::string bankName;
    Group group;
    Component comp;
    std::string typeCode;
    double km;
    int daysLeft;
    ScoreBreakdown score;
};
inline std::ostream& operator<<(std::ostream& os, const Allocation& a) {
    return os << "unit #" << a.unitId << " " << groupName(a.group) << " " << a.typeCode << " from " << a.bankName
              << " (" << fmt(a.km) << " km, " << a.daysLeft << " d left) | " << a.score;
}

class Allocator {
    static Bank* nearestBank(const std::vector<Bank*>& banks, const Hospital& h) {
        Bank* best = nullptr;
        double bestKm = 1e18;
        for (Bank* b : banks) {
            double km = b->distanceTo(h.x(), h.y());
            if (km < bestKm) { bestKm = km; best = b; }
        }
        if (!best) throw NoCompatibleUnitException("no blood banks registered");
        return best;
    }
public:
    // Picks and removes the best units. Returns fewer than requested if stock runs out.
    // Throws NoCompatibleUnitException when nothing usable exists.
    std::vector<Allocation> allocate(const Request& r, const Hospital& h, const ScoringPolicy& policy,
                                     std::vector<Bank*>& banks, const Forecaster& fc, int today) {
        std::vector<Bank*> pool;
        if (policy.crossBank()) pool = banks; else pool.push_back(nearestBank(banks, h));

        struct Cand { BloodUnit* unit; Bank* bank; double km; ScoreBreakdown score; };
        std::vector<Cand> cands;
        std::map<int, double> coverCache;  // dynamic rarity: recomputed from live stock on every request
        for (Bank* b : pool) {
            double km = b->distanceTo(h.x(), h.y());
            for (BloodUnit* u : b->findCompatible(r.group(), r.component(), today)) {
                int gi = static_cast<int>(u->group());
                auto it = coverCache.find(gi);
                if (it == coverCache.end()) {
                    int stock = 0;
                    for (Bank* x : banks) stock += x->count(u->group(), r.component());
                    it = coverCache.emplace(gi, fc.cover(stock, u->group(), r.component())).first;
                }
                ScoreInput in{u, &r, today, km, it->second};
                cands.push_back({u, b, km, policy.score(in)});
            }
        }
        if (cands.empty())
            throw NoCompatibleUnitException(std::string(groupName(r.group())) + " " + componentName(r.component()) + " for " + h.name());

        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
            if (a.score.total != b.score.total) return a.score.total > b.score.total;
            return a.unit->id() < b.unit->id();
        });

        std::vector<Allocation> out;
        size_t n = std::min(cands.size(), static_cast<size_t>(r.units()));
        for (size_t i = 0; i < n; ++i) {
            Cand& c = cands[i];
            Allocation a{c.unit->id(), c.bank->id(), c.bank->name(), c.unit->group(), c.unit->component(),
                         c.unit->typeCode(), c.km, c.unit->daysLeft(today), c.score};
            delete c.bank->detach(c.unit->id());  // issued: removed from the bank and freed
            out.push_back(a);
        }
        return out;
    }
};

}  // namespace lifeline