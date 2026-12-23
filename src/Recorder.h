#pragma once
#include "Scanner.h"

struct RecordSettings {
    double centerMHz, rateMsps, seconds;
    int gainDb;
};

// Пишет сырые отсчёты в формате устройства (I, Q по int16) и текстовый файл с параметрами
bool runRecord(SdrDevice& device, const RecordSettings& s, const std::filesystem::path& dir,
               const std::atomic<bool>& cancel, const ScanReport& report);
