// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <algorithm>
#include <mutex>
#include "citra_qt/camera/wiiu_gamepad_camera.h"
#include "common/logging/log.h"
#include "input_common/wiiu_gamepad/wiiu_gamepad.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

namespace Camera {

/**
 * The GamePad's camera, decoded: frames come from the GamePad's connection (its own thread) as H.264 access units
 * (Annex B, with their parameter sets), each one decoded as it comes, in order (later frames need the ones before).
 * Shared by every emulated camera that shows it; the GamePad sends its camera while one of them captures.
 */
class WiiUGamePadFeed {
public:
    static std::shared_ptr<WiiUGamePadFeed> Get() {
        static std::weak_ptr<WiiUGamePadFeed> instance;
        static std::mutex instance_mutex;
        std::scoped_lock lock{instance_mutex};
        auto feed = instance.lock();
        if (!feed) {
            feed = std::make_shared<WiiUGamePadFeed>();
            instance = feed;
        }
        return feed;
    }

    WiiUGamePadFeed() {
        const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        context = codec ? avcodec_alloc_context3(codec) : nullptr;
        if (!context || avcodec_open2(context, codec, nullptr) < 0) {
            LOG_ERROR(Frontend, "Wii U GamePad camera: no H.264 decoder in FFmpeg");
            avcodec_free_context(&context);
        }
        frame = av_frame_alloc();
        packet = av_packet_alloc();
        picture = QImage(640, 480, QImage::Format_RGB32);
        picture.fill(Qt::black);
    }

    ~WiiUGamePadFeed() {
        Stop(true);
        avcodec_free_context(&context);
        av_frame_free(&frame);
        av_packet_free(&packet);
    }

    /// A camera captures (true) or stops capturing; the GamePad sends while any captures
    void Start() {
        std::scoped_lock lock{users_mutex};
        if (users++ == 0) {
            Listen(true);
        }
    }
    void Stop(bool all = false) {
        std::scoped_lock lock{users_mutex};
        if (users > 0 && (all || --users == 0)) {
            users = 0;
            Listen(false);
        }
    }

    QImage Picture() {
        std::scoped_lock lock{picture_mutex};
        return picture;
    }

private:
    void Listen(bool on) {
        auto* client = InputCommon::WiiUGamePad::Get();
        if (!client) {
            return;
        }
        if (on) {
            client->SetCameraSink(
                [this](const u8* h264, std::size_t size) { Decode(h264, size); });
        } else {
            client->SetCameraSink(nullptr);
        }
    }

    void Decode(const u8* h264, std::size_t size) {
        if (!context) {
            return;
        }
        packet->data = const_cast<u8*>(h264);
        packet->size = static_cast<int>(size);
        if (avcodec_send_packet(context, packet) < 0) {
            return;
        }
        while (avcodec_receive_frame(context, frame) == 0) {
            Convert();
        }
    }

    /// The decoded picture (YUV 4:2:0) to RGB (BT.601, limited range: the GamePad's encoder's)
    void Convert() {
        if (frame->format != AV_PIX_FMT_YUV420P && frame->format != AV_PIX_FMT_YUVJ420P) {
            return;
        }
        const int width = frame->width, height = frame->height;
        QImage image(width, height, QImage::Format_RGB32);
        for (int y = 0; y < height; y++) {
            const u8* py = frame->data[0] + y * frame->linesize[0];
            const u8* pu = frame->data[1] + (y / 2) * frame->linesize[1];
            const u8* pv = frame->data[2] + (y / 2) * frame->linesize[2];
            auto* out = reinterpret_cast<u32*>(image.scanLine(y));
            for (int x = 0; x < width; x++) {
                const int c = (py[x] - 16) * 298, d = pu[x / 2] - 128, e = pv[x / 2] - 128;
                const int r = std::clamp((c + 409 * e + 128) >> 8, 0, 255);
                const int g = std::clamp((c - 100 * d - 208 * e + 128) >> 8, 0, 255);
                const int b = std::clamp((c + 516 * d + 128) >> 8, 0, 255);
                out[x] = 0xFF000000u | static_cast<u32>(r) << 16 | static_cast<u32>(g) << 8 |
                         static_cast<u32>(b);
            }
        }
        std::scoped_lock lock{picture_mutex};
        picture = std::move(image);
    }

    AVCodecContext* context = nullptr;
    AVFrame* frame = nullptr;
    AVPacket* packet = nullptr;
    std::mutex users_mutex;
    int users = 0;
    std::mutex picture_mutex;
    QImage picture; ///< the latest picture: kept while none come
};

WiiUGamePadCamera::WiiUGamePadCamera(const Service::CAM::Flip& flip)
    : QtCameraInterface(flip), feed{WiiUGamePadFeed::Get()} {}

WiiUGamePadCamera::~WiiUGamePadCamera() {
    StopCapture();
}

void WiiUGamePadCamera::StartCapture() {
    if (!capturing) {
        capturing = true;
        feed->Start();
    }
}

void WiiUGamePadCamera::StopCapture() {
    if (capturing) {
        capturing = false;
        feed->Stop();
    }
}

QImage WiiUGamePadCamera::QtReceiveFrame() {
    return feed->Picture();
}

bool WiiUGamePadCamera::IsPreviewAvailable() {
    return true;
}

std::unique_ptr<CameraInterface> WiiUGamePadCameraFactory::Create(const std::string& config,
                                                                  const Service::CAM::Flip& flip) {
    return std::make_unique<WiiUGamePadCamera>(flip);
}

} // namespace Camera
