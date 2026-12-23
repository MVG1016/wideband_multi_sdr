#pragma once
#include "SdrDevice.h"
#include <uhd/usrp/multi_usrp.hpp>
#include <functional>
#include <mutex>

// USRP серии B2xx (B205mini, B200, B210) через UHD. Исключения UHD наружу не выходят.
class UsrpDevice : public SdrDevice {
public:
    explicit UsrpDevice(std::string args);
    ~UsrpDevice() override { close(); }
    static std::vector<FoundDevice> find();

    bool open() override;
    void close() override;
    bool startRx(uint32_t sampleRate, uint32_t bandwidth, int gainDb, bool meta) override;
    void stopRx() override;
    bool tune(uint64_t freqHz) override;
    bool read(std::vector<int16_t>& iq) override;
    bool capture(uint64_t freqHz, std::vector<int16_t>& iq) override;
    bool readMeta(std::vector<int16_t>& iq, unsigned& count, bool& overrun) override;
    uint32_t rxRate() const override { return rate_; }
    bool startTx(int channel) override;
    bool setTx(uint64_t freqHz, int gainDb) override;
    bool send(const std::vector<int16_t>& iq) override;
    void stopTx() override;

private:
    bool guard(bool isTx, const char* what, const std::function<void()>& body);
    size_t receive(int16_t* out, size_t count, uhd::rx_metadata_t& meta);
    std::string args_;
    uhd::usrp::multi_usrp::sptr usrp_;
    uhd::rx_streamer::sptr rxStream_;
    uhd::tx_streamer::sptr txStream_;
    uhd::time_spec_t fresh_;       // отсчёты раньше этого времени приняты до перестройки
    uint32_t rate_ = 0;
    size_t tx_ = 0;
    bool burstStart_ = true;
    std::mutex control_;           // управление из потоков приёма и передачи по очереди
};
