#pragma once
#include <filesystem>
#include <fstream>
#include "Common.h"
#include "Exceptions.h"

namespace lifeline {

// Unit II: operator>> and operator<< turn one CSV row into one record and back
struct LocRecord { int id = 0; std::string name; double x = 0, y = 0; };
struct DonorRecord { int id = 0; std::string name; std::string group; int last = 0; };
struct UnitRecord { int id = 0; int bank = 0; std::string group; std::string type; int collected = 0; std::string status; };
struct RequestRecord { int id = 0; int hospital = 0; std::string group; std::string comp; int units = 0; std::string urg; int created = 0; };

inline std::istream& operator>>(std::istream& is, LocRecord& r) {
    std::vector<std::string> f;
    if (!readCsvRow(is, f)) return is;
    if (f.size() < 4) throw FileException("row needs 4 fields: id,name,x,y");
    r.id = std::stoi(f[0]); r.name = f[1]; r.x = std::stod(f[2]); r.y = std::stod(f[3]);
    return is;
}
inline std::ostream& operator<<(std::ostream& os, const LocRecord& r) { return os << r.id << ',' << r.name << ',' << r.x << ',' << r.y; }

inline std::istream& operator>>(std::istream& is, DonorRecord& r) {
    std::vector<std::string> f;
    if (!readCsvRow(is, f)) return is;
    if (f.size() < 4) throw FileException("donor row needs 4 fields: id,name,group,last_donation_day");
    r.id = std::stoi(f[0]); r.name = f[1]; r.group = f[2]; r.last = std::stoi(f[3]);
    return is;
}
inline std::ostream& operator<<(std::ostream& os, const DonorRecord& r) { return os << r.id << ',' << r.name << ',' << r.group << ',' << r.last; }

inline std::istream& operator>>(std::istream& is, UnitRecord& r) {
    std::vector<std::string> f;
    if (!readCsvRow(is, f)) return is;
    if (f.size() < 6) throw FileException("inventory row needs 6 fields: unit_id,bank_id,group,type,collected_day,status");
    r.id = std::stoi(f[0]); r.bank = std::stoi(f[1]); r.group = f[2]; r.type = f[3]; r.collected = std::stoi(f[4]); r.status = f[5];
    return is;
}
inline std::ostream& operator<<(std::ostream& os, const UnitRecord& r) {
    return os << r.id << ',' << r.bank << ',' << r.group << ',' << r.type << ',' << r.collected << ',' << r.status;
}

inline std::istream& operator>>(std::istream& is, RequestRecord& r) {
    std::vector<std::string> f;
    if (!readCsvRow(is, f)) return is;
    if (f.size() < 7) throw FileException("request row needs 7 fields");
    r.id = std::stoi(f[0]); r.hospital = std::stoi(f[1]); r.group = f[2]; r.comp = f[3];
    r.units = std::stoi(f[4]); r.urg = f[5]; r.created = std::stoi(f[6]);
    return is;
}
inline std::ostream& operator<<(std::ostream& os, const RequestRecord& r) {
    return os << r.id << ',' << r.hospital << ',' << r.group << ',' << r.comp << ',' << r.units << ',' << r.urg << ',' << r.created;
}

// Unit IV + V: one pair of function templates reads or writes any record type
template <typename Rec>
std::vector<Rec> readFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw FileException("cannot open " + path);
    std::vector<Rec> v;
    Rec r;
    while (in >> r) v.push_back(r);
    return v;
}
template <typename Rec>
void writeFile(const std::string& path, const std::string& header, const std::vector<Rec>& v) {
    std::ofstream out(path);
    if (!out) throw FileException("cannot write " + path);
    out << "# " << header << "\n";
    for (const Rec& r : v) out << r << "\n";
}

inline void ensureDirs() {
    std::filesystem::create_directories("config");
    std::filesystem::create_directories("data");
    std::filesystem::create_directories("out");
}

inline void saveConfig(const std::string& path) {
    std::ofstream out(path);
    out << "# LifeLine settings. Edit, save, then use menu 7 > Reload config.\n";
    for (auto& f : cfg.doubles()) out << f.first << "=" << *f.second << "\n";
    for (auto& f : cfg.ints()) out << f.first << "=" << *f.second << "\n";
}
inline void loadConfig(const std::string& path) {
    std::ifstream in(path);
    if (!in) { saveConfig(path); return; }  // first run: write the defaults
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        double val;
        try { val = std::stod(line.substr(eq + 1)); } catch (const std::exception&) { continue; }
        for (auto& f : cfg.doubles()) if (key == f.first) *f.second = val;
        for (auto& f : cfg.ints()) if (key == f.first) *f.second = static_cast<int>(val);
    }
}

}  // namespace lifeline