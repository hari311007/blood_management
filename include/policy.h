#pragma once
#include "BloodUnit.h"
#include "Request.h"
#include "Templates.h"

namespace lifeline {

struct ScoreInput {
    const BloodUnit* unit;
    const Request* req;
    int today;
    double distanceKm;
    double cover;  // days of stock left for this unit's group, at the current usage rate
};

struct ScoreBreakdown {
    double E = 0, M = 0, P = 0, R = 0, total = 0;
};
inline std::ostream& operator<<(std::ostream& os, const ScoreBreakdown& s) {
    std::ostringstream t;
    t << "E=" << fmt(s.E, 2) << " M=" << fmt(s.M, 0) << " P=" << fmt(s.P, 2) << " R=" << fmt(s.R, 2) << " => " << fmt(s.total, 3);
    return os << t.str();
}

// Unit III: abstract strategy class. The allocator only talks to this interface (runtime polymorphism).
class ScoringPolicy {
public:
    virtual ~ScoringPolicy() {}
    virtual ScoreBreakdown score(const ScoreInput& in) const = 0;
    virtual std::string name() const = 0;
    virtual bool crossBank() const = 0;               // may it use stock from every bank?
    virtual bool autoTransfer() const { return false; }  // does it apply transfer suggestions?
};

// Baseline: oldest unit first, nearest bank only, no transfers
class FifoPolicy : public ScoringPolicy {
public:
    ScoreBreakdown score(const ScoreInput& in) const override {
        ScoreBreakdown s;
        s.total = -static_cast<double>(in.unit->daysLeft(in.today));
        return s;
    }
    std::string name() const override { return "FIFO (oldest first, own bank only)"; }
    bool crossBank() const override { return false; }
};

// Score = wE*E + wM*M + wD*P - wR*R. The flags let the ablation test switch each factor off.
class LifeLinePolicy : public ScoringPolicy {
    bool useE_, useM_, useD_, useR_;
    std::string label_;
public:
    LifeLinePolicy(bool e = true, bool m = true, bool d = true, bool r = true, const std::string& label = "LifeLine")
        : useE_(e), useM_(m), useD_(d), useR_(r), label_(label) {}
    std::string name() const override { return label_; }
    bool crossBank() const override { return true; }
    bool autoTransfer() const override { return true; }

    ScoreBreakdown score(const ScoreInput& in) const override {
        const BloodUnit& u = *in.unit;
        const Request& r = *in.req;
        ScoreBreakdown s;
        s.E = clampTo(1.0 - static_cast<double>(u.daysLeft(in.today)) / u.shelfLifeDays(), 0.0, 1.0);  // near expiry -> 1
        s.M = (u.group() == r.group()) ? 1.0 : 0.0;                                                    // exact match
        s.P = clampTo(1.0 - in.distanceKm / cfg.maxDistanceKm, 0.0, 1.0);                              // closeness
        s.R = 1.0 / (1.0 + in.cover);                                                                  // dynamic rarity
        double wd = cfg.wD, wr = cfg.wR;
        if (r.urgency() == Urgency::CRITICAL) { wd *= cfg.emergencyDistMult; wr *= cfg.emergencyRarityMult; }
        s.total = (useE_ ? cfg.wE * s.E : 0.0) + (useM_ ? cfg.wM * s.M : 0.0) +
                  (useD_ ? wd * s.P : 0.0) - (useR_ ? wr * s.R : 0.0);
        return s;
    }
};

}  // namespace lifeline