#pragma once
#include "Recorder.h"
#include "FmRadio.h"
#include "TxPanel.h"
#include "SpectrumWidget.h"
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <memory>
#include <thread>

class MainWindow : public QWidget {
public:
    MainWindow();
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void connectDevice();
    void configureFor(const DeviceCaps& caps);
    void prepareRx();
    ScanReport reporter();
    void startScan();
    void startSpectrum();
    void startRecord();
    void startFm();
    void journal(const QString& text);
    static QString dataDir();
    static std::filesystem::path dataPath(const char* folder);
    void persist(bool save);                 // настройки окна: записать или прочитать
    QCheckBox* smooth_ = nullptr;
    QComboBox* mode_ = nullptr;
    QDoubleSpinBox *station_ = nullptr, *markAt_ = nullptr;
    QSlider* volume_ = nullptr;
    FmControls fm_;
    QPushButton* listen_ = nullptr;
    void startTransmit();
    void stopWorker();
    void setBusy(bool busy);
    void updateButtons();
    void setStatus(const QString& text);
    void stopTransmit();
    void transmitFinished(bool ok);
    std::thread txWorker_;
    std::atomic<bool> txCancel_{false};
    unsigned run_ = 0, txRun_ = 0;
    bool connected_ = false, rxBusy_ = false, txBusy_ = false;
    bool live_on_ = false, recording_ = false, scanning_ = false;
    void finished(bool ok);

    QPushButton *connect_, *scan_, *live_, *stop_;
    QDoubleSpinBox *from_, *to_, *step_, *gain_, *offset_, *depth_, *recFreq_ = nullptr, *recRate_ = nullptr,
                   *recTime_ = nullptr;
    QPushButton* record_ = nullptr;
    TxPanel* tx_ = nullptr;
    QSlider *low_, *high_;
    QLabel* status_;
    QComboBox* channel_;
    QFormLayout* rxForm_ = nullptr;
    QCheckBox *peak_, *hold_, *quick_;
    QPlainTextEdit* log_;
    SpectrumWidget* plot_;
    std::unique_ptr<SdrDevice> device_;
    QComboBox* antenna_ = nullptr;
    QComboBox *resolution_ = nullptr, *averaging_ = nullptr;
    QLabel* antennaLabel_ = nullptr;
    bool opened_ = false;         // в этом запуске плата уже открывалась
    void restartAndConnect();
    QString deviceName_, txFault_;   // ошибка TX остаётся в строке статуса
    std::thread worker_;
    std::atomic<bool> cancel_{false};
};
