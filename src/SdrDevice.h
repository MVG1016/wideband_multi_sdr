#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Что умеет подключённое устройство. По этим данным настраиваются окно и обработка.
struct DeviceCaps {
    std::string name;
    int rxChannels = 1, txChannels = 1;
    std::vector<std::string> rxAntennas;       // пусто: выбирать порт не нужно
    double rxMinMHz = 70, rxMaxMHz = 6000, txMinMHz = 70, txMaxMHz = 6000;
    double rxGainMin = 0, rxGainMax = 60, txGainMin = 0, txGainMax = 60;
    double maxRecordMsps = 40;
    uint32_t sweepRate = 30720000;             // скорость спектра без передачи
    double fullScale = 2048;                   // амплитуда int16, равная 0 dBFS
    std::string format = "sc16q11";            // расширение файла записи
    bool quickTune = false;
    bool fullDuplex = true;                    // можно принимать во время передачи
    double sweepSpan = 1.0;                    // доля обычной ширины куска в спектре
    double sweepSpanFast = 1.0;                // то же без сглаживания
};

// Общий интерфейс SDR. Методы возвращают false, текст ошибки в lastError() / txError().
class SdrDevice {
public:
    virtual ~SdrDevice() = default;
    virtual bool open() = 0;
    virtual void close() = 0;
    const DeviceCaps& caps() const { return caps_; }

    void setChannel(int index) { rxChannel_ = index; }          // с нуля
    void setAntenna(const std::string& name) { antenna_ = name; }
    void setQuickTune(bool on) { quick_ = on; }

    virtual bool startRx(uint32_t sampleRate, uint32_t bandwidth, int gainDb, bool meta = false) = 0;
    virtual void stopRx() = 0;
    virtual bool tune(uint64_t freqHz) = 0;
    virtual bool read(std::vector<int16_t>& iq) = 0;            // заполняет весь буфер I/Q
    virtual bool capture(uint64_t freqHz, std::vector<int16_t>& iq) = 0;  // перестройка + свежие данные
    virtual bool readMeta(std::vector<int16_t>& iq, unsigned& count, bool& overrun) = 0;
    virtual uint32_t rxRate() const = 0;                        // фактическая скорость приёма

    // Вызывать, когда приём остановлен
    virtual bool startTx(int channel) = 0;
    virtual bool setTx(uint64_t freqHz, int gainDb) = 0;
    virtual bool send(const std::vector<int16_t>& iq) = 0;
    virtual void stopTx() = 0;

    bool txActive() const { return txActive_; }
    // true, только если отказала сама плата (а не диск или звук)
    bool rxFailed() const { return rxFailed_; }
    void clearError() { rxFailed_ = false; error_.clear(); }
    const std::string& lastError() const { return error_; }
    const std::string& txError() const { return txError_; }

protected:
    bool fail(const std::string& text) { error_ = text; rxFailed_ = true; return false; }
    bool failTx(const std::string& text) { txError_ = text; return false; }

    DeviceCaps caps_;
    int rxChannel_ = 0;
    std::string antenna_;
    bool quick_ = true;
    std::atomic<bool> txActive_{false}, rxFailed_{false};

private:
    std::string error_, txError_;   // раздельно: приём и передача в разных потоках
};

enum class DeviceKind { BladeRf, Usrp, HackRf };

struct FoundDevice {
    DeviceKind kind = DeviceKind::BladeRf;
    std::string label, id;
};

std::vector<FoundDevice> findDevices();
std::unique_ptr<SdrDevice> makeDevice(const FoundDevice& found);
