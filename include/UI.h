#pragma once
#include <functional>
#include <list>
#include <memory>
#include "Benchmark.h"
#include "System.h"

namespace lifeline {

class UI {
    System& sys_;
    std::unique_ptr<ScoringPolicy> policy_;  // runtime-swappable strategy

    // ---------- input helpers ----------
    static std::string ask(const std::string& prompt) {
        std::cout << prompt;
        std::string s;
        if (!std::getline(std::cin, s)) throw InputClosedException();
        return s;
    }
    static int askInt(const std::string& prompt, int lo, int hi) {
        for (;;) {
            std::string s = ask(prompt);
            try {
                size_t pos = 0;
                int v = std::stoi(s, &pos);
                if (pos == s.size() && v >= lo && v <= hi) return v;
            } catch (const std::exception&) {}
            std::cout << "  Enter a number from " << lo << " to " << hi << ".\n";
        }
    }
    static double askDouble(const std::string& prompt) {
        for (;;) {
            std::string s = ask(prompt);
            try { size_t pos = 0; double v = std::stod(s, &pos); if (pos == s.size()) return v; } catch (const std::exception&) {}
            std::cout << "  Enter a number.\n";
        }
    }
    static bool askYes(const std::string& prompt) { std::string s = ask(prompt + " (y/n): "); return !s.empty() && (s[0] == 'y' || s[0] == 'Y'); }
    static Group askGroup() {
        for (;;) {
            Group g;
            if (parseGroup(ask("Blood group (O+ O- A+ A- B+ B- AB+ AB-): "), g)) return g;
            std::cout << "  Not a valid group.\n";
        }
    }
    static Component askComponent() {
        std::cout << "  1 Red cells (RBC)   2 Platelets   3 Plasma\n";
        return static_cast<Component>(askInt("Component: ", 1, 3) - 1);
    }
    static Urgency askUrgency() {
        std::cout << "  1 Routine   2 Urgent   3 Critical\n";
        return static_cast<Urgency>(askInt("Urgency: ", 1, 3) - 1);
    }
    void guard(const std::function<void()>& f) {
        try { f(); } catch (const LifeLineException& e) { std::cout << "  ! " << e.what() << "\n"; }
    }

    // ---------- printing helpers ----------
    void printBanks() const { for (const Bank* b : sys_.banks()) std::cout << "  [" << b->id() << "] " << *b << "\n"; }
    void printHospitals() const {
        for (const Hospital& h : sys_.hospitals()) std::cout << "  [" << h.id() << "] " << h.name() << " at (" << h.x() << ", " << h.y() << ")\n";
    }
    void printAlerts(const std::vector<Alert>& al) const {
        if (al.empty()) { std::cout << "  No shortage alerts.\n"; return; }
        for (const Alert& a : al)
            std::cout << "  " << (a.critical ? "CRITICAL" : "LOW     ") << " " << groupName(a.group) << " " << componentName(a.comp)
                      << ": " << a.stock << " in stock, " << fmt(a.cover) << " days of cover\n";
    }
    void printSuggestions(const std::vector<Suggestion>& sg) const {
        if (sg.empty()) { std::cout << "  No transfer suggestions.\n"; return; }
        for (const Suggestion& s : sg)
            std::cout << "  Move unit #" << s.unitId << " (" << groupName(s.group) << " " << componentName(s.comp) << ") from "
                      << sys_.bank(s.fromBank)->name() << " to " << sys_.bank(s.toBank)->name() << ": " << fmt(s.km)
                      << " km, " << s.daysLeftAfter << " day(s) left on arrival\n";
    }

    // ---------- 1. Registration ----------
    void registerDonor() {
        std::string name = ask("Donor name: ");
        if (name.empty()) throw InvalidInputException("name cannot be empty");
        int id = sys_.registerDonor(name, askGroup());
        std::cout << "  Registered donor with id " << id << ".\n";
    }
    void registerHospital() {
        std::string name = ask("Hospital name: ");
        if (name.empty()) throw InvalidInputException("name cannot be empty");
        double x = askDouble("Location x (km): "), y = askDouble("Location y (km): ");
        std::cout << "  Registered hospital with id " << sys_.registerHospital(name, x, y) << ".\n";
    }
    void registerBank() {
        std::string name = ask("Blood bank name: ");
        if (name.empty()) throw InvalidInputException("name cannot be empty");
        double x = askDouble("Location x (km): "), y = askDouble("Location y (km): ");
        std::cout << "  Registered blood bank with id " << sys_.registerBank(name, x, y) << ".\n";
    }
    void listAll() const {
        std::cout << "Banks:\n"; printBanks();
        std::cout << "Hospitals:\n"; printHospitals();
        std::cout << "Donors:\n";
        for (const Donor& d : sys_.donors())
            std::cout << "  [" << d.id() << "] " << d.name() << " " << groupName(d.group()) << "  "
                      << (d.eligible(sys_.day()) ? "eligible" : "eligible in " + std::to_string(d.daysUntilEligible(sys_.day())) + " day(s)") << "\n";
    }

    // ---------- 2. Stock ----------
    void donate() {
        for (const Donor& d : sys_.donors()) std::cout << "  [" << d.id() << "] " << d.name() << " " << groupName(d.group()) << "\n";
        int did = askInt("Donor id: ", 1, 9999);
        printBanks();
        int bid = askInt("Donate at bank id: ", 1, 9999);
        std::cout << "  1 Whole blood (gives RBC + Plasma)   2 Apheresis platelets\n";
        int n = sys_.donate(did, bid, askInt("Type: ", 1, 2));
        std::cout << "  Thank you! " << n << " unit(s) added to stock.\n";
    }
    void addStock() {
        printBanks();
        int bid = askInt("Bank id: ", 1, 9999);
        Group g = askGroup();
        std::cout << "  1 RBC   2 Platelets   3 Plasma   4 Apheresis platelets\n";
        static const char* codes[] = {"RBC", "PLT", "PLA", "APH"};
        int t = askInt("Unit type: ", 1, 4);
        int ago = askInt("Collected how many days ago (0 = today): ", 0, 400);
        sys_.addStock(bid, codes[t - 1], g, ago);
        std::cout << "  Stock added.\n";
    }
    void inventory() {
        printBanks();
        const Bank* b = sys_.bank(askInt("Bank id: ", 1, 9999));
        if (!b) throw InvalidInputException("no such bank");
        int day = sys_.day();
        std::vector<const BloodUnit*> list(b->units().begin(), b->units().end());
        std::sort(list.begin(), list.end(), [&](const BloodUnit* a, const BloodUnit* c) { return a->daysLeft(day) < c->daysLeft(day); });
        std::cout << "  ID   Grp  Type  DaysLeft  Status\n";
        for (const BloodUnit* u : list) {
            std::cout << std::setw(4) << u->id() << std::setw(5) << groupName(u->group()) << "  " << std::setw(4) << u->typeCode()
                      << std::setw(9) << u->daysLeft(day) << "  " << statusName(u->status());
            if (dynamic_cast<const ApheresisPLT*>(u)) std::cout << "  (apheresis)";  // Unit IV: dynamic_cast
            std::cout << "\n";
        }
    }
    void heatmap() {
        Component c = askComponent();
        std::cout << "\nGroup";
        for (const Bank* b : sys_.banks()) std::cout << std::setw(8) << ("B" + std::to_string(b->id()));
        std::cout << std::setw(8) << "Total" << std::setw(10) << "Cover(d)" << "  Heat\n";
        for (int gi = 0; gi < GROUP_COUNT; ++gi) {
            Group g = static_cast<Group>(gi);
            int total = 0;
            std::cout << std::setw(5) << groupName(g);
            for (const Bank* b : sys_.banks()) { int n = b->count(g, c); total += n; std::cout << std::setw(8) << n; }
            double cov = sys_.fc().cover(total, g, c);
            std::cout << std::setw(8) << total << std::setw(10) << (cov >= 999 ? std::string("-") : fmt(cov)) << "  "
                      << std::string(std::min(total, 40), '#') << (cov < cfg.lowCoverDays ? "  LOW" : "") << "\n";
        }
    }
    void expiringSoon() {
        int n = askInt("Show units expiring within how many days: ", 1, 400);
        int day = sys_.day(), shown = 0;
        for (const Bank* b : sys_.banks())
            for (const BloodUnit* u : b->units())
                if (u->daysLeft(day) <= n) {
                    std::cout << "  " << b->name() << ": " << *u << "  (" << u->daysLeft(day) << " d left)\n";
                    ++shown;
                }
        if (!shown) std::cout << "  Nothing expires within " << n << " days.\n";
    }

    // ---------- 3. Requests ----------
    void raiseRequest() {
        printHospitals();
        int hid = askInt("Hospital id: ", 1, 9999);
        Group g = askGroup();
        Component c = askComponent();
        int units = askInt("Units needed: ", 1, 20);
        Urgency u = askUrgency();
        std::cout << "  Request #" << sys_.raiseRequest(hid, g, c, units, u) << " queued.\n";
    }
    void pending() {
        auto list = sys_.pendingSorted();
        if (list.empty()) { std::cout << "  No pending requests.\n"; return; }
        for (const Request& r : list) {
            const Hospital* h = sys_.hospital(r.hospitalId());
            std::cout << "  " << r << " | " << (h ? h->name() : std::string("?")) << " | priority " << fmt(r.priority(sys_.day())) << "\n";
        }
    }
    void process() {
        std::cout << "  Policy: " << policy_->name() << "\n";
        auto lines = sys_.processRequests(*policy_);
        if (lines.empty()) std::cout << "  Nothing pending.\n";
        for (const std::string& l : lines) std::cout << l;
    }

    // ---------- 4. Simulation ----------
    void advance(int n) {
        for (int i = 0; i < n; ++i) {
            TickReport rep = sys_.tick(n > 1 && policy_->autoTransfer());
            if (n == 1) {
                std::cout << "\n== Day " << rep.day << " ==  expired and removed: " << rep.expired << "\n";
                for (const std::string& b : rep.breaches) std::cout << "  COLD-CHAIN: " << b << "\n";
                std::cout << "Shortage alerts:\n"; printAlerts(rep.alerts);
                std::cout << "Transfer suggestions:\n"; printSuggestions(rep.suggestions);
                if (!rep.suggestions.empty() && askYes("Apply these transfers?"))
                    std::cout << "  " << sys_.applyTransfers(rep.suggestions) << " unit(s) moved.\n";
                process();
            } else {
                int before = sys_.stats().unitsIssued;
                sys_.processRequests(*policy_);
                std::cout << "Day " << rep.day << ": expired " << rep.expired << ", breaches " << rep.breaches.size() << ", alerts "
                          << rep.alerts.size() << ", transfers " << rep.transfersApplied << ", issued " << (sys_.stats().unitsIssued - before) << "\n";
            }
        }
    }
    void setTemperature() {
        printBanks();
        int bid = askInt("Bank id: ", 1, 9999);
        Component c = askComponent();
        auto rg = tempRange(c);
        double t = askDouble("New fridge temperature in C (safe " + fmt(rg.first, 0) + " to " + fmt(rg.second, 0) + "): ");
        auto out = sys_.setTemperature(bid, c, t);
        if (out.empty()) std::cout << "  Temperature recorded. No breach.\n";
        for (const std::string& s : out) std::cout << "  COLD-CHAIN: " << s << "\n";
    }
    void resolveQuarantine() {
        printBanks();
        int bid = askInt("Bank id: ", 1, 9999);
        Component c = askComponent();
        std::cout << "  1 Discard (cold-chain loss)   2 Release (inspection passed)\n";
        bool discard = askInt("Action: ", 1, 2) == 1;
        std::cout << "  " << sys_.resolveQuarantine(bid, c, discard) << " unit(s) " << (discard ? "discarded" : "released") << ".\n";
    }

    // ---------- 5. Analytics ----------
    void stats() const {
        const Stats& s = sys_.stats();
        std::cout << "  Units collected: " << s.collected << "   expired: " << s.expired << "   cold-chain loss: " << s.coldLoss << "\n"
                  << "  Wastage: " << fmt(s.wastagePct()) << " %\n"
                  << "  Units requested: " << s.unitsRequested << "   issued: " << s.unitsIssued << "   fulfilment: " << fmt(s.fulfilPct()) << " %\n"
                  << "  Emergency fulfilment: " << fmt(s.emergencyFulfilPct()) << " %   avg emergency distance: " << fmt(s.avgEmergencyKm()) << " km\n"
                  << "  Rare-group (negative) red-cell stockout days: " << s.rareStockoutDays << "\n";
    }
    void auditLog() const {
        std::ifstream in("out/audit.log");
        std::list<std::string> last;  // STL list
        std::string line;
        while (std::getline(in, line)) { last.push_back(line); if (last.size() > 25) last.pop_front(); }
        if (last.empty()) std::cout << "  Audit log is empty.\n";
        for (const std::string& l : last) std::cout << "  " << l << "\n";
    }

    // ---------- 7. Data & settings ----------
    void showConfig() {
        for (auto& f : cfg.doubles()) std::cout << "  " << std::setw(22) << std::left << f.first << *f.second << "\n";
        for (auto& f : cfg.ints()) std::cout << "  " << std::setw(22) << std::left << f.first << *f.second << "\n";
        std::cout << std::right;
    }
    void switchPolicy() {
        std::cout << "  1 LifeLine (all factors)   2 FIFO baseline   3 LifeLine with chosen factors\n";
        int c = askInt("Policy: ", 1, 3);
        if (c == 1) policy_.reset(new LifeLinePolicy());
        else if (c == 2) policy_.reset(new FifoPolicy());
        else {
            bool e = askYes("Use expiry factor E?"), m = askYes("Use exact-match factor M?");
            bool d = askYes("Use distance factor P?"), r = askYes("Use dynamic rarity R?");
            policy_.reset(new LifeLinePolicy(e, m, d, r, "LifeLine (custom factors)"));
        }
        std::cout << "  Active policy: " << policy_->name() << "\n";
    }

    // ---------- menus ----------
    void registrationMenu() {
        for (;;) {
            std::cout << "\n-- Registration --\n 1 Register donor\n 2 Register hospital\n 3 Register blood bank\n 4 List everyone\n 0 Back\n";
            int c = askInt("Choose: ", 0, 4);
            if (c == 0) return;
            guard([&] { if (c == 1) registerDonor(); else if (c == 2) registerHospital(); else if (c == 3) registerBank(); else listAll(); });
        }
    }
    void stockMenu() {
        for (;;) {
            std::cout << "\n-- Stock & donations --\n 1 Donor donates\n 2 Add stock (staff)\n 3 Bank inventory\n 4 Stock heat-map\n 5 Expiring soon\n 0 Back\n";
            int c = askInt("Choose: ", 0, 5);
            if (c == 0) return;
            guard([&] { if (c == 1) donate(); else if (c == 2) addStock(); else if (c == 3) inventory(); else if (c == 4) heatmap(); else expiringSoon(); });
        }
    }
    void requestMenu() {
        for (;;) {
            std::cout << "\n-- Blood requests --\n 1 Raise request\n 2 Pending requests\n 3 Process pending now\n 0 Back\n";
            int c = askInt("Choose: ", 0, 3);
            if (c == 0) return;
            guard([&] { if (c == 1) raiseRequest(); else if (c == 2) pending(); else process(); });
        }
    }
    void simulationMenu() {
        for (;;) {
            std::cout << "\n-- Simulation --\n 1 Advance 1 day\n 2 Advance N days\n 3 Set fridge temperature\n 4 Resolve quarantine\n 0 Back\n";
            int c = askInt("Choose: ", 0, 4);
            if (c == 0) return;
            guard([&] {
                if (c == 1) advance(1);
                else if (c == 2) advance(askInt("How many days (2-60): ", 2, 60));
                else if (c == 3) setTemperature();
                else resolveQuarantine();
            });
        }
    }
    void analyticsMenu() {
        for (;;) {
            std::cout << "\n-- Analytics --\n 1 Shortage alerts\n 2 Transfer advisor\n 3 Statistics\n 4 Audit log\n 0 Back\n";
            int c = askInt("Choose: ", 0, 4);
            if (c == 0) return;
            guard([&] {
                if (c == 1) printAlerts(sys_.alerts());
                else if (c == 2) {
                    auto sg = sys_.suggestions();
                    printSuggestions(sg);
                    if (!sg.empty() && askYes("Apply these transfers?")) std::cout << "  " << sys_.applyTransfers(sg) << " unit(s) moved.\n";
                } else if (c == 3) stats();
                else auditLog();
            });
        }
    }
    void benchmarkMenu() {
        for (;;) {
            std::cout << "\n-- Benchmark --\n 1 FIFO vs LifeLine\n 2 Ablation (switch each factor off)\n 0 Back\n";
            int c = askInt("Choose: ", 0, 2);
            if (c == 0) return;
            std::cout << "  Running " << cfg.benchmarkRuns << " seeded simulations, please wait...\n";
            guard([&] { if (c == 1) Benchmark::compare(std::cout); else Benchmark::ablation(std::cout); });
        }
    }
    void dataMenu() {
        for (;;) {
            std::cout << "\n-- Data & settings --\n 1 Reload from files\n 2 Reset to demo data\n 3 Show config\n 4 Reload config file\n 5 Switch policy\n 0 Back\n";
            int c = askInt("Choose: ", 0, 5);
            if (c == 0) return;
            guard([&] {
                if (c == 1) { sys_.load(); std::cout << "  Reloaded data/*.csv.\n"; }
                else if (c == 2) { if (askYes("This replaces all data with the demo set. Sure?")) { sys_.seedDemo(); std::cout << "  Demo data restored.\n"; } }
                else if (c == 3) showConfig();
                else if (c == 4) { loadConfig("config/lifeline.cfg"); std::cout << "  Config reloaded.\n"; }
                else switchPolicy();
            });
        }
    }

public:
    explicit UI(System& s) : sys_(s), policy_(new LifeLinePolicy()) {}

    void run() {
        for (;;) {
            std::cout << "\n==== LifeLine ==== Day " << sys_.day() << " | Policy: " << policy_->name() << " | Pending requests: " << sys_.pendingCount() << "\n"
                      << " 1 Registration\n 2 Stock & donations\n 3 Blood requests\n 4 Simulation\n 5 Analytics\n 6 Benchmark & ablation\n 7 Data & settings\n 0 Exit\n";
            int c = askInt("Choose: ", 0, 7);
            if (c == 0) { std::cout << "All changes are saved in data/. Goodbye!\n"; return; }
            switch (c) {
                case 1: registrationMenu(); break;
                case 2: stockMenu(); break;
                case 3: requestMenu(); break;
                case 4: simulationMenu(); break;
                case 5: analyticsMenu(); break;
                case 6: benchmarkMenu(); break;
                case 7: dataMenu(); break;
            }
        }
    }
};

}  // namespace lifeline