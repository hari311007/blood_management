#pragma once
#include <numeric>
#include "System.h"

namespace lifeline {

enum class EventKind { DONATE, REQUEST, BREACH };
struct Event {
    int day;
    EventKind kind;
    int bank, hospital;
    Group group;
    Component comp;
    int units;
    Urgency urg;
    std::string code;
};
struct Metrics { double wastage = 0, fulfil = 0, emFulfil = 0, emKm = 0, rareDays = 0; };

// The SAME seeded event list is replayed under every policy, so the comparison is fair.
class Benchmark {
    static std::vector<Event> generate(unsigned seed, int days) {
        std::mt19937 rng(seed);
        std::discrete_distribution<int> gd(GROUP_WEIGHT, GROUP_WEIGHT + GROUP_COUNT);
        std::uniform_real_distribution<double> u01(0.0, 1.0);
        auto pick = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
        std::vector<Event> ev;
        for (int d = 0; d < days; ++d) {
            int donations = pick(7, 11);  // ASSUMPTION: supply and demand rates are tunable
            for (int i = 0; i < donations; ++i) {
                double r = u01(rng);
                std::string code = r < 0.6 ? "RBC" : (r < 0.8 ? "PLA" : (r < 0.9 ? "PLT" : "APH"));
                ev.push_back({d, EventKind::DONATE, pick(1, 4), 0, static_cast<Group>(gd(rng)), Component::RBC, 1, Urgency::ROUTINE, code});
            }
            int requests = pick(3, 6);
            for (int i = 0; i < requests; ++i) {
                double r = u01(rng), ur = u01(rng);
                Component c = r < 0.65 ? Component::RBC : (r < 0.85 ? Component::PLATELETS : Component::PLASMA);
                Urgency u = ur < 0.7 ? Urgency::ROUTINE : (ur < 0.9 ? Urgency::URGENT : Urgency::CRITICAL);
                ev.push_back({d, EventKind::REQUEST, 0, pick(1, 5), static_cast<Group>(gd(rng)), c, pick(1, 2), u, ""});
            }
            if (u01(rng) < 0.04)
                ev.push_back({d, EventKind::BREACH, pick(1, 4), 0, Group::O_POS, static_cast<Component>(pick(0, 2)), 1, Urgency::ROUTINE, ""});
        }
        return ev;
    }

    static Metrics run(const std::vector<Event>& ev, const ScoringPolicy& policy, int days) {
        LogMute mute;
        System sim(false);
        sim.seedDemo(false);  // banks and hospitals only, empty fridges
        size_t idx = 0;
        for (int d = 0; d < days; ++d) {
            if (d > 0) sim.tick(policy.autoTransfer());
            for (; idx < ev.size() && ev[idx].day == d; ++idx) {
                const Event& e = ev[idx];
                switch (e.kind) {
                    case EventKind::DONATE: sim.addStock(e.bank, e.code, e.group); break;
                    case EventKind::REQUEST: sim.raiseRequest(e.hospital, e.group, e.comp, e.units, e.urg); break;
                    case EventKind::BREACH: sim.coldBreach(e.bank, e.comp); sim.resolveQuarantine(e.bank, e.comp, true); break;
                }
            }
            sim.processRequests(policy);
        }
        const Stats& s = sim.stats();
        Metrics m;
        m.wastage = s.wastagePct(); m.fulfil = s.fulfilPct(); m.emFulfil = s.emergencyFulfilPct();
        m.emKm = s.avgEmergencyKm(); m.rareDays = s.rareStockoutDays;
        return m;
    }

    static std::pair<double, double> meanSd(const std::vector<Metrics>& v, double Metrics::*f) {
        std::vector<double> xs;
        for (const Metrics& m : v) xs.push_back(m.*f);
        double mean = std::accumulate(xs.begin(), xs.end(), 0.0) / xs.size();
        double var = 0;
        for (double x : xs) var += (x - mean) * (x - mean);
        return {mean, std::sqrt(var / xs.size())};
    }
    static std::string cell(const std::vector<Metrics>& v, double Metrics::*f) {
        auto p = meanSd(v, f);
        return fmt(p.first) + " +/-" + fmt(p.second);
    }

public:
    static void compare(std::ostream& os) {
        int oldDay = Logger::today;
        const int runs = cfg.benchmarkRuns, days = cfg.benchmarkDays;
        FifoPolicy fifo;
        LifeLinePolicy life;
        std::vector<Metrics> a, b;
        for (int i = 0; i < runs; ++i) {
            auto ev = generate(static_cast<unsigned>(cfg.seed + i), days);
            a.push_back(run(ev, fifo, days));
            b.push_back(run(ev, life, days));
        }
        Logger::today = oldDay;
        os << "\n" << runs << " seeds x " << days << " days. Same events replayed under both policies. Mean +/- SD.\n";
        os << std::left << std::setw(30) << "Metric" << std::setw(20) << "FIFO" << std::setw(20) << "LifeLine" << "\n";
        auto row = [&](const char* name, double Metrics::*f) {
            os << std::left << std::setw(30) << name << std::setw(20) << cell(a, f) << std::setw(20) << cell(b, f) << "\n";
        };
        row("Wastage %", &Metrics::wastage);
        row("Overall fulfilment %", &Metrics::fulfil);
        row("Emergency fulfilment %", &Metrics::emFulfil);
        row("Avg emergency distance km", &Metrics::emKm);
        row("Rare-group stockout days", &Metrics::rareDays);
    }

    static void ablation(std::ostream& os) {
        int oldDay = Logger::today;
        const int runs = cfg.benchmarkRuns, days = cfg.benchmarkDays;
        std::vector<LifeLinePolicy> variants = {
            LifeLinePolicy(true, true, true, true, "Full LifeLine"), LifeLinePolicy(false, true, true, true, "- Expiry (E)"),
            LifeLinePolicy(true, false, true, true, "- Match (M)"),  LifeLinePolicy(true, true, false, true, "- Distance (P)"),
            LifeLinePolicy(true, true, true, false, "- Rarity (R)")};
        std::vector<std::vector<Metrics>> res(variants.size());
        for (int i = 0; i < runs; ++i) {
            auto ev = generate(static_cast<unsigned>(cfg.seed + i), days);
            for (size_t v = 0; v < variants.size(); ++v) res[v].push_back(run(ev, variants[v], days));
        }
        Logger::today = oldDay;
        os << "\nAblation: one factor switched off at a time (" << runs << " seeds, mean +/- SD)\n";
        os << std::left << std::setw(18) << "Variant" << std::setw(16) << "Wastage %" << std::setw(16) << "Fulfil %"
           << std::setw(16) << "Emergency %" << std::setw(16) << "Rare stockouts" << "\n";
        for (size_t v = 0; v < variants.size(); ++v)
            os << std::left << std::setw(18) << variants[v].name() << std::setw(16) << cell(res[v], &Metrics::wastage)
               << std::setw(16) << cell(res[v], &Metrics::fulfil) << std::setw(16) << cell(res[v], &Metrics::emFulfil)
               << std::setw(16) << cell(res[v], &Metrics::rareDays) << "\n";
    }
};

}  // namespace lifeline