#pragma once
#include "SdrDevice.h"
#include <libbladeRF.h>
#include <map>
#include <mutex>

class BladeRfDevice : public SdrDevice {
public:
    explicit BladeRfDevice(std::string serial);
    ~BladeRfDevice() override { close(); }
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
    bool check(int status, const char* what);
    bool checkTx(int status, const char* what);
    std::string serial_;
    bladerf* dev_ = nullptr;
    bladerf_channel rx_ = BLADERF_CHANNEL_RX(0), tx_ = BLADERF_CHANNEL_TX(0);
    uint32_t rate_ = 0;
    std::map<uint64_t, bladerf_quick_tune> profiles_;  // сохранённые настройки частот
    std::mutex setup_;                                 // настройка потоков по очереди
};
