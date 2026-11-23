#pragma once
#include "Common.h"
#include "Exceptions.h"
#include "Logger.h"

namespace lifeline {

// Unit III: abstract base class with pure virtual functions
class BloodUnit {
protected:
    int id_;
    Group group_;
    int collectedDay_;
    int bankId_;
    Status status_;
    static inline int nextId_ = 1;  // Unit I: static unit-ID counter

public:
    // Unit I: overloaded constructors
    BloodUnit(Group g, int collectedDay, int bankId)
        : id_(nextId_++), group_(g), collectedDay_(collectedDay), bankId_(bankId), status_(Status::AVAILABLE) {}
    BloodUnit(int id, Group g, int collectedDay, int bankId, Status s)
        : id_(id), group_(g), collectedDay_(collectedDay), bankId_(bankId), status_(s) {
        if (id >= nextId_) nextId_ = id + 1;
    }
    virtual ~BloodUnit() {}  // virtual destructor

    virtual Component component() const = 0;
    virtual std::string typeCode() const = 0;
    virtual std::string typeName() const = 0;
    virtual int shelfLifeDays() const = 0;
    virtual double minTemp() const = 0;
    virtual double maxTemp() const = 0;
    virtual bool isCompatibleWith(Group recipient) const = 0;

    // inline const getters
    int id() const { return id_; }
    Group group() const { return group_; }
    int collectedDay() const { return collectedDay_; }
    int bankId() const { return bankId_; }
    Status status() const { return status_; }
    void setStatus(Status s) { status_ = s; }
    void setBank(int b) { bankId_ = b; }
    int daysLeft(int today) const { return collectedDay_ + shelfLifeDays() - today; }
    bool expired(int today) const { return daysLeft(today) <= 0; }
    bool tempOk(double t) const { return t >= minTemp() && t <= maxTemp(); }

    static void resetCounter() { nextId_ = 1; }

    bool operator==(const BloodUnit& o) const { return id_ == o.id_; }  // Unit II
    friend std::ostream& operator<<(std::ostream& os, const BloodUnit& u) {  // Unit II
        os << '#' << std::setw(3) << u.id_ << "  " << std::setw(3) << groupName(u.group_) << "  "
           << std::setw(3) << u.typeCode() << "  exp day " << std::setw(4) << (u.collectedDay_ + u.shelfLifeDays())
           << "  " << statusName(u.status_);
        return os;
    }
    friend class Logger;  // Unit I: friend class
};

// Unit III: hierarchical inheritance (RBC, Platelets, Plasma all derive from BloodUnit)
class RBC : public BloodUnit {
public:
    RBC(Group g, int c, int b) : BloodUnit(g, c, b) {}
    RBC(int id, Group g, int c, int b, Status s) : BloodUnit(id, g, c, b, s) {}
    Component component() const override { return Component::RBC; }
    std::string typeCode() const override { return "RBC"; }
    std::string typeName() const override { return "Red Cells"; }
    int shelfLifeDays() const override { return cfg.shelfRBC; }
    double minTemp() const override { return cfg.rbcMin; }
    double maxTemp() const override { return cfg.rbcMax; }
    bool isCompatibleWith(Group r) const override {  // standard ABO + Rh rule
        return (antigens(group_) & ~antigens(r)) == 0 && (!rhPositive(group_) || rhPositive(r));
    }
};

class Platelets : public BloodUnit {
public:
    Platelets(Group g, int c, int b) : BloodUnit(g, c, b) {}
    Platelets(int id, Group g, int c, int b, Status s) : BloodUnit(id, g, c, b, s) {}
    Component component() const override { return Component::PLATELETS; }
    std::string typeCode() const override { return "PLT"; }
    std::string typeName() const override { return "Platelets"; }
    int shelfLifeDays() const override { return cfg.shelfPLT; }
    double minTemp() const override { return cfg.pltMin; }
    double maxTemp() const override { return cfg.pltMax; }
    // Same ABO preferred, others allowed as a fallback. The M score decides which one is used.
    bool isCompatibleWith(Group) const override { return true; }
};

// Unit III: multilevel inheritance (BloodUnit -> Platelets -> ApheresisPLT)
class ApheresisPLT : public Platelets {
public:
    ApheresisPLT(Group g, int c, int b) : Platelets(g, c, b) {}
    ApheresisPLT(int id, Group g, int c, int b, Status s) : Platelets(id, g, c, b, s) {}
    std::string typeCode() const override { return "APH"; }
    std::string typeName() const override { return "Apheresis Platelets"; }
    int shelfLifeDays() const override { return Platelets::shelfLifeDays() + cfg.shelfApheresisExtra; }
};

class Plasma : public BloodUnit {
public:
    Plasma(Group g, int c, int b) : BloodUnit(g, c, b) {}
    Plasma(int id, Group g, int c, int b, Status s) : BloodUnit(id, g, c, b, s) {}
    Component component() const override { return Component::PLASMA; }
    std::string typeCode() const override { return "PLA"; }
    std::string typeName() const override { return "Plasma"; }
    int shelfLifeDays() const override { return cfg.shelfPLASMA; }
    double minTemp() const override { return cfg.plasmaMin; }
    double maxTemp() const override { return cfg.plasmaMax; }
    bool isCompatibleWith(Group r) const override {  // reversed ABO rule: AB plasma is universal
        return (antigens(r) & ~antigens(group_)) == 0;
    }
};

// Unit II: overloaded factory functions
inline BloodUnit* makeUnit(const std::string& code, Group g, int collected, int bank) {
    if (code == "RBC") return new RBC(g, collected, bank);
    if (code == "PLT") return new Platelets(g, collected, bank);
    if (code == "APH") return new ApheresisPLT(g, collected, bank);
    if (code == "PLA") return new Plasma(g, collected, bank);
    throw InvalidInputException("unknown unit type " + code);
}
inline BloodUnit* makeUnit(int id, const std::string& code, Group g, int collected, int bank, Status s) {
    if (code == "RBC") return new RBC(id, g, collected, bank, s);
    if (code == "PLT") return new Platelets(id, g, collected, bank, s);
    if (code == "APH") return new ApheresisPLT(id, g, collected, bank, s);
    if (code == "PLA") return new Plasma(id, g, collected, bank, s);
    throw InvalidInputException("unknown unit type " + code);
}

inline std::string describe(const BloodUnit& u) {
    std::ostringstream s;
    s << u;
    return s.str();
}

// Friend function body: reads protected members directly
inline void Logger::logUnit(const BloodUnit& u, const std::string& action) {
    std::ostringstream s;
    s << action << " | unit #" << u.id_ << " " << groupName(u.group_) << " " << u.typeCode()
      << " collected day " << u.collectedDay_ << " bank " << u.bankId_;
    log(s.str());
}

}  // namespace lifeline