#include "HackRfDevice.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
const double kPi = 3.14159265358979323846;
const double kMinHardwareRate = 8e6;      // ниже этого плата принимает хуже
const double kTxRate = 8e6;
const size_t kDiscard = 262144 + 65536;   // байт после перестройки: блок USB и буфер платы
const size_t kRxBlocks = 64, kTxBlocks = 32;
const auto kTimeout = std::chrono::milliseconds(3500);

bool initLibrary() {
    static const bool ok = hackrf_init() == HACKRF_SUCCESS;
    return ok;
}
}

HackRfDevice::HackRfDevice(std::string serial) : serial_(std::move(serial)) {
    caps_.name = "HackRF One";
    caps_.fullDuplex = false;
    caps_.rxMinMHz = caps_.txMinMHz = 1;
    caps_.rxGainMax = 102;                // LNA 40 + VGA 62; усилитель RF выключен
    caps_.txGainMax = 47;
    caps_.maxRecordMsps = 20;
    caps_.sweepRate = 20000000;
    caps_.sweepSpan = 1.2;                // со сглаживанием: ±7 МГц, фильтр платы ±7,5
    caps_.sweepSpanFast = 0.85;           // склейка по максимуму: края не берём
    caps_.fullScale = 32768;
    caps_.format = "sc16";
}

std::vector<FoundDevice> HackRfDevice::find() {
    std::vector<FoundDevice> out;
    if (!initLibrary()) return out;
    hackrf_device_list_t* list = hackrf_device_list();
    if (!list) return out;
    for (int i = 0; i < list->devicecount; ++i) {
        const std::string serial = list->serial_numbers[i] ? list->serial_numbers[i] : "";
        FoundDevice d;
        d.kind = DeviceKind::HackRf;
        d.label = "HackRF " + serial;
        d.id = serial;
        out.push_back(d);
    }
    hackrf_device_list_free(list);
    return out;
}

bool HackRfDevice::check(int status, const char* what) {
    if (status == HACKRF_SUCCESS) return true;
    return fail(std::string(what) + ": " + hackrf_error_name(static_cast<hackrf_error>(status)));
}

bool HackRfDevice::checkTx(int status, const char* what) {
    if (status == HACKRF_SUCCESS) return true;
    return failTx(std::string(what) + ": " + hackrf_error_name(static_cast<hackrf_error>(status)));
}

bool HackRfDevice::open() {
    close();
    if (!initLibrary()) return fail("libhackrf initialization failed");
    const int status = serial_.empty() ? hackrf_open(&dev_) : hackrf_open_by_serial(serial_.c_str(), &dev_);
    if (!check(status, "open")) {
        dev_ = nullptr;
        return false;
    }
    return true;
}

void HackRfDevice::close() {
    stopRx();
    stopTx();
    if (dev_) hackrf_close(dev_);
    dev_ = nullptr;
}

// Вызывается потоком libhackrf
int HackRfDevice::rxCallback(hackrf_transfer* t) {
    auto* self = static_cast<HackRfDevice*>(t->rx_ctx);
    const auto* data = reinterpret_cast<const int8_t*>(t->buffer);
    std::lock_guard<std::mutex> lock(self->mutex_);
    const size_t drop = std::min(self->skip_, static_cast<size_t>(t->valid_length));
    self->skip_ -= drop;
    if (drop == static_cast<size_t>(t->valid_length)) return 0;
    if (self->rxQueue_.size() >= kRxBlocks) {  // не успеваем: теряем самый старый блок
        self->rxQueue_.pop_front();
        self->rxPos_ = 0;
        self->overrun_ = true;
    }
    self->rxQueue_.emplace_back(data + drop, data + t->valid_length);
    self->ready_.notify_one();
    return 0;
}

bool HackRfDevice::startRx(uint32_t sampleRate, uint32_t bandwidth, int gainDb, bool) {
    if (!dev_) return fail("device is not connected");
    if (txActive_) return fail("HackRF cannot receive while transmitting");
    stopRx();
    rate_ = sampleRate;
    factor_ = std::max(1, static_cast<int>(std::ceil(kMinHardwareRate / sampleRate)));
    const double hardware = static_cast<double>(sampleRate) * factor_;

    // фильтр нижних частот перед прореживанием (окно Хэмминга)
    const int n = factor_ > 1 ? 16 * factor_ + 1 : 1;
    taps_.assign(n, 1.0f);
    if (n > 1) {
        const double cutoff = 0.45 / factor_;
        double sum = 0;
        for (int i = 0; i < n; ++i) {
            const int m = i - n / 2;
            const double s = m ? std::sin(2 * kPi * cutoff * m) / (kPi * m) : 2 * cutoff;
            taps_[i] = static_cast<float>(s * (0.54 - 0.46 * std::cos(2 * kPi * i / (n - 1))));
            sum += taps_[i];
        }
        for (auto& t : taps_) t = static_cast<float>(t / sum);
    }
    lineI_.assign(2 * n, 0);
    lineQ_.assign(2 * n, 0);
    line_ = 0;

    const int lna = std::min(40, std::max(0, gainDb) / 8 * 8);
    const int vga = std::min(62, std::max(0, gainDb - lna) / 2 * 2);
    const uint32_t filter = hackrf_compute_baseband_filter_bw(static_cast<uint32_t>(
        std::max(1750000.0, std::min<double>(bandwidth, hardware * 0.75))));
    if (!(check(hackrf_set_sample_rate(dev_, hardware), "sample rate")
          && check(hackrf_set_baseband_filter_bandwidth(dev_, filter), "bandwidth")
          && check(hackrf_set_amp_enable(dev_, 0), "amp")
          && check(hackrf_set_lna_gain(dev_, lna), "LNA gain")
          && check(hackrf_set_vga_gain(dev_, vga), "VGA gain")))
        return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        rxQueue_.clear();
        rxPos_ = 0;
        skip_ = kDiscard;
        overrun_ = false;
    }
    rxOn_ = check(hackrf_start_rx(dev_, &HackRfDevice::rxCallback, this), "start RX");
    return rxOn_;
}

void HackRfDevice::stopRx() {
    if (dev_ && rxOn_) hackrf_stop_rx(dev_);
    rxOn_ = false;
}

bool HackRfDevice::tune(uint64_t freqHz) {
    if (!check(hackrf_set_freq(dev_, freqHz), "frequency")) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    rxQueue_.clear();
    rxPos_ = 0;
    skip_ = kDiscard;
    return true;
}

bool HackRfDevice::nextByte(int8_t& value, std::unique_lock<std::mutex>& lock, bool& lost) {
    if (rxQueue_.empty() && !ready_.wait_for(lock, kTimeout, [this] { return !rxQueue_.empty(); }))
        return false;
    lost = lost || overrun_;
    overrun_ = false;
    value = rxQueue_.front()[rxPos_];
    if (++rxPos_ >= rxQueue_.front().size()) {
        rxQueue_.pop_front();
        rxPos_ = 0;
    }
    return true;
}

// count пар I/Q: чтение из очереди и прореживание
bool HackRfDevice::fill(int16_t* out, size_t count, bool& lost) {
    if (!rxOn_) return fail("rx: receiver is not running");
    const size_t n = taps_.size();
    std::unique_lock<std::mutex> lock(mutex_);
    for (size_t k = 0; k < count; ++k) {
        for (int step = 0; step < factor_; ++step) {
            int8_t i = 0, q = 0;
            if (!nextByte(i, lock, lost) || !nextByte(q, lock, lost))
                return fail("rx: timeout, is the HackRF still connected?");
            if (factor_ == 1) {
                out[2 * k] = static_cast<int16_t>(i * 256);
                out[2 * k + 1] = static_cast<int16_t>(q * 256);
                continue;
            }
            lineI_[line_] = lineI_[line_ + n] = i * 256.0f;
            lineQ_[line_] = lineQ_[line_ + n] = q * 256.0f;
            line_ = (line_ + 1) % n;
        }
        if (factor_ == 1) continue;
        float i = 0, q = 0;
        for (size_t t = 0; t < n; ++t) {
            i += lineI_[line_ + t] * taps_[t];
            q += lineQ_[line_ + t] * taps_[t];
        }
        out[2 * k] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, i)));
        out[2 * k + 1] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, q)));
    }
    return true;
}

bool HackRfDevice::read(std::vector<int16_t>& iq) {
    bool lost = false;
    return fill(iq.data(), iq.size() / 2, lost);
}

bool HackRfDevice::capture(uint64_t freqHz, std::vector<int16_t>& iq) {
    return tune(freqHz) && read(iq);
}

bool HackRfDevice::readMeta(std::vector<int16_t>& iq, unsigned& count, bool& overrun) {
    overrun = false;
    count = 0;
    if (!fill(iq.data(), iq.size() / 2, overrun)) return false;
    count = static_cast<unsigned>(iq.size() / 2);
    return true;
}

int HackRfDevice::txCallback(hackrf_transfer* t) {
    auto* self = static_cast<HackRfDevice*>(t->tx_ctx);
    std::lock_guard<std::mutex> lock(self->mutex_);
    int filled = 0;
    while (filled < t->valid_length && !self->txQueue_.empty()) {
        const auto& block = self->txQueue_.front();
        const size_t n = std::min(block.size() - self->txPos_, static_cast<size_t>(t->valid_length - filled));
        std::memcpy(t->buffer + filled, block.data() + self->txPos_, n);
        filled += static_cast<int>(n);
        if ((self->txPos_ += n) >= block.size()) {
            self->txQueue_.pop_front();
            self->txPos_ = 0;
        }
    }
    std::memset(t->buffer + filled, 0, t->valid_length - filled);  // данных нет: тишина
    self->space_.notify_one();
    return 0;
}

bool HackRfDevice::startTx(int) {
    if (!dev_) return failTx("device is not connected");
    stopRx();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        txQueue_.clear();
        txPos_ = 0;
    }
    txActive_ = checkTx(hackrf_set_sample_rate(dev_, kTxRate), "tx sample rate")
        && checkTx(hackrf_set_baseband_filter_bandwidth(dev_, 1750000), "tx bandwidth")
        && checkTx(hackrf_set_amp_enable(dev_, 0), "tx amp")
        && checkTx(hackrf_set_txvga_gain(dev_, 0), "tx gain");
    if (txActive_) txActive_ = txOn_ = checkTx(hackrf_start_tx(dev_, &HackRfDevice::txCallback, this), "start TX");
    return txActive_;
}

bool HackRfDevice::setTx(uint64_t freqHz, int gainDb) {
    return checkTx(hackrf_set_freq(dev_, freqHz), "tx frequency")
        && checkTx(hackrf_set_txvga_gain(dev_, static_cast<uint32_t>(std::max(0, std::min(47, gainDb)))), "tx gain");
}

bool HackRfDevice::send(const std::vector<int16_t>& iq) {
    if (!txOn_) return failTx("tx: transmitter is not running");
    std::vector<int8_t> block(iq.size());
    for (size_t k = 0; k < iq.size(); ++k) block[k] = static_cast<int8_t>(iq[k] / 256);
    std::unique_lock<std::mutex> lock(mutex_);
    if (!space_.wait_for(lock, kTimeout, [this] { return txQueue_.size() < kTxBlocks; }))
        return failTx("tx: send timeout");
    txQueue_.push_back(std::move(block));
    return true;
}

void HackRfDevice::stopTx() {
    if (dev_ && txOn_) hackrf_stop_tx(dev_);
    txOn_ = false;
    txActive_ = false;
}
