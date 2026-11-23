#pragma once
#include "Common.h"
#include "Templates.h"

namespace lifeline {

class Hospital {
    int id_;
    std::string name_;
    double x_, y_;
public:
    Hospital(int id, const std::string& name, double x, double y) : id_(id), name_(name), x_(x), y_(y) {}
    int id() const { return id_; }
    const std::string& name() const { return name_; }
    double x() const { return x_; }
    double y() const { return y_; }
};

class Donor {
    int id_;
    std::string name_;
    Group group_;
    int lastDonation_;  // -9999 means never donated
public:
    Donor(int id, const std::string& name, Group g, int last = -9999)
        : id_(id), name_(name), group_(g), lastDonation_(last) {}
    int id() const { return id_; }
    const std::string& name() const { return name_; }
    Group group() const { return group_; }
    int lastDonation() const { return lastDonation_; }
    bool eligible(int today) const { return today - lastDonation_ >= cfg.donorCooldownDays; }
    int daysUntilEligible(int today) const { return maxOf(0, cfg.donorCooldownDays - (today - lastDonation_)); }
    void donated(int today) { lastDonation_ = today; }
};

}  // namespace lifeline