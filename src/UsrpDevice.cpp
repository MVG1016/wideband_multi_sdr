#include "UsrpDevice.h"
#include <uhd/device.hpp>
#include <uhd/exception.hpp>

namespace {
const double kTimeout = 3.5;
const double kDuplexRate = 30720000;  // общий тактовый генератор при приёме с передачей
const double kSettle = 0.001;         // с, установление после перестройки

// Тактовая частота: rate, умноженная на степень двойки, не выше 61.44 МГц
double masterClock(double rate) {
    double clock = rate;
    while (clock * 2 <= 61.44e6) clock *= 2;
    return clock;
}
}

UsrpDevice::UsrpDevice(std::string args) : args_(std::move(args)) {
    caps_.name = "USRP";
    caps_.fullScale = 32768;
    caps_.format = "sc16";
    caps_.maxRecordMsps = 30.72;
    caps_.sweepRate = 61440000;  // было 30720000
}

std::vector<FoundDevice> UsrpDevice::find() {
    std::vector<FoundDevice> out;
    try {
        for (auto& a : uhd::device::find(uhd::device_addr_t("type=b200"), uhd::device::USRP))
            out.push_back({DeviceKind::Usrp, "USRP " + a.get("product", "B2xx") + " " + a.get("serial", ""),
                           "type=b200,serial=" + a.get("serial", "")});
    } catch (const std::exception&) {
        // нет прав доступа к USB или не найдены образы прошивки
    }
    return out;
}

bool UsrpDevice::guard(bool isTx, const char* what, const std::function<void()>& body) {
    try {
        body();
        return true;
    } catch (const std::exception& e) {
        const std::string text = std::string(what) + ": " + e.what();
        return isTx ? failTx(text) : fail(text);
    }
}

bool UsrpDevice::open() {
    close();
    const bool ok = guard(false, "open", [this] {
        usrp_ = uhd::usrp::multi_usrp::make(args_);
        caps_.name = "USRP " + usrp_->get_mboard_name();
        caps_.rxChannels = static_cast<int>(usrp_->get_rx_num_channels());
        caps_.txChannels = static_cast<int>(usrp_->get_tx_num_channels());
        caps_.rxAntennas = {"RX2", "TX/RX"};
        caps_.rxGainMin = usrp_->get_rx_gain_range(0).start();
        caps_.rxGainMax = usrp_->get_rx_gain_range(0).stop();
        caps_.txGainMin = usrp_->get_tx_gain_range(0).start();
        caps_.txGainMax = usrp_->get_tx_gain_range(0).stop();
    });
    if (!ok) usrp_.reset();
    return ok;
}

void UsrpDevice::close() {
    rxStream_.reset();
    txStream_.reset();
    usrp_.reset();
    txActive_ = false;
}

bool UsrpDevice::startRx(uint32_t sampleRate, uint32_t bandwidth, int gainDb, bool) {
    if (!usrp_) return fail("device is not connected");
    stopRx();
    const std::string antenna = antenna_.empty() ? "RX2" : antenna_;
    if (txActive_ && antenna == "TX/RX" && static_cast<size_t>(rxChannel_) == tx_)
        return fail("the Tx connector is busy transmitting, select Rx");
    std::lock_guard<std::mutex> lock(control_);
    return guard(false, "start RX", [&] {
        const size_t ch = static_cast<size_t>(rxChannel_);
        // во время передачи тактовую частоту менять нельзя
        if (!txActive_) usrp_->set_master_clock_rate(masterClock(sampleRate));
        usrp_->set_rx_rate(sampleRate, ch);
        rate_ = static_cast<uint32_t>(usrp_->get_rx_rate(ch) + 0.5);
        usrp_->set_rx_bandwidth(bandwidth, ch);
        usrp_->set_rx_antenna(antenna, ch);
        usrp_->set_rx_agc(false, ch);
        usrp_->set_rx_gain(gainDb, ch);
        uhd::stream_args_t args("sc16", sampleRate > 40000000 ? "sc12" : "sc16");        args.channels = {ch};
        rxStream_ = usrp_->get_rx_stream(args);
        fresh_ = uhd::time_spec_t(0.0);
        uhd::stream_cmd_t cmd(uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS);
        cmd.stream_now = true;
        rxStream_->issue_stream_cmd(cmd);
    });
}

void UsrpDevice::stopRx() {
    if (!rxStream_) return;
    try {
        rxStream_->issue_stream_cmd(uhd::stream_cmd_t(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS));
        std::vector<int16_t> rest(8192 * 2);
        uhd::rx_metadata_t meta;
        for (int i = 0; i < 1000; ++i)  // вычитываем остаток из очереди
            if (!rxStream_->recv(rest.data(), rest.size() / 2, meta, 0.05)) break;
    } catch (const std::exception&) {
    }
    rxStream_.reset();
}

bool UsrpDevice::tune(uint64_t freqHz) {
    std::lock_guard<std::mutex> lock(control_);
    return guard(false, "frequency", [&] {
        const size_t ch = static_cast<size_t>(rxChannel_);
        usrp_->set_rx_freq(uhd::tune_request_t(static_cast<double>(freqHz)), ch);
        for (int i = 0; i < 1000 && !usrp_->get_rx_sensor("lo_locked", ch).to_bool(); ++i) {}
        fresh_ = usrp_->get_time_now() + uhd::time_spec_t(kSettle);
    });
}

// Один вызов recv. Старые отсчёты отбрасываются по метке времени.
size_t UsrpDevice::receive(int16_t* out, size_t count, uhd::rx_metadata_t& meta) {
    const size_t got = rxStream_->recv(out, count, meta, kTimeout);
    if (meta.has_time_spec && meta.time_spec < fresh_) return 0;
    return got;
}

bool UsrpDevice::read(std::vector<int16_t>& iq) {
    if (!rxStream_) return fail("rx: receiver is not running");
    const size_t total = iq.size() / 2;
    size_t filled = 0;
    int overflows = 0;
    std::string problem;
    const bool ok = guard(false, "rx", [&] {
        const auto deadline = usrp_->get_time_now() + uhd::time_spec_t(kTimeout);
        uhd::rx_metadata_t meta;
        int calls = 0;
        while (filled < total && problem.empty()) {
            const size_t got = receive(iq.data() + 2 * filled, total - filled, meta);
            if (meta.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW) {
                filled = 0;  // разрыв в данных: блок набираем заново
                if (++overflows > 1000) problem = "the computer cannot keep up with the data";
            } else if (meta.error_code != uhd::rx_metadata_t::ERROR_CODE_NONE) {
                problem = meta.strerror();
            } else {
                filled += got;
            }
            if (++calls % 256 == 0 && usrp_->get_time_now() > deadline) problem = "timeout";
        }
    });
    if (!ok) return false;
    return problem.empty() || fail("rx: " + problem);
}

bool UsrpDevice::capture(uint64_t freqHz, std::vector<int16_t>& iq) {
    return tune(freqHz) && read(iq);
}

bool UsrpDevice::readMeta(std::vector<int16_t>& iq, unsigned& count, bool& overrun) {
    if (!rxStream_) return fail("rx: receiver is not running");
    uhd::rx_metadata_t meta;
    size_t got = 0;
    if (!guard(false, "rx", [&] { got = receive(iq.data(), iq.size() / 2, meta); })) return false;
    count = static_cast<unsigned>(got);
    overrun = meta.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW;
    if (overrun || meta.error_code == uhd::rx_metadata_t::ERROR_CODE_NONE) return true;
    return fail("rx: " + meta.strerror());
}

bool UsrpDevice::startTx(int channel) {
    if (!usrp_) return failTx("device is not connected");
    stopRx();
    std::lock_guard<std::mutex> lock(control_);
    tx_ = static_cast<size_t>(channel);
    txActive_ = guard(true, "start TX", [this] {
        usrp_->set_master_clock_rate(kDuplexRate);
        usrp_->set_tx_rate(kDuplexRate, tx_);
        usrp_->set_tx_gain(usrp_->get_tx_gain_range(tx_).start(), tx_);
        usrp_->set_tx_bandwidth(1500000, tx_);
        usrp_->set_tx_antenna("TX/RX", tx_);
        uhd::stream_args_t args("sc16", "sc16");
        args.channels = {tx_};
        txStream_ = usrp_->get_tx_stream(args);
        burstStart_ = true;
    });
    return txActive_;
}

bool UsrpDevice::setTx(uint64_t freqHz, int gainDb) {
    std::lock_guard<std::mutex> lock(control_);
    return guard(true, "tx tune", [&] {
        usrp_->set_tx_freq(uhd::tune_request_t(static_cast<double>(freqHz)), tx_);
        usrp_->set_tx_gain(gainDb, tx_);
    });
}

bool UsrpDevice::send(const std::vector<int16_t>& iq) {
    if (!txStream_) return failTx("tx: transmitter is not running");
    bool complete = false;
    if (!guard(true, "tx", [&] {
            uhd::tx_metadata_t meta;
            meta.start_of_burst = burstStart_;
            burstStart_ = false;
            complete = txStream_->send(iq.data(), iq.size() / 2, meta, kTimeout) == iq.size() / 2;
        }))
        return false;
    return complete || failTx("tx: send timeout");
}

void UsrpDevice::stopTx() {
    if (txStream_) {
        try {
            uhd::tx_metadata_t meta;
            meta.end_of_burst = true;
            const int16_t zero[2] = {0, 0};
            txStream_->send(zero, 0, meta, 0.1);
        } catch (const std::exception&) {
        }
        txStream_.reset();
    }
    txActive_ = false;
}
