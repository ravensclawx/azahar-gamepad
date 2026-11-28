// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

#include <memory>
#include <QWidget>

class QTimer;

namespace Ui {
class ConfigureWiiUGamePad;
}

/// Configure > Controls > GamePad: the Wii U GamePad as the 3DS's touch screen
/// (citra_qt/wiiu_gamepad.h)
class ConfigureWiiUGamePad : public QWidget {
    Q_OBJECT

public:
    explicit ConfigureWiiUGamePad(QWidget* parent = nullptr);
    ~ConfigureWiiUGamePad() override;

    void ApplyConfiguration();
    void RetranslateUI();
    void SetConfiguration();

private:
    void UpdateStatus();

    std::unique_ptr<Ui::ConfigureWiiUGamePad> ui;
    QTimer* status_timer;
};
