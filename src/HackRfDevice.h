#pragma once
#include "SdrDevice.h"
#include <hackrf.h>
#include <condition_variable>
#include <deque>
#include <mutex>

// HackRF One через libhackrf. Полудуплекс: приём и передача только по очереди.
// Плата не работает ниже 2 MS/s и отдаёт 8 бит, поэтому для малых скоростей приём
// идёт быстрее и прореживается здесь же; наружу выдаётся int16.
class HackRfDevice : public SdrDevice {
public:
    explicit HackRfDevice(std::string serial);
    ~HackRfDevice() override { close(); }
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
    static int rxCallback(hackrf_transfer* transfer);
    static int txCallback(hackrf_transfer* transfer);
    bool check(int status, const char* what);
    bool checkTx(int status, const char* what);
    bool fill(int16_t* out, size_t count, bool& lost);
    bool nextByte(int8_t& value, std::unique_lock<std::mutex>& lock, bool& lost);

    std::string serial_;
    hackrf_device* dev_ = nullptr;
    bool rxOn_ = false, txOn_ = false;
    uint32_t rate_ = 0;

    std::mutex mutex_;                        // очереди между USB и рабочим потоком
    std::condition_variable ready_, space_;
    std::deque<std::vector<int8_t>> rxQueue_, txQueue_;
    size_t rxPos_ = 0, txPos_ = 0, skip_ = 0; // позиция в первом блоке, сколько байт отбросить
    bool overrun_ = false;

    int factor_ = 1;                          // во сколько раз прореживаем
    std::vector<float> taps_, lineI_, lineQ_;
    size_t line_ = 0;
};
