#pragma once
#include "Common.h"
#include "Exceptions.h"

namespace lifeline {

class Request {
    int id_, hospitalId_;
    Group group_;
    Component comp_;
    int units_;
    Urgency urgency_;
    int createdDay_;
    static inline int nextId_ = 1;

public:
    Request(int hospitalId, Group g, Component c, int units, Urgency u, int createdDay)
        : id_(nextId_++), hospitalId_(hospitalId), group_(g), comp_(c), units_(units), urgency_(u), createdDay_(createdDay) {}
    Request(int id, int hospitalId, Group g, Component c, int units, Urgency u, int createdDay)
        : id_(id), hospitalId_(hospitalId), group_(g), comp_(c), units_(units), urgency_(u), createdDay_(createdDay) {
        if (id >= nextId_) nextId_ = id + 1;
    }

    int id() const { return id_; }
    int hospitalId() const { return hospitalId_; }
    Group group() const { return group_; }
    Component component() const { return comp_; }
    int units() const { return units_; }
    Urgency urgency() const { return urgency_; }
    int createdDay() const { return createdDay_; }

    // Unit I: "this" chaining, e.g. req.setUnits(2).setUrgency(Urgency::URGENT)
    Request& setUnits(int n) {
        if (n < 1) throw InvalidInputException("units must be at least 1");
        this->units_ = n;
        return *this;
    }
    Request& setUrgency(Urgency u) { this->urgency_ = u; return *this; }
    Request& setGroup(Group g) { this->group_ = g; return *this; }
    Request& setComponent(Component c) { this->comp_ = c; return *this; }

    double basePriority() const {
        switch (urgency_) {
            case Urgency::ROUTINE: return cfg.baseRoutine;
            case Urgency::URGENT: return cfg.baseUrgent;
            default: return cfg.baseCritical;
        }
    }
    // priority = base(urgency) + aging * waitDays
    double priority(int today) const { return basePriority() + cfg.agingPerDay * (today - createdDay_); }

    // Unit II: operator< means "lower priority than". The 'today' term cancels out when two
    // requests are compared, so the order never depends on the current day.
    bool operator<(const Request& o) const {
        double a = basePriority() - cfg.agingPerDay * createdDay_;
        double b = o.basePriority() - cfg.agingPerDay * o.createdDay_;
        if (a != b) return a < b;
        return id_ > o.id_;  // older request first on a tie
    }
    bool operator==(const Request& o) const { return id_ == o.id_; }

    friend std::ostream& operator<<(std::ostream& os, const Request& r) {
        os << '#' << r.id_ << ' ' << groupName(r.group_) << ' ' << componentName(r.comp_) << " x" << r.units_
           << ' ' << urgencyName(r.urgency_) << " (raised day " << r.createdDay_ << ')';
        return os;
    }
};

}  // namespace lifeline