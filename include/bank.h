#pragma once
#include <vector>
#include "BloodUnit.h"
#include "Exceptions.h"
#include "Logger.h"

namespace lifeline {

class Bank {
protected:
    int id_;
    std::string name_;
    double x_, y_;
    std::vector<BloodUnit*> units_;  // owned: allocated with new, freed in the destructor
    virtual void onEvent(const std::string&) const {}  // hook that LoggedBank overrides

public:
    Bank(int id, const std::string& name, double x, double y) : id_(id), name_(name), x_(x), y_(y) {}
    Bank(const Bank&) = delete;             // Unit II: the bank owns raw pointers, so copying is blocked
    Bank& operator=(const Bank&) = delete;
    virtual ~Bank() { for (BloodUnit* u : units_) delete u; }

    int id() const { return id_; }
    const std::string& name() const { return name_; }
    double x() const { return x_; }
    double y() const { return y_; }
    double distanceTo(double px, double py) const { return dist(x_, y_, px, py); }
    const std::vector<BloodUnit*>& units() const { return units_; }

    Bank& operator+=(BloodUnit* u) {  // Unit II: += adds a unit
        u->setBank(id_);
        units_.push_back(u);
        onEvent("stored " + describe(*u));
        return *this;
    }
    bool operator==(const Bank& o) const { return id_ == o.id_; }

    BloodUnit* detach(int unitId) {  // gives up ownership; the caller must delete or re-add it
        for (auto it = units_.begin(); it != units_.end(); ++it)
            if ((*it)->id() == unitId) { BloodUnit* u = *it; units_.erase(it); return u; }
        throw LifeLineException("unit #" + std::to_string(unitId) + " not found in " + name_);
    }

    int removeExpired(int today) {
        int n = 0;
        for (auto it = units_.begin(); it != units_.end();) {
            if ((*it)->expired(today)) {
                onEvent("EXPIRED, removed " + describe(**it));
                delete *it;
                it = units_.erase(it);
                ++n;
            } else ++it;
        }
        return n;
    }

    // Cold-chain USP: a fridge breach blocks every available unit of that component
    int quarantine(Component c) {
        int n = 0;
        for (BloodUnit* u : units_)
            if (u->component() == c && u->status() == Status::AVAILABLE) { u->setStatus(Status::QUARANTINED); ++n; }
        if (n) onEvent("QUARANTINE " + std::string(componentName(c)) + ": " + std::to_string(n) + " unit(s) blocked");
        return n;
    }
    int quarantinedCount(Component c) const {
        int n = 0;
        for (const BloodUnit* u : units_) if (u->component() == c && u->status() == Status::QUARANTINED) ++n;
        return n;
    }
    int releaseQuarantine(Component c) {
        int n = 0;
        for (BloodUnit* u : units_)
            if (u->component() == c && u->status() == Status::QUARANTINED) { u->setStatus(Status::AVAILABLE); ++n; }
        if (n) onEvent("RELEASED " + std::to_string(n) + " " + componentName(c) + " unit(s) from quarantine");
        return n;
    }
    int discardQuarantine(Component c) {
        int n = 0;
        for (auto it = units_.begin(); it != units_.end();) {
            if ((*it)->component() == c && (*it)->status() == Status::QUARANTINED) { delete *it; it = units_.erase(it); ++n; }
            else ++it;
        }
        if (n) onEvent("DISCARDED " + std::to_string(n) + " " + componentName(c) + " unit(s): cold-chain loss");
        return n;
    }

    int count(Group g, Component c) const {  // available units only
        int n = 0;
        for (const BloodUnit* u : units_)
            if (u->status() == Status::AVAILABLE && u->group() == g && u->component() == c) ++n;
        return n;
    }

    // Unit II: overloaded findCompatible
    std::vector<BloodUnit*> findCompatible(Group recipient, Component c, int today) const {
        return findCompatible(recipient, c, today, 1);
    }
    std::vector<BloodUnit*> findCompatible(Group recipient, Component c, int today, int minDaysLeft) const {
        std::vector<BloodUnit*> out;
        for (BloodUnit* u : units_)
            if (u->status() == Status::AVAILABLE && u->component() == c &&
                u->daysLeft(today) >= minDaysLeft && u->isCompatibleWith(recipient))
                out.push_back(u);
        return out;
    }

    friend std::ostream& operator<<(std::ostream& os, const Bank& b) {
        os << b.name_ << " at (" << b.x_ << ", " << b.y_ << "), " << b.units_.size() << " unit(s)";
        return os;
    }
};

// Unit III: multiple inheritance (Bank + Loggable). Every bank event goes to the audit log.
class LoggedBank : public Bank, public Loggable {
protected:
    void onEvent(const std::string& m) const override { logEvent("[" + name_ + "] " + m); }
public:
    LoggedBank(int id, const std::string& name, double x, double y) : Bank(id, name, x, y) {}
};

}  // namespace lifeline