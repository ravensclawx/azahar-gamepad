// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <QTimer>
#include "citra_qt/configuration/configure_wiiu_gamepad.h"
#include "citra_qt/wiiu_gamepad.h"
#include "common/settings.h"
#include "ui_configure_wiiu_gamepad.h"

ConfigureWiiUGamePad::ConfigureWiiUGamePad(QWidget* parent)
    : QWidget(parent), ui(std::make_unique<Ui::ConfigureWiiUGamePad>()) {
    ui->setupUi(this);

    connect(ui->use_integer_scaling, &QCheckBox::toggled, this,
            [this](bool checked) { ui->toggle_linear_filter->setEnabled(!checked); });

    status_timer = new QTimer(this);
    connect(status_timer, &QTimer::timeout, this, &ConfigureWiiUGamePad::UpdateStatus);
    status_timer->start(500);

    SetConfiguration();
    UpdateStatus();
}

ConfigureWiiUGamePad::~ConfigureWiiUGamePad() = default;

void ConfigureWiiUGamePad::SetConfiguration() {
    ui->screen_layout_combobox->setCurrentIndex(
        static_cast<int>(Settings::values.wiiu_gamepad_screen_layout.GetValue()));
    ui->use_integer_scaling->setChecked(Settings::values.wiiu_gamepad_integer_scaling.GetValue());
    ui->toggle_linear_filter->setChecked(
        Settings::values.wiiu_gamepad_linear_filtering.GetValue());
    ui->toggle_linear_filter->setEnabled(!ui->use_integer_scaling->isChecked());
    ui->audio_output_combobox->setCurrentIndex(
        static_cast<int>(Settings::values.wiiu_gamepad_sound_output.GetValue()));
    ui->use_microphone->setChecked(Settings::values.wiiu_gamepad_microphone.GetValue());
    ui->use_motion->setChecked(Settings::values.wiiu_gamepad_motion.GetValue());
}

void ConfigureWiiUGamePad::ApplyConfiguration() {
    Settings::values.wiiu_gamepad_screen_layout =
        static_cast<Settings::GamePadScreenLayout>(ui->screen_layout_combobox->currentIndex());
    Settings::values.wiiu_gamepad_integer_scaling = ui->use_integer_scaling->isChecked();
    Settings::values.wiiu_gamepad_linear_filtering = ui->toggle_linear_filter->isChecked();
    Settings::values.wiiu_gamepad_sound_output =
        static_cast<Settings::GamePadSoundOutput>(ui->audio_output_combobox->currentIndex());
    Settings::values.wiiu_gamepad_microphone = ui->use_microphone->isChecked();
    Settings::values.wiiu_gamepad_motion = ui->use_motion->isChecked();
}

void ConfigureWiiUGamePad::RetranslateUI() {
    ui->retranslateUi(this);
    UpdateStatus();
}

void ConfigureWiiUGamePad::UpdateStatus() {
    ui->status_label->setText(WiiUGamePad::IsConnected() ? tr("GamePad: Connected")
                                                         : tr("GamePad: Not Connected"));
}
