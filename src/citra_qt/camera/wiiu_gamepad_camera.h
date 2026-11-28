// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

#include <memory>
#include <QImage>
#include "citra_qt/camera/qt_camera_base.h"
#include "core/frontend/camera/factory.h"

namespace Camera {

class WiiUGamePadFeed;

/// The Wii U GamePad's camera (640 x 480, H.264 from the GamePad, decoded with FFmpeg)
class WiiUGamePadCamera final : public QtCameraInterface {
public:
    explicit WiiUGamePadCamera(const Service::CAM::Flip& flip);
    ~WiiUGamePadCamera() override;
    void StartCapture() override;
    void StopCapture() override;
    void SetFrameRate(Service::CAM::FrameRate frame_rate) override {}
    QImage QtReceiveFrame() override;
    bool IsPreviewAvailable() override;

private:
    std::shared_ptr<WiiUGamePadFeed> feed;
    bool capturing = false;
};

class WiiUGamePadCameraFactory final : public QtCameraFactory {
public:
    std::unique_ptr<CameraInterface> Create(const std::string& config,
                                            const Service::CAM::Flip& flip) override;
};

} // namespace Camera
