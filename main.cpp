#include <filesystem>
#include "include/UI.h"

int main() {
    using namespace lifeline;
    try {
        ensureDirs();
        loadConfig("config/lifeline.cfg");
        Logger::open("out/audit.log");

        System sys;
        if (std::filesystem::exists("data/banks.csv")) {
            try { sys.load(); }
            catch (const FileException& e) {
                std::cout << e.what() << "\nRebuilding the demo data instead...\n";
                sys.seedDemo();
            }
        } else {
            sys.seedDemo();  // first run: built-in test data
            std::cout << "First run: demo data created in data/.\n";
        }
        UI ui(sys);
        ui.run();
    } catch (const InputClosedException&) {
        std::cout << "\nInput closed. Goodbye!\n";
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}