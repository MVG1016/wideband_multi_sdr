#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

// Демодуляция без Qt и без устройства. Вход: комплексные отсчёты 1,92 МГц, станция
// на нулевой частоте, амплитуда в долях полной шкалы. Выход: звук 48 кГц, около ±1.
enum class DemodMode { Wfm, Nfm, Am, Usb, Lsb };

// КИХ-фильтр нижних частот с прореживанием
template <class T> class Decimator {
public:
    Decimator(double cutoff, int factor, int taps = 97)
        : factor_(factor), n_(taps), taps_(taps), line_(taps * 2) {
        const double pi = 3.14159265358979323846;
        double sum = 0;
        for (int i = 0; i < n_; ++i) {
            const int m = i - n_ / 2;
            const double s = m ? std::sin(2 * pi * cutoff * m) / (pi * m) : 2 * cutoff;
            taps_[i] = static_cast<float>(s * (0.54 - 0.46 * std::cos(2 * pi * i / (n_ - 1))));
            sum += taps_[i];
        }
        for (auto& t : taps_) t = static_cast<float>(t / sum);
    }
    bool push(T x, T& out) {
        line_[pos_] = line_[pos_ + n_] = x;
        pos_ = (pos_ + 1) % n_;
        if (++count_ < factor_) return false;
        count_ = 0;
        T acc{};
        for (int i = 0; i < n_; ++i) acc += line_[pos_ + i] * taps_[i];
        out = acc;
        return true;
    }
private:
    int factor_, n_, pos_ = 0, count_ = 0;
    std::vector<float> taps_;
    std::vector<T> line_;
};

class Demodulator {
public:
    explicit Demodulator(DemodMode mode)
        : mode_(mode),
          channel_(100000 / 1920000.0, 8),                        // 1,92 МГц -> 240 кГц
          narrow_((mode == DemodMode::Nfm ? 8000 : 5000) / 240000.0, 5, 193),  // -> 48 кГц
          wide_(15000 / 240000.0, 5),                             // звук WFM
          voice_(3500 / 48000.0, 1),                              // звук NFM
          side_(1350 / 48000.0, 1, 513) {}                        // боковая полоса 150..2850 Гц

    bool push(std::complex<float> x, float& audio) {
        const double pi = 3.14159265358979323846;
        std::complex<float> y, z;
        if (!channel_.push(x, y)) return false;

        if (mode_ == DemodMode::Wfm) {  // девиация 75 кГц, де-эмфазис 50 мкс
            float mono = 0;
            if (!wide_.push(phaseStep(y) * static_cast<float>(240000 / (2 * pi * 75000)), mono))
                return false;
            smooth_ += static_cast<float>(1 - std::exp(-1.0 / (48000 * 50e-6))) * (mono - smooth_);
            audio = smooth_;
            return true;
        }
        if (!narrow_.push(y, z)) return false;

        if (mode_ == DemodMode::Nfm) {  // девиация 5 кГц
            voice_.push(phaseStep(z) * static_cast<float>(48000 / (2 * pi * 5000)), audio);
        } else if (mode_ == DemodMode::Am) {
            const float envelope = std::abs(z);
            carrier_ += static_cast<float>(1 - std::exp(-1.0 / (48000 * 0.1))) * (envelope - carrier_);
            audio = 0.7f * (envelope - carrier_) / (carrier_ + 1e-6f);
        } else {  // SSB: середину боковой полосы (1500 Гц) в ноль, фильтр и обратно
            const double direction = mode_ == DemodMode::Usb ? 1 : -1;
            const std::complex<float> turn(std::polar(1.0, direction * phase_));
            phase_ = std::fmod(phase_ + 2 * pi * 1500 / 48000, 2 * pi);
            std::complex<float> f;
            side_.push(z * std::conj(turn), f);
            level_ = std::max(std::abs(f), level_ * 0.99995f);  // АРУ: быстрый захват, плавный спад
            audio = 0.5f * std::real(f * turn) / (level_ + 1e-4f);
        }
        return true;
    }

private:
    // приращение фазы между соседними отсчётами
    float phaseStep(std::complex<float> y) {
        const float d = std::arg(y * std::conj(previous_));
        previous_ = y;
        return d;
    }
    DemodMode mode_;
    Decimator<std::complex<float>> channel_, narrow_;
    Decimator<float> wide_, voice_;
    Decimator<std::complex<float>> side_;
    std::complex<float> previous_ = 1;
    float smooth_ = 0, carrier_ = 0, level_ = 0;
    double phase_ = 0;
};
