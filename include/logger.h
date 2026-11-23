#pragma once
#include <fstream>
#include <iomanip>
#include <string>

namespace lifeline {

class BloodUnit;

// Unit I: static members + friend of BloodUnit (see BloodUnit.h)
class Logger {
    static inline std::ofstream out_;
public:
    static inline int today = 0;
    static inline bool enabled = true;
    static void open(const std::string& path) { if (!out_.is_open()) out_.open(path, std::ios::app); }
    static void log(const std::string& msg) {
        if (!enabled || !out_.is_open()) return;
        out_ << "[Day " << std::setw(3) << today << "] " << msg << '\n';
        out_.flush();
    }
    static void logUnit(const BloodUnit& u, const std::string& action);  // defined in BloodUnit.h
};

// Silences the logger while loading files or running benchmarks (constructor/destructor pair)
struct LogMute {
    bool old;
    LogMute() : old(Logger::enabled) { Logger::enabled = false; }
    ~LogMute() { Logger::enabled = old; }
};

// Second base class for LoggedBank (multiple inheritance)
class Loggable {
public:
    virtual ~Loggable() = default;
protected:
    void logEvent(const std::string& m) const { Logger::log(m); }
};

}  // namespace lifeline