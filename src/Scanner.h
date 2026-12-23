#pragma once
#include "SdrDevice.h"
#include <atomic>
#include <filesystem>
#include <functional>

struct ScanSettings {
    double startMHz;
    double stopMHz;
    double stepMHz;
    int gainDb;
    int blocks;   // блоков по 8192 отсчёта на одно измерение
};

using ScanReport = std::function<void(const std::wstring&)>;

// Проходит диапазон и пишет уровень сигнала на каждой частоте в CSV.
// Не зависит от GUI: сообщения отдаются через report.
bool runScan(SdrDevice& device, const ScanSettings& s,
             const std::filesystem::path& logDir,
             const std::atomic<bool>& cancel, const ScanReport& report);

std::wstring widen(const std::string& text);
