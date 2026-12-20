#include "FileProcessor.h"
#include <filesystem>
#include <chrono>
#include <syslog.h>

namespace fs = std::filesystem;
using namespace std::chrono;

void FileProcessor::process(const Config& config) {
    try {
        // Гарантируем существование целевых директорий
        fs::create_directories(config.dst_dir + "/OLD");
        fs::create_directories(config.dst_dir + "/NEW");

        if (!fs::exists(config.src_dir) || !fs::is_directory(config.src_dir)) {
            syslog(LOG_WARNING, "Исходная директория недоступна: %s", config.src_dir.c_str());
            return;
        }

        auto now = system_clock::now();
        constexpr auto threshold = minutes(3);

        for (const auto& entry : fs::directory_iterator(config.src_dir)) {
            if (!entry.is_regular_file()) continue;

            try {
                auto ftime = entry.last_write_time();
                // Преобразуем file_time_type в system_clock::time_point (C++20 упрощает это, но для C++17 нужен хак)
                auto sctp = time_point_cast<system_clock::duration>(
                    ftime - decltype(ftime)::clock::now() + system_clock::now()
                    );

                auto age = now - sctp;

                std::string destPath = config.dst_dir + (age > threshold ? "/OLD/" : "/NEW/") + entry.path().filename().string();

                // Копируем с перезаписью, если файл уже существует
                fs::copy_file(entry.path(), destPath, fs::copy_options::overwrite_existing);
                syslog(LOG_INFO, "Скопирован файл: %s -> %s (возраст: %lld сек)",
                    entry.path().filename().string().c_str(),
                    (age > threshold ? "OLD" : "NEW"),
                    (long long)duration_cast<seconds>(age).count());

            }
            catch (const fs::filesystem_error& e) {
                syslog(LOG_ERR, "Ошибка обработки файла %s: %s", entry.path().c_str(), e.what());
            }
        }
    }
    catch (const std::exception& e) {
        syslog(LOG_ERR, "Критическая ошибка в FileProcessor: %s", e.what());
    }
}