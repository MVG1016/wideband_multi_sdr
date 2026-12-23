#include "MainWindow.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QInputDialog>
#include <QProcess>
#include <QTimer>
#include <cstdlib>
#include <QSettings>
#include <QStandardPaths>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

MainWindow::MainWindow() {
    setWindowTitle("SDR");
    auto spin = [](double value, double min, double max, int decimals = 3) {
        auto box = new QDoubleSpinBox;
        box->setDecimals(decimals);
        box->setRange(min, max);
        box->setValue(value);
        return box;
    };
    auto slider = [](int value) {
        auto bar = new QSlider(Qt::Horizontal);
        bar->setRange(-160, 20);
        bar->setValue(value);
        return bar;
    };
    connect_ = new QPushButton("Connect");
    scan_ = new QPushButton("Scan to CSV");
    live_ = new QPushButton("Start");
    stop_ = new QPushButton("Stop");
    record_ = new QPushButton("Record IQ");
    status_ = new QLabel("Not connected");
    channel_ = new QComboBox;
    channel_->addItems({"RX1"});
    antenna_ = new QComboBox;
    resolution_ = new QComboBox;
    resolution_->addItem("Coarse (faster)", 1024);
    resolution_->addItem("Normal", 2048);
    resolution_->addItem("High", 4096);
    resolution_->setCurrentIndex(1);
    averaging_ = new QComboBox;
    averaging_->addItem("Low (faster)", 4);
    averaging_->addItem("Normal", 16);
    averaging_->addItem("High (more accurate)", 64);
    averaging_->setCurrentIndex(1);
    antennaLabel_ = new QLabel("RX connector");
    peak_ = new QCheckBox("Peak Search");
    hold_ = new QCheckBox("Max Hold");
    quick_ = new QCheckBox("Quick tune");
    quick_->setChecked(true);
    from_ = spin(400, 1, 6000);     // до подключения пределы самые широкие,
    to_ = spin(700, 1, 6000);       // чтобы сохранённые значения не обрезались
    step_ = spin(1, 0.01, 100);
    gain_ = spin(30, 0, 102, 0);
    offset_ = spin(0, -200, 200);
    low_ = slider(-100);
    high_ = slider(-20);
    depth_ = spin(200, 10, 1000, 0);
    recFreq_ = spin(100, 1, 6000);
    recRate_ = spin(2, 0.6, 40);
    recTime_ = spin(5, 0.1, 3600);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(5000);
    log_->setMaximumHeight(110);
    plot_ = new SpectrumWidget;
    tx_ = new TxPanel;

    // секция приёма
    auto rx = new QGroupBox("Receive");
    auto form = new QFormLayout(rx);
    rxForm_ = form;
    auto header = [form](const char* text) {
        form->addRow(new QLabel(QString("<b>%1</b>").arg(text)));
    };
    auto pair = [form](QWidget* a, QWidget* b) {
        auto row = new QHBoxLayout;
        row->addWidget(a);
        row->addWidget(b);
        form->addRow(row);
    };
    form->addRow("Channel", channel_);
    form->addRow(antennaLabel_, antenna_);
    antennaLabel_->hide();
    antenna_->hide();
    form->addRow("From, MHz", from_);
    form->addRow("To, MHz", to_);
    form->addRow("Gain, dB", gain_);
    pair(live_, stop_);
    pair(peak_, hold_);
    form->addRow(quick_);
    form->addRow("Resolution", resolution_);
    form->addRow("Averaging", averaging_);
    smooth_ = new QCheckBox("Spectrum smoothing");
    smooth_->setChecked(true);
    connect(smooth_, &QCheckBox::toggled, this, [](bool on) { g_smooth = on; });
    form->addRow(smooth_);
    form->addRow("dBm correction", offset_);
    auto markAt = markAt_ = spin(100, 1, 6000);
    auto markRow = new QHBoxLayout;
    markRow->addWidget(markAt, 1);
    for (int i = 0; i < 2; ++i) {
        auto button = new QPushButton(QString("M%1").arg(i + 1));
        button->setFixedWidth(40);
        markRow->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, markAt, i] {
            if (!plot_->setMarker(i, markAt->value()))
                setStatus("Error: frequency is outside the spectrum range or there is no data");
        });
    }
    form->addRow("Marker, MHz", markRow);
    header("Waterfall");
    for (auto [text, bar] : {std::pair{"Color: min", low_}, {"Color: max", high_}}) {
        auto value = new QLabel(QString::number(bar->value()));
        value->setMinimumWidth(36);
        connect(bar, &QSlider::valueChanged, value, qOverload<int>(&QLabel::setNum));
        auto row = new QHBoxLayout;
        row->addWidget(bar, 1);
        row->addWidget(value);
        form->addRow(text, row);
    }
    form->addRow("Rows", depth_);
    header("Radio");
    mode_ = new QComboBox;
    mode_->addItems({"WFM", "NFM", "AM", "USB", "LSB"});  // порядок как в DemodMode
    station_ = spin(100, 1, 6000, 4);                     // 4 знака: шаг 100 Гц для SSB
    station_->setSingleStep(0.1);
    volume_ = new QSlider(Qt::Horizontal);
    volume_->setRange(0, 100);
    volume_->setValue(50);
    listen_ = new QPushButton("Listen");
    form->addRow("Mode", mode_);
    form->addRow("Station, MHz", station_);
    form->addRow("Volume", volume_);
    form->addRow(listen_);
    connect(mode_, &QComboBox::currentIndexChanged, this, [this](int i) {
        fm_.mode = static_cast<DemodMode>(i);
        const double steps[] = {0.1, 0.0125, 0.005, 0.0001, 0.0001};
        station_->setSingleStep(steps[i]);
    });
    connect(station_, &QDoubleSpinBox::valueChanged, this, [this](double v) { fm_.mhz = v; });
    connect(volume_, &QSlider::valueChanged, this, [this](int v) { fm_.volume = v; });
    connect(listen_, &QPushButton::clicked, this, [this] { startFm(); });
    header("Scan to file");
    form->addRow("Step, MHz", step_);
    form->addRow(scan_);
    header("Record IQ");
    form->addRow("Frequency, MHz", recFreq_);
    form->addRow("MS/s", recRate_);
    form->addRow("Seconds", recTime_);
    form->addRow(record_);

    auto side = new QWidget;
    auto column = new QVBoxLayout(side);
    column->addWidget(rx);
    column->addWidget(tx_);
    column->addStretch();
    rx->setFixedWidth(300);
    auto scroll = new QScrollArea;
    scroll->setWidget(side);
    scroll->setWidgetResizable(true);
    scroll->setFixedWidth(345);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto top = new QHBoxLayout;
    top->addWidget(connect_);
    top->addWidget(status_, 1);
    auto left = new QVBoxLayout;
    left->addLayout(top);
    left->addWidget(plot_, 1);
    left->addWidget(log_);
    auto outer = new QHBoxLayout(this);
    outer->addLayout(left, 1);
    outer->addWidget(scroll);

    connect(connect_, &QPushButton::clicked, this, [this] { connectDevice(); });
    connect(scan_, &QPushButton::clicked, this, [this] { startScan(); });
    connect(live_, &QPushButton::clicked, this, [this] { txFault_.clear(); startSpectrum(); });
    connect(stop_, &QPushButton::clicked, this, [this] { journal("Stop pressed (receive)"); cancel_ = true; });
    connect(record_, &QPushButton::clicked, this, [this] { startRecord(); });
    connect(tx_->start, &QPushButton::clicked, this, [this] { startTransmit(); });
    connect(tx_->stop, &QPushButton::clicked, this, [this] { journal("Stop transmit pressed"); txCancel_ = true; });
    auto levels = [this] { plot_->setLevels(gain_->value(), offset_->value()); };
    // поправка дБм своя для каждой платы
    connect(offset_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (!deviceName_.isEmpty()) QSettings("bladerf", "bladerf").setValue("offset/" + deviceName_, v);
    });
    connect(gain_, &QDoubleSpinBox::valueChanged, this, levels);
    connect(offset_, &QDoubleSpinBox::valueChanged, this, levels);
    connect(peak_, &QCheckBox::toggled, this, [this](bool on) { plot_->setPeakSearch(on); });
    connect(hold_, &QCheckBox::toggled, this, [this](bool on) { plot_->setMaxHold(on); });
    auto colors = [this] { plot_->setColorRange(low_->value(), high_->value()); };
    connect(low_, &QSlider::valueChanged, this, colors);
    connect(high_, &QSlider::valueChanged, this, colors);
    connect(depth_, &QDoubleSpinBox::valueChanged, this,
            [this](double rows) { plot_->setDepth(static_cast<int>(rows)); });
    updateButtons();
    journal("=== Program started. Logs, CSV and IQ records: " + dataDir() + " ===");
    resize(1350, 820);
    persist(false);  // после всех connect, чтобы значения дошли до обработчиков
    // после перезапуска подключаемся сами; пауза, чтобы старый процесс освободил USB
    if (QCoreApplication::arguments().contains("--connect"))
        QTimer::singleShot(1000, this, [this] { connectDevice(); });
}

// Зелёный: успех, красный: ошибка
void MainWindow::setStatus(const QString& text) {
    status_->setText(text);
    const QString style = text.startsWith("Success") ? "color: #1a9c2f; font-weight: bold;"
                        : text.startsWith("Error") ? "color: #d32f2f; font-weight: bold;" : "";
    if (status_->styleSheet() != style) status_->setStyleSheet(style);
}

MainWindow::~MainWindow() {
    journal("=== Program closed ===");
    stopWorker();
    stopTransmit();
    if (device_ && device_->rxFailed()) device_.release();  // отказавшую плату не трогаем
}

// После смены платы библиотеки USB могут уронить программу, поэтому новое
// подключение делается в новом процессе. Старая плата намеренно не закрывается:
// обращение к уже отключённой плате тоже может привести к падению.
void MainWindow::restartAndConnect() {
    journal("Restarting the program to connect again");
    persist(true);  // _Exit ниже не вызывает closeEvent
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--connect"})) {
        setStatus("Error: failed to restart the program");
        return;
    }
    std::_Exit(0);
}

void MainWindow::connectDevice() {
    if (opened_) {
        restartAndConnect();
        return;
    }
    setStatus("Searching for devices...");
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    device_.reset();  // открытую плату поиск может не увидеть
    connected_ = false;
    const std::vector<FoundDevice> found = findDevices();
    int chosen = found.empty() ? -1 : 0;
    if (found.size() > 1) {
        QStringList names;
        for (const auto& d : found) names << QString::fromStdString(d.label);
        bool accepted = false;
        const QString name = QInputDialog::getItem(this, "Select device", "Several SDRs found:",
                                                   names, 0, false, &accepted);
        chosen = accepted ? names.indexOf(name) : -1;
    }
    if (chosen >= 0) {
        device_ = makeDevice(found[chosen]);
        connected_ = device_->open();
    }
    if (connected_) {
        opened_ = true;
        configureFor(device_->caps());
        setStatus("Success: " + deviceName_ + " connected");
    } else {
        setStatus(found.empty() ? QString("Error: no SDR found")
                  : device_     ? "Error: " + QString::fromStdString(device_->lastError())
                                : QString("Connection cancelled"));
    }
    journal(status_->text());
    updateButtons();
}

void MainWindow::configureFor(const DeviceCaps& caps) {
    deviceName_ = QString::fromStdString(caps.name);
    setWindowTitle(deviceName_);
    channel_->clear();
    for (int i = 0; i < caps.rxChannels; ++i) channel_->addItem(QString("RX%1").arg(i + 1));
    antenna_->clear();
    // подписи как на корпусе; имя порта для UHD хранится в данных пункта
    for (const auto& a : caps.rxAntennas)
        antenna_->addItem(a == "RX2" ? "Rx (receive only)" : "Tx (shared with transmit)",
                          QString::fromStdString(a));
    // выбирать канал есть смысл, только когда их несколько
    channel_->setVisible(caps.rxChannels > 1);
    rxForm_->labelForField(channel_)->setVisible(caps.rxChannels > 1);
    antenna_->setVisible(!caps.rxAntennas.empty());
    antennaLabel_->setVisible(!caps.rxAntennas.empty());
    for (auto box : {from_, to_, recFreq_, station_}) box->setRange(caps.rxMinMHz, caps.rxMaxMHz);
    gain_->setRange(caps.rxGainMin, caps.rxGainMax);
    recRate_->setMaximum(caps.maxRecordMsps);
    quick_->setVisible(caps.quickTune);
    tx_->configure(caps);
    const QSettings saved("bladerf", "bladerf");
    const int channel = saved.value("ui/channel", 0).toInt();
    if (channel >= 0 && channel < channel_->count()) channel_->setCurrentIndex(channel);
    const int port = antenna_->findData(saved.value("ui/antenna"));
    if (port >= 0) antenna_->setCurrentIndex(port);
    offset_->setValue(QSettings("bladerf", "bladerf").value("offset/" + deviceName_, 0).toDouble());
    plot_->clear();
}

// Общая настройка приёма перед запуском рабочего потока
void MainWindow::prepareRx() {
    device_->clearError();
    device_->setChannel(channel_->currentIndex());
    device_->setAntenna(antenna_->currentData().toString().toStdString());
    device_->setQuickTune(quick_->isChecked());
}

ScanReport MainWindow::reporter() {
    return [this](const std::wstring& line) {
        QMetaObject::invokeMethod(this, [this, line] { journal(QString::fromStdWString(line)); },
                                  Qt::QueuedConnection);
    };
}

void MainWindow::setBusy(bool busy) {
    rxBusy_ = busy;
    if (!busy) live_on_ = recording_ = scanning_ = false;
    updateButtons();
}

void MainWindow::updateButtons() {
    connect_->setEnabled(!rxBusy_ && !txBusy_);
    antenna_->setEnabled(!rxBusy_);
    resolution_->setEnabled(!rxBusy_);
    averaging_->setEnabled(!rxBusy_);
    scan_->setEnabled(connected_ && !rxBusy_);
    live_->setEnabled(connected_ && !rxBusy_);
    record_->setEnabled(connected_ && !rxBusy_ && !txBusy_);
    stop_->setEnabled(rxBusy_);
    if (device_ && !device_->caps().fullDuplex && txBusy_)
        for (auto button : {scan_, live_, record_}) button->setEnabled(false);
    listen_->setEnabled(connected_ && !rxBusy_ && !txBusy_);
    tx_->start->setEnabled(connected_ && !txBusy_ && !recording_ && !scanning_);
    tx_->stop->setEnabled(txBusy_);
    for (auto box : {from_, to_, step_, gain_, recFreq_, recRate_, recTime_})
        box->setEnabled(!rxBusy_);
    channel_->setEnabled(!rxBusy_);
    quick_->setEnabled(!rxBusy_);
}

void MainWindow::stopWorker() {
    ++run_;
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

void MainWindow::finished(bool ok) {
    setBusy(false);
    if (ok) {
        setStatus(txFault_.isEmpty() ? QString("Done") : txFault_);
        return;
    }
    if (!device_->rxFailed()) {  // диск или звук: плата исправна, передачу не трогаем
        setStatus("Error: see the log for details");
        journal(status_->text());
        return;
    }
    setStatus("Error: " + QString::fromStdString(device_->lastError()));
    journal(status_->text());
    stopTransmit();  // нельзя закрывать плату, пока поток передачи работает
    connected_ = false;  // закроется при перезапуске по кнопке «Подключить»
    updateButtons();
}

void MainWindow::startScan() {
    const ScanSettings s{from_->value(), to_->value(), step_->value(),
                         static_cast<int>(gain_->value()),
                         averaging_->currentData().toInt() / 4};
    if (s.startMHz > s.stopMHz) {
        setStatus("Error: range start is above range end");
        return;
    }
    journal(QString("Scan: %1-%2 MHz, step %3, RX%4").arg(s.startMHz).arg(s.stopMHz).arg(s.stepMHz).arg(channel_->currentIndex() + 1));
    stopWorker();
    cancel_ = false;
    scanning_ = true;
    setBusy(true);
    setStatus("Scanning...");
    prepareRx();
    const std::filesystem::path dir =
        dataPath("logs");
    worker_ = std::thread([this, s, dir, run = run_] {
        const bool ok = runScan(*device_, s, dir, cancel_, reporter());
        QMetaObject::invokeMethod(this, [this, ok, run] { if (run == run_) finished(ok); }, Qt::QueuedConnection);
    });
}

void MainWindow::startSpectrum() {
    const double start = from_->value(), end = to_->value();
    const int gain = static_cast<int>(gain_->value());
    if (end - start < 0.1) {
        setStatus("Error: \"To\" must be at least 0.1 MHz above \"From\"");
        return;
    }
    journal(QString("Spectrum: %1-%2 MHz, gain %3, RX%4").arg(start).arg(end).arg(gain).arg(channel_->currentIndex() + 1));
    stopWorker();
    cancel_ = false;
    live_on_ = true;
    setBusy(true);
    setStatus("Starting receiver...");
    prepareRx();
    plot_->clear();
    const int fft = resolution_->currentData().toInt(), averages = averaging_->currentData().toInt();
    worker_ = std::thread([this, start, end, gain, fft, averages, run = run_] {
        const bool ok = runSpectrum(*device_, start, end, gain, fft, averages, cancel_, [this](const SpectrumFrame& f) {
            QMetaObject::invokeMethod(this, [this, f] {
                plot_->setFrame(f);
                setStatus(txFault_.isEmpty() ? QString("Real-time spectrum") : txFault_);
            }, Qt::QueuedConnection);
        });
        QMetaObject::invokeMethod(this, [this, ok, run] { if (run == run_) finished(ok); }, Qt::QueuedConnection);
    });
}

void MainWindow::startRecord() {
    const RecordSettings s{recFreq_->value(), recRate_->value(), recTime_->value(),
                           static_cast<int>(gain_->value())};
    journal(QString("IQ recording: %1 MHz, %2 MS/s, %3 s, gain %4, RX%5").arg(s.centerMHz).arg(s.rateMsps).arg(s.seconds).arg(s.gainDb).arg(channel_->currentIndex() + 1));
    stopWorker();
    cancel_ = false;
    recording_ = true;
    setBusy(true);
    setStatus("Recording IQ...");
    prepareRx();
    const std::filesystem::path dir =
        dataPath("records");
    worker_ = std::thread([this, s, dir, run = run_] {
        const bool ok = runRecord(*device_, s, dir, cancel_, reporter());
        QMetaObject::invokeMethod(this, [this, ok, run] { if (run == run_) finished(ok); }, Qt::QueuedConnection);
    });
}

void MainWindow::startTransmit() {
    const TxSettings s = tx_->settings();
    if (s.sweep && s.startMHz > s.stopMHz) {
        setStatus("Error: sweep start frequency is above the end frequency");
        return;
    }
    journal(QString("Transmit TX%1: %2 MHz%3, gain %4").arg(s.channel + 1).arg(s.startMHz).arg(s.sweep ? QString(" - %1 MHz, step %2, %3 ms").arg(s.stopMHz).arg(s.stepMHz).arg(s.dwellMs) : QString()).arg(s.sweep ? QString("%1..%2").arg(s.startGain).arg(s.stopGain) : QString::number(s.startGain)));
    stopTransmit();
    txFault_.clear();
    // порт TX/RX во время передачи занят ею
    if (antenna_->currentData().toString() == "TX/RX") {
        antenna_->setCurrentIndex(antenna_->findData("RX2"));
        journal("Receive switched to the Rx connector: Tx is busy transmitting");
    }
    // полудуплекс: на время передачи приём останавливается и сам не возобновляется
    if (!device_->caps().fullDuplex && rxBusy_) {
        stopWorker();
        setBusy(false);
        journal("Receiving stopped: this device cannot receive while transmitting");
    }
    const bool resume = live_on_;  // спектр перезапустим уже в дуплексном режиме
    if (resume) { stopWorker(); setBusy(false); }
    if (!device_->startTx(s.channel)) {
        txFault_ = "Error (TX): " + QString::fromStdString(device_->txError());
        setStatus(txFault_);
        journal(txFault_);
        device_->stopTx();
    } else {
        txCancel_ = false;
        txBusy_ = true;
        txWorker_ = std::thread([this, s, run = txRun_] {
            const bool ok = runTransmit(*device_, s, txCancel_, reporter());
            QMetaObject::invokeMethod(this, [this, ok, run] { if (run == txRun_) transmitFinished(ok); },
                                      Qt::QueuedConnection);
        });
    }
    updateButtons();
    if (resume) startSpectrum();
}

void MainWindow::stopTransmit() {
    ++txRun_;
    txCancel_ = true;
    if (txWorker_.joinable()) txWorker_.join();
    txBusy_ = false;
}

void MainWindow::transmitFinished(bool ok) {
    txBusy_ = false;
    if (!ok) {
        txFault_ = "Error (TX): " + QString::fromStdString(device_->txError());
        setStatus(txFault_);
        journal(txFault_);
    }
    else journal("Transmission stopped");
    updateButtons();
}

void MainWindow::startFm() {
    const int gain = static_cast<int>(gain_->value());
    journal(QString("Radio %1: %2 MHz, gain %3, RX%4").arg(mode_->currentText()).arg(fm_.mhz.load(), 0, 'f', 4).arg(gain).arg(channel_->currentIndex() + 1));
    stopWorker();
    cancel_ = false;
    recording_ = true;  // как и запись, несовместимо с передачей
    setBusy(true);
    setStatus("Listening (press Stop to end)");
    prepareRx();
    worker_ = std::thread([this, gain, run = run_] {
        const bool ok = runFm(*device_, gain, fm_, cancel_, reporter());
        QMetaObject::invokeMethod(this, [this, ok, run] { if (run == run_) finished(ok); },
                                  Qt::QueuedConnection);
    });
}

QString MainWindow::dataDir() {
    QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documents.isEmpty()) documents = QDir::homePath();
    return documents + "/bladerf";
}

// Qt -> std::filesystem: в Windows через UTF-16, в Linux через UTF-8
std::filesystem::path MainWindow::dataPath(const char* folder) {
    const QString dir = dataDir() + "/" + folder;
#ifdef _WIN32
    return std::filesystem::path(dir.toStdWString());
#else
    return std::filesystem::path(dir.toStdString());
#endif
}

void MainWindow::closeEvent(QCloseEvent* event) {
    persist(true);
    QWidget::closeEvent(event);
}

void MainWindow::persist(bool save) {
    QSettings s("bladerf", "bladerf");
    auto spin = [&](const char* key, QDoubleSpinBox* box) {
        if (save) s.setValue(key, box->value());
        else box->setValue(s.value(key, box->value()).toDouble());
    };
    auto slider = [&](const char* key, QSlider* bar) {
        if (save) s.setValue(key, bar->value());
        else bar->setValue(s.value(key, bar->value()).toInt());
    };
    auto check = [&](const char* key, QCheckBox* box) {
        if (save) s.setValue(key, box->isChecked());
        else box->setChecked(s.value(key, box->isChecked()).toBool());
    };
    auto combo = [&](const char* key, QComboBox* box) {
        if (save) { s.setValue(key, box->currentIndex()); return; }
        const int i = s.value(key, box->currentIndex()).toInt();
        if (i >= 0 && i < box->count()) box->setCurrentIndex(i);
    };
    if (save) s.setValue("ui/geometry", saveGeometry());
    else restoreGeometry(s.value("ui/geometry").toByteArray());
    spin("ui/from", from_);
    spin("ui/to", to_);
    spin("ui/step", step_);
    spin("ui/gain", gain_);
    spin("ui/marker", markAt_);
    spin("ui/rows", depth_);
    spin("ui/station", station_);
    spin("ui/recordFrequency", recFreq_);
    spin("ui/recordRate", recRate_);
    spin("ui/recordSeconds", recTime_);
    slider("ui/colorMin", low_);
    slider("ui/colorMax", high_);
    slider("ui/volume", volume_);
    check("ui/peak", peak_);
    check("ui/maxHold", hold_);
    check("ui/quickTune", quick_);
    check("ui/smoothing", smooth_);
    combo("ui/resolution", resolution_);
    combo("ui/averaging", averaging_);
    combo("ui/mode", mode_);
    // канал и разъём есть только после подключения: не затираем их пустыми
    if (save && channel_->count() > 1) s.setValue("ui/channel", channel_->currentIndex());
    if (save && antenna_->count() > 0) s.setValue("ui/antenna", antenna_->currentData());
    tx_->persist(save);
}

// Строка попадает в окно и сразу в файл, чтобы пережить зависание
void MainWindow::journal(const QString& text) {
    log_->appendPlainText(text);
    const QDateTime now = QDateTime::currentDateTime();
    const QString dir = dataDir() + "/logs";
    QDir().mkpath(dir);
    QFile file(dir + "/app_" + now.toString("yyyyMMdd") + ".log");
    if (file.open(QIODevice::Append | QIODevice::Text))
        file.write((now.toString("HH:mm:ss.zzz ") + text + "\n").toUtf8());
}
