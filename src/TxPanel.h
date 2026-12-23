#pragma once
#include "Transmitter.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QSettings>

class TxPanel : public QGroupBox {
public:
    QPushButton* start = new QPushButton("Start transmit");
    QPushButton* stop = new QPushButton("Stop transmit");

    TxPanel() : QGroupBox("Transmit") {
        channel_->addItems({"TX1", "TX2"});
        mode_->addItems({"Single frequency", "Sweep"});
        auto form = new QFormLayout(this);
        form->addRow("Channel", channel_);
        form->addRow("Mode", mode_);
        form->addRow("Frequency / start, MHz", from_);
        form->addRow("Gain / start, dB", gainFrom_);
        form->addRow("End, MHz", to_);
        form->addRow("End gain, dB", gainTo_);
        form->addRow("Step, MHz", step_);
        form->addRow("Dwell time, ms", dwell_);
        form->addRow(start);
        form->addRow(stop);
        connect(mode_, &QComboBox::currentIndexChanged, this, [this] { updateMode(); });
        updateMode();
        setFixedWidth(300);
    }

    void configure(const DeviceCaps& caps) {
        channel_->clear();
        for (int i = 0; i < caps.txChannels; ++i) channel_->addItem(QString("TX%1").arg(i + 1));
        channel_->setVisible(caps.txChannels > 1);
        static_cast<QFormLayout*>(layout())->labelForField(channel_)->setVisible(caps.txChannels > 1);
        for (auto box : {from_, to_}) box->setRange(caps.txMinMHz, caps.txMaxMHz);
        for (auto box : {gainFrom_, gainTo_}) {
            box->setRange(caps.txGainMin, caps.txGainMax);
            box->setValue(caps.txGainMin);  // шкалы у плат разные: начинаем с минимума
        }
    }

    // Усиление и канал не запоминаются: передача всегда начинается с минимума
    void persist(bool save) {
        QSettings s("bladerf", "bladerf");
        auto spin = [&](const char* key, QDoubleSpinBox* box) {
            if (save) s.setValue(key, box->value());
            else box->setValue(s.value(key, box->value()).toDouble());
        };
        spin("tx/from", from_);
        spin("tx/to", to_);
        spin("tx/step", step_);
        spin("tx/dwell", dwell_);
        if (save) s.setValue("tx/mode", mode_->currentIndex());
        else mode_->setCurrentIndex(s.value("tx/mode", 0).toInt());
    }

    TxSettings settings() const {
        return {channel_->currentIndex(), mode_->currentIndex() == 1, from_->value(),
                to_->value(), step_->value(), static_cast<int>(gainFrom_->value()),
                static_cast<int>(gainTo_->value()), static_cast<int>(dwell_->value())};
    }

private:
    static QDoubleSpinBox* spin(double value, double min, double max, int decimals) {
        auto box = new QDoubleSpinBox;
        box->setDecimals(decimals);
        box->setRange(min, max);
        box->setValue(value);
        return box;
    }
    void updateMode() {
        for (auto box : {to_, gainTo_, step_, dwell_}) box->setEnabled(mode_->currentIndex() == 1);
    }

    QComboBox *channel_ = new QComboBox, *mode_ = new QComboBox;
    QDoubleSpinBox *from_ = spin(433.5, 1, 6000, 3), *to_ = spin(434.5, 1, 6000, 3),
                   *step_ = spin(0.1, 0.001, 1000, 3), *dwell_ = spin(200, 50, 60000, 0),
                   *gainFrom_ = spin(0, -20, 60, 0), *gainTo_ = spin(0, -20, 60, 0);
};
