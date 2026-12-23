#pragma once
#include "Demodulator.h"
#include "SdrDevice.h"
#include <atomic>
#include <functional>
#include <string>

struct FmControls {                       // меняются из окна во время приёма
    std::atomic<double> mhz{100.0};
    std::atomic<int> volume{50};          // 0..100
    std::atomic<DemodMode> mode{DemodMode::Wfm};
};

// Приём радио (WFM моно, NFM, AM, USB, LSB) с выводом в динамики
bool runFm(SdrDevice& device, int gainDb, const FmControls& controls,
           const std::atomic<bool>& cancel,
           const std::function<void(const std::wstring&)>& report);
