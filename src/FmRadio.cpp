#include "FmRadio.h"
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#else
#include <csignal>
#include <cstdio>
#include <cstdlib>
#endif
#include <algorithm>
#include <cmath>
#include <complex>
#include <memory>

namespace {
const double kPi = 3.14159265358979323846;
const double kRate = 1920000, kOffset = 240000;  // сигнал смещён от гетеродина

#ifdef _WIN32
class AudioOut {
public:
    bool open() {
        WAVEFORMATEX f{WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0};
        return waveOutOpen(&device_, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR;
    }
    void write(short sample) {
        data_[index_][fill_++] = sample;
        if (fill_ < kSize) return;
        fill_ = 0;
        WAVEHDR& h = headers_[index_];
        if (h.dwFlags & WHDR_PREPARED) {
            if (!(h.dwFlags & WHDR_DONE)) return;  // очередь полна: пропускаем кусок
            waveOutUnprepareHeader(device_, &h, sizeof(h));
        }
        h = {};
        h.lpData = reinterpret_cast<LPSTR>(data_[index_]);
        h.dwBufferLength = sizeof(data_[index_]);
        waveOutPrepareHeader(device_, &h, sizeof(h));
        waveOutWrite(device_, &h, sizeof(h));
        index_ = (index_ + 1) % kCount;
    }
    ~AudioOut() {
        if (!device_) return;
        waveOutReset(device_);
        for (auto& h : headers_)
            if (h.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(device_, &h, sizeof(h));
        waveOutClose(device_);
    }
private:
    static const int kCount = 8, kSize = 2048;
    HWAVEOUT device_ = nullptr;
    WAVEHDR headers_[kCount]{};
    short data_[kCount][kSize]{};
    int index_ = 0, fill_ = 0;
};
#else
// Linux: звук передаётся системной утилите aplay (пакет alsa-utils)
class AudioOut {
public:
    bool open() {
        std::signal(SIGPIPE, SIG_IGN);  // закрытие aplay не должно завершать программу
        if (std::system("command -v aplay >/dev/null 2>&1") != 0) return false;
        pipe_ = popen("aplay -q -t raw -f S16_LE -r 48000 -c 1", "w");
        return pipe_ != nullptr;
    }
    void write(short sample) { std::fwrite(&sample, sizeof(sample), 1, pipe_); }
    ~AudioOut() { if (pipe_) pclose(pipe_); }
private:
    FILE* pipe_ = nullptr;
};
#endif
}

bool runFm(SdrDevice& device, int gainDb, const FmControls& controls,
           const std::atomic<bool>& cancel,
           const std::function<void(const std::wstring&)>& report) {
    AudioOut audio;
    if (!audio.open()) {
        report(L"Error: cannot open the audio output (Linux needs aplay)");
        return false;
    }
    if (!device.startRx(static_cast<uint32_t>(kRate), 1500000, gainDb)) return false;
    device.setQuickTune(false);

    const auto step = std::polar(1.0, -2 * kPi * kOffset / kRate);
    std::complex<double> osc = 1;
    DemodMode mode = controls.mode;
    auto demod = std::make_unique<Demodulator>(mode);
    double tuned = 0;
    std::vector<int16_t> iq(8192 * 2);
    const double unit = 1.0 / device.caps().fullScale;
    bool ok = true;
    while (ok && !cancel) {
        const double mhz = controls.mhz;
        if (mhz != tuned) {
            ok = device.tune(static_cast<uint64_t>(std::llround(mhz * 1e6 - kOffset)));
            tuned = mhz;
        }
        if (mode != controls.mode) {  // режим можно менять на ходу
            mode = controls.mode;
            demod = std::make_unique<Demodulator>(mode);
        }
        ok = ok && device.read(iq);
        if (!ok) break;
        const float gain = controls.volume / 100.0f * 32000.0f;
        for (size_t k = 0; k < iq.size(); k += 2) {
            const std::complex<double> x = std::complex<double>(iq[k], iq[k + 1]) * osc * unit;
            osc *= step;
            float sample = 0;
            if (demod->push(std::complex<float>(x), sample))
                audio.write(static_cast<short>(std::clamp(sample * gain, -32767.0f, 32767.0f)));
        }
        osc /= std::abs(osc);  // не даём накапливаться ошибке амплитуды
    }
    device.stopRx();
    return ok;
}
