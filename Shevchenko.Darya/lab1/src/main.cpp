#include "Daemon.h"
#include <iostream>
#include <filesystem>

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    std::string configPath = "./daemon.conf";
    if (argc > 1) {
        configPath = argv[1];
    }

    try {
        // Получаем абсолютный путь до запуска демона, чтобы он запомнил его
        std::string absPath = fs::absolute(configPath).string();
        Daemon::instance().run(absPath);
    }
    catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}