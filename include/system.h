#pragma once
#include <random>
#include "Allocator.h"
#include "Bank.h"
#include "moniter.h"
#include "People.h"
#include "Policy.h"
#include "Request.h"
#include "Storage.h"
#include "Templates.h"

namespace lifeline {

struct Stats {
    int collected = 0, expired = 0, coldLoss = 0, unitsRequested = 0, unitsIssued = 0;
    int critRequested = 0, critIssued = 0, rareStockoutDays = 0;
    double critKmSum = 0;
    double pct(int a, int b) const { return b > 0 ? 100.0 * a / b : 0.0; }
    double wastagePct() const { return pct(expired + coldLoss, collected); }
    double fulfilPct() const { return pct(unitsIssued, unitsRequested); }
    double emergencyFulfilPct() const { return pct(critIssued, critRequested); }
    double avgEmergencyKm() const { return critIssued > 0 ? critKmSum / critIssued : 0.0; }
};

struct TickReport {
    int day = 0, expired = 0, transfersApplied = 0;
    std::vector<std::string> breaches;
    std::vector<Alert> alerts;
    std::vector<Suggestion> suggestions;
};

// Service layer: the UI and the Benchmark only talk to this class.
class System {
    bool persist_;  // false for benchmark runs: nothing is written to disk
    SimClock clock_;
    std::vector<Bank*> banks_;
    std::vector<Hospital> hospitals_;
    std::vector<Donor> donors_;
    PriorityQueue<Request> pending_;
    Forecaster fc_;
    SensorFeed sensors_;
    Allocator alloc_;
    TransferAdvisor advisor_;
    Stats stats_;

    void clearAll() {
        for (Bank* b : banks_) delete b;
        banks_.clear(); hospitals_.clear(); donors_.clear(); pending_.clear();
        fc_ = Forecaster(); sensors_ = SensorFeed(); stats_ = Stats();
    }
    void seedUsage() {  // ASSUMPTION: starting demand per day. Replace with real figures later.
        for (int ci = 0; ci < COMPONENT_COUNT; ++ci)
            for (int gi = 0; gi < GROUP_COUNT; ++gi) {
                Component c = static_cast<Component>(ci);
                Group g = static_cast<Group>(gi);
                double k = (c == Component::RBC) ? 0.06 : (c == Component::PLATELETS ? 0.03 : 0.04);
                double perDay = k * GROUP_WEIGHT[gi];
                if (c == Component::RBC && g == Group::O_NEG) perDay = 0.5;  // emergencies lean on O-
                fc_.seed(g, c, perDay);
            }
    }
    void addRaw(int bankId, const std::string& code, Group g, int daysAgo) {
        *bank(bankId) += makeUnit(code, g, clock_.day() - daysAgo, bankId);
        ++stats_.collected;
    }
    int nextBankId() const { int m = 0; for (const Bank* b : banks_) m = maxOf(m, b->id()); return m + 1; }
    int nextHospitalId() const { int m = 0; for (const Hospital& h : hospitals_) m = maxOf(m, h.id()); return m + 1; }
    int nextDonorId() const { int m = 0; for (const Donor& d : donors_) m = maxOf(m, d.id()); return m + 1; }

public:
    explicit System(bool persist = true) : persist_(persist) {}
    System(const System&) = delete;
    System& operator=(const System&) = delete;
    ~System() { for (Bank* b : banks_) delete b; }

    // ---------- read access ----------
    int day() const { return clock_.day(); }
    const std::vector<Bank*>& banks() const { return banks_; }
    const std::vector<Hospital>& hospitals() const { return hospitals_; }
    const std::vector<Donor>& donors() const { return donors_; }
    const Forecaster& fc() const { return fc_; }
    const Stats& stats() const { return stats_; }
    size_t pendingCount() const { return pending_.size(); }
    std::vector<Request> pendingSorted() const { return pending_.sorted(); }
    Bank* bank(int id) const { for (Bank* b : banks_) if (b->id() == id) return b; return nullptr; }
    const Hospital* hospital(int id) const { for (const Hospital& h : hospitals_) if (h.id() == id) return &h; return nullptr; }
    Donor* donor(int id) { for (Donor& d : donors_) if (d.id() == id) return &d; return nullptr; }
    int networkStock(Group g, Component c) const { int n = 0; for (const Bank* b : banks_) n += b->count(g, c); return n; }
    std::vector<Alert> alerts() const { return fc_.alerts(banks_); }
    std::vector<Suggestion> suggestions() const { return advisor_.suggest(banks_, fc_, clock_.day()); }

    // ---------- registration ----------
    int registerBank(const std::string& name, double x, double y) {
        int id = nextBankId();
        banks_.push_back(new LoggedBank(id, name, x, y));
        Logger::log("REGISTER bank " + name); save();
        return id;
    }
    int registerHospital(const std::string& name, double x, double y) {
        int id = nextHospitalId();
        hospitals_.emplace_back(id, name, x, y);
        Logger::log("REGISTER hospital " + name); save();
        return id;
    }
    int registerDonor(const std::string& name, Group g) {
        int id = nextDonorId();
        donors_.emplace_back(id, name, g);
        Logger::log("REGISTER donor " + name + " " + groupName(g)); save();
        return id;
    }

    // ---------- stock ----------
    void addStock(int bankId, const std::string& code, Group g, int daysAgo = 0) {
        Bank* b = bank(bankId);
        if (!b) throw InvalidInputException("no bank with id " + std::to_string(bankId));
        BloodUnit* u = makeUnit(code, g, clock_.day() - daysAgo, bankId);
        if (u->expired(clock_.day())) { delete u; throw ExpiredUnitException("that unit is already past its shelf life"); }
        *b += u;
        ++stats_.collected;
        Logger::logUnit(*u, "STOCK-IN");
        save();
    }
    // type 1 = whole blood (RBC + plasma), type 2 = apheresis platelets
    int donate(int donorId, int bankId, int type) {
        try {
            Donor* d = donor(donorId);
            if (!d) throw InvalidInputException("no donor with id " + std::to_string(donorId));
            if (!d->eligible(clock_.day()))
                throw DonorNotEligibleException(d->name() + " can donate again in " + std::to_string(d->daysUntilEligible(clock_.day())) + " day(s)");
            int n = 0;
            if (type == 1) { addStock(bankId, "RBC", d->group()); addStock(bankId, "PLA", d->group()); n = 2; }
            else { addStock(bankId, "APH", d->group()); n = 1; }
            d->donated(clock_.day());
            Logger::log("DONATION by " + d->name() + ": " + std::to_string(n) + " unit(s)");
            save();
            return n;
        } catch (const LifeLineException& e) {
            Logger::log(std::string("donate failed: ") + e.what());
            throw;  // Unit V: rethrow after logging, so the UI can show the message
        }
    }

    // ---------- requests ----------
    int raiseRequest(int hospitalId, Group g, Component c, int units, Urgency u) {
        try {
            if (!hospital(hospitalId)) throw InvalidInputException("no hospital with id " + std::to_string(hospitalId));
            if (units < 1 || units > 20) throw InvalidInputException("units must be between 1 and 20");
            Request r(hospitalId, g, c, units, u, clock_.day());
            pending_.push(r);
            stats_.unitsRequested += units;
            if (u == Urgency::CRITICAL) stats_.critRequested += units;
            std::ostringstream s; s << "REQUEST raised " << r;
            Logger::log(s.str());
            save();
            return r.id();
        } catch (const LifeLineException& e) {
            Logger::log(std::string("raiseRequest failed: ") + e.what());
            throw;
        }
    }

    // Serves requests in priority order. Returns printable lines (with score breakdowns).
    std::vector<std::string> processRequests(const ScoringPolicy& policy) {
        std::vector<std::string> lines;
        std::vector<Request> deferred;
        while (!pending_.empty()) {
            Request r = pending_.pop();
            const Hospital* h = hospital(r.hospitalId());
            if (!h) { lines.push_back("Request #" + std::to_string(r.id()) + ": hospital no longer exists, dropped\n"); continue; }
            std::ostringstream ss;
            ss << "Request " << r << " for " << h->name() << ", priority " << fmt(r.priority(clock_.day())) << "\n";
            try {
                std::vector<Allocation> got = alloc_.allocate(r, *h, policy, banks_, fc_, clock_.day());
                for (const Allocation& a : got) {
                    ss << "    ISSUED " << a << "\n";
                    Logger::log("ISSUED to " + h->name() + " (req #" + std::to_string(r.id()) + "): " + describeAlloc(a));
                    fc_.recordUse(a.group, a.comp, 1);
                    ++stats_.unitsIssued;
                    if (r.urgency() == Urgency::CRITICAL) { ++stats_.critIssued; stats_.critKmSum += a.km; }
                }
                int remaining = r.units() - static_cast<int>(got.size());
                if (remaining > 0) {
                    ss << "    partial: " << remaining << " unit(s) still pending\n";
                    deferred.push_back(r.setUnits(remaining));  // chained setter returns Request&
                }
            } catch (const NoCompatibleUnitException& e) {
                ss << "    SHORTAGE: " << e.what() << "\n";
                Logger::log(std::string("SHORTAGE for req #") + std::to_string(r.id()) + ": " + e.what());
                deferred.push_back(r);  // stays in the queue and gains priority as it ages
            }
            lines.push_back(ss.str());
        }
        for (const Request& r : deferred) pending_.push(r);
        save();
        return lines;
    }

    // ---------- cold chain ----------
    int coldBreach(int bankId, Component c) {
        Bank* b = bank(bankId);
        if (!b) throw InvalidInputException("no bank with id " + std::to_string(bankId));
        int n = b->quarantine(c);
        if (n) save();
        return n;
    }
    int resolveQuarantine(int bankId, Component c, bool discard) {
        Bank* b = bank(bankId);
        if (!b) throw InvalidInputException("no bank with id " + std::to_string(bankId));
        int n = discard ? b->discardQuarantine(c) : b->releaseQuarantine(c);
        if (discard) stats_.coldLoss += n;
        sensors_.reset(bankId, c);  // assume the fridge is repaired
        save();
        return n;
    }
    std::vector<std::string> scanSensors() {
        std::vector<std::string> out;
        for (Bank* b : banks_)
            for (int ci = 0; ci < COMPONENT_COUNT; ++ci) {
                Component c = static_cast<Component>(ci);
                double t = sensors_.read(b->id(), c);
                auto rg = tempRange(c);
                if ((t < rg.first || t > rg.second) && b->quarantinedCount(c) == 0) {
                    int n = coldBreach(b->id(), c);
                    if (n > 0)
                        out.push_back(b->name() + " " + componentName(c) + " fridge at " + fmt(t) + " C (safe " + fmt(rg.first, 0) +
                                      " to " + fmt(rg.second, 0) + "): " + std::to_string(n) + " unit(s) quarantined");
                }
            }
        return out;
    }
    std::vector<std::string> setTemperature(int bankId, Component c, double t) {
        if (!bank(bankId)) throw InvalidInputException("no bank with id " + std::to_string(bankId));
        sensors_.set(bankId, c, t);
        return scanSensors();
    }

    // ---------- transfers ----------
    int applyTransfers(const std::vector<Suggestion>& list) {
        int n = 0;
        for (const Suggestion& s : list) {
            Bank* from = bank(s.fromBank);
            Bank* to = bank(s.toBank);
            if (!from || !to) continue;
            try {
                BloodUnit* u = from->detach(s.unitId);
                *to += u;
                ++n;
                Logger::log("TRANSFER unit #" + std::to_string(s.unitId) + " " + from->name() + " -> " + to->name());
            } catch (const LifeLineException&) { /* stale suggestion, skip */ }
        }
        if (n) save();
        return n;
    }

    // ---------- the daily tick ----------
    TickReport tick(bool autoApplyTransfers) {
        TickReport rep;
        ++clock_;  // prefix ++ on SimClock
        Logger::today = clock_.day();
        rep.day = clock_.day();
        for (Bank* b : banks_) { int n = b->removeExpired(clock_.day()); stats_.expired += n; rep.expired += n; }
        rep.breaches = scanSensors();
        fc_.endDay();
        rep.alerts = fc_.alerts(banks_);
        rep.suggestions = advisor_.suggest(banks_, fc_, clock_.day());
        if (autoApplyTransfers) rep.transfersApplied = applyTransfers(rep.suggestions);
        for (int gi = 0; gi < GROUP_COUNT; ++gi) {
            Group g = static_cast<Group>(gi);
            if (!rhPositive(g) && networkStock(g, Component::RBC) == 0) ++stats_.rareStockoutDays;
        }
        save();
        return rep;
    }

    // ---------- files ----------
    void save() const {
        if (!persist_) return;
        std::vector<LocRecord> bk, hs;
        std::vector<DonorRecord> dn;
        std::vector<UnitRecord> un;
        std::vector<RequestRecord> rq;
        for (const Bank* b : banks_) {
            bk.push_back({b->id(), b->name(), b->x(), b->y()});
            for (const BloodUnit* u : b->units())
                un.push_back({u->id(), b->id(), groupName(u->group()), u->typeCode(), u->collectedDay(), statusName(u->status())});
        }
        for (const Hospital& h : hospitals_) hs.push_back({h.id(), h.name(), h.x(), h.y()});
        for (const Donor& d : donors_) dn.push_back({d.id(), d.name(), groupName(d.group()), d.lastDonation()});
        for (const Request& r : pending_.sorted())
            rq.push_back({r.id(), r.hospitalId(), groupName(r.group()), componentName(r.component()), r.units(), urgencyName(r.urgency()), r.createdDay()});
        writeFile("data/banks.csv", "id,name,x_km,y_km", bk);
        writeFile("data/hospitals.csv", "id,name,x_km,y_km", hs);
        writeFile("data/donors.csv", "id,name,group,last_donation_day", dn);
        writeFile("data/inventory.csv", "unit_id,bank_id,group,type(RBC|PLT|APH|PLA),collected_day,status", un);
        writeFile("data/requests.csv", "id,hospital_id,group,component,units,urgency,created_day", rq);
        std::ofstream st("data/state.txt");
        st << clock_.day() << "\n";
    }

    void load() {
        LogMute mute;
        clearAll();
        try {
            for (const LocRecord& r : readFile<LocRecord>("data/banks.csv")) banks_.push_back(new LoggedBank(r.id, r.name, r.x, r.y));
            for (const LocRecord& r : readFile<LocRecord>("data/hospitals.csv")) hospitals_.emplace_back(r.id, r.name, r.x, r.y);
            for (const DonorRecord& r : readFile<DonorRecord>("data/donors.csv")) {
                Group g;
                if (!parseGroup(r.group, g)) throw FileException("bad blood group '" + r.group + "' for donor " + r.name);
                donors_.emplace_back(r.id, r.name, g, r.last);
            }
            for (const UnitRecord& r : readFile<UnitRecord>("data/inventory.csv")) {
                Group g; Status st;
                Bank* b = bank(r.bank);
                if (!parseGroup(r.group, g) || !parseStatus(r.status, st) || !b)
                    throw FileException("bad inventory row for unit " + std::to_string(r.id));
                *b += makeUnit(r.id, r.type, g, r.collected, r.bank, st);
                ++stats_.collected;
            }
            for (const RequestRecord& r : readFile<RequestRecord>("data/requests.csv")) {
                Group g; Component c; Urgency u;
                if (!parseGroup(r.group, g) || !parseComponent(r.comp, c) || !parseUrgency(r.urg, u))
                    throw FileException("bad request row " + std::to_string(r.id));
                pending_.push(Request(r.id, r.hospital, g, c, r.units, u, r.created));
                stats_.unitsRequested += r.units;
                if (u == Urgency::CRITICAL) stats_.critRequested += r.units;
            }
            std::ifstream sf("data/state.txt");
            int d = 0;
            if (sf >> d) clock_.set(d);
        } catch (const FileException&) {
            throw;  // Unit V: rethrow our own exception unchanged
        } catch (const std::exception& e) {
            throw FileException(std::string("malformed data file: ") + e.what());  // wrap anything else
        }
        seedUsage();
        Logger::today = clock_.day();
    }

    // ---------- built-in demo data ----------
    void seedDemo(bool withInventory = true) {
        LogMute mute;
        clearAll();
        clock_.set(0);
        Logger::today = 0;
        if (withInventory) BloodUnit::resetCounter();  // benchmark runs must not reset the live counter

        const char* bankNames[] = {"Central Bank", "North Bank", "South Bank", "East Bank"};
        const double bx[] = {10, 12, 8, 26}, by[] = {10, 24, -4, 12};
        for (int i = 0; i < 4; ++i) banks_.push_back(new LoggedBank(i + 1, bankNames[i], bx[i], by[i]));
        const char* hospNames[] = {"Alpha Hospital", "Beta Hospital", "Gamma Hospital", "Delta Hospital", "Epsilon Hospital"};
        const double hx[] = {11, 13, 9, 24, 18}, hy[] = {12, 22, -2, 10, 18};
        for (int i = 0; i < 5; ++i) hospitals_.emplace_back(i + 1, hospNames[i], hx[i], hy[i]);
        seedUsage();
        if (!withInventory) return;

        std::mt19937 rng(static_cast<unsigned>(cfg.seed));
        std::discrete_distribution<int> gd(GROUP_WEIGHT, GROUP_WEIGHT + GROUP_COUNT);
        std::uniform_int_distribution<int> ageRbc(0, 30), agePla(0, 200), agePlt(0, 3);
        for (int b = 1; b <= 4; ++b) {
            for (int i = 0; i < 26; ++i) {
                Group g = static_cast<Group>(gd(rng));
                if (b == 4 && g == Group::A_POS) continue;  // East starts with no A+ red cells (so a transfer is suggested)
                addRaw(b, "RBC", g, ageRbc(rng));
            }
            for (int i = 0; i < 10; ++i) addRaw(b, "PLA", static_cast<Group>(gd(rng)), agePla(rng));
            for (int i = 0; i < 6; ++i) addRaw(b, "PLT", static_cast<Group>(gd(rng)), agePlt(rng));
            for (int i = 0; i < 2; ++i) addRaw(b, "APH", static_cast<Group>(gd(rng)), agePlt(rng));
        }
        for (int i = 0; i < 8; ++i) addRaw(3, "RBC", Group::A_POS, 36);  // South: A+ batch that expires in 6 days

        const char* donorNames[] = {"Arun", "Priya", "Karthik", "Meena", "Ravi", "Divya", "Suresh", "Anitha", "Vijay", "Lakshmi"};
        for (int i = 0; i < 10; ++i)
            donors_.emplace_back(i + 1, donorNames[i], static_cast<Group>(gd(rng)), (i % 3 == 0) ? -20 : -150);

        raiseRequest(4, Group::A_POS, Component::RBC, 3, Urgency::URGENT);
        raiseRequest(2, Group::O_NEG, Component::RBC, 2, Urgency::CRITICAL);
        raiseRequest(1, Group::B_POS, Component::PLATELETS, 2, Urgency::ROUTINE);
        save();
    }

private:
    static std::string describeAlloc(const Allocation& a) {
        std::ostringstream s;
        s << a;
        return s.str();
    }
};

}  // namespace lifeline