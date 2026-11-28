// Copyright 2023-2025 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

#include <algorithm>
#include <cmath>
#include "common/color.h"
#include "core/core.h"
#include "video_core/gpu.h"
#include "video_core/pica/pica_core.h"
#include "video_core/renderer_software/renderer_software.h"

namespace SwRenderer {

RendererSoftware::RendererSoftware(Core::System& system, Pica::PicaCore& pica_,
                                   Frontend::EmuWindow& window)
    : VideoCore::RendererBase{system, window, nullptr}, memory{system.Memory()}, pica{pica_},
      rasterizer{memory, pica} {}

RendererSoftware::~RendererSoftware() = default;

void RendererSoftware::SwapBuffers() {
    system.perf_stats->StartSwap();
    PrepareRenderTarget();
    RenderFrameOutput();
    system.perf_stats->EndSwap();
    EndFrame();
}

void RendererSoftware::PrepareRenderTarget() {
    const auto& regs_lcd = pica.regs_lcd;
    for (u32 i = 0; i < 3; i++) {
        const u32 fb_id = i == 2 ? 1 : 0;

        const auto color_fill = fb_id == 0 ? regs_lcd.color_fill_top : regs_lcd.color_fill_bottom;
        LoadFBToScreenInfo(i, color_fill);
    }
}

void RendererSoftware::LoadFBToScreenInfo(int i, const Pica::ColorFill& color_fill) {
    const u32 fb_id = i == 2 ? 1 : 0;
    const auto& framebuffer = pica.regs.framebuffer_config[fb_id];
    auto& info = screen_infos[i];

    const PAddr framebuffer_addr =
        framebuffer.active_fb == 0 ? framebuffer.address_left1 : framebuffer.address_left2;
    const s32 bpp = Pica::BytesPerPixel(framebuffer.color_format);
    const u8* framebuffer_data = memory.GetPhysicalPointer(framebuffer_addr);

    const s32 pixel_stride = framebuffer.stride / bpp;
    info.height = framebuffer.height;
    info.width = pixel_stride;
    info.pixels.resize(info.width * info.height * 4);

    for (u32 y = 0; y < info.height; y++) {
        for (u32 x = 0; x < info.width; x++) {
            const u8* pixel = framebuffer_data + (y * pixel_stride + pixel_stride - x) * bpp;
            Common::Vec4 color = [&] {
                if (color_fill.is_enabled) {
                    return Common::Vec4<u8>(color_fill.color_r, color_fill.color_g,
                                            color_fill.color_b, 255);
                }

                switch (framebuffer.color_format) {
                case Pica::PixelFormat::RGBA8:
                    return Common::Color::DecodeRGBA8(pixel);
                case Pica::PixelFormat::RGB8:
                    return Common::Color::DecodeRGB8(pixel);
                case Pica::PixelFormat::RGB565:
                    return Common::Color::DecodeRGB565(pixel);
                case Pica::PixelFormat::RGB5A1:
                    return Common::Color::DecodeRGB5A1(pixel);
                case Pica::PixelFormat::RGBA4:
                    return Common::Color::DecodeRGBA4(pixel);
                }
                UNREACHABLE();
            }();
            const u32 output_offset = (x * info.height + y) * 4;
            u8* dest = info.pixels.data() + output_offset;
            std::memcpy(dest, color.AsArray(), sizeof(color));
        }
    }
}

namespace {

/// A screen (RGBA, upright, w x h) into rect of the picture (B, G, R, x): each pixel the nearest
/// one, or (filtered, when scaled by a fraction) between the four nearest
void DrawScreen(std::vector<u32>& out, u32 out_width, const ScreenInfo& screen,
                const Common::Rectangle<u32>& rect, bool filter) {
    const u32 w = screen.height, h = screen.width; // (stored rotated: see LoadFBToScreenInfo)
    const u32 rw = rect.GetWidth(), rh = rect.GetHeight();
    if (w == 0 || h == 0 || rw == 0 || rh == 0 || screen.pixels.size() < w * h * 4) {
        return;
    }
    const bool smooth = filter && (rw % w != 0 || rh % h != 0);
    const auto pixel = [&](u32 x, u32 y) {
        const u8* p = &screen.pixels[(y * w + x) * 4];
        return Common::Vec3<u32>(p[0], p[1], p[2]);
    };
    for (u32 oy = 0; oy < rh; oy++) {
        u32* row = &out[(rect.top + oy) * out_width + rect.left];
        const float fy = std::clamp((oy + 0.5f) * h / rh - 0.5f, 0.0f, h - 1.0f);
        for (u32 ox = 0; ox < rw; ox++) {
            Common::Vec3<u32> c;
            if (!smooth) {
                c = pixel(ox * w / rw, oy * h / rh);
            } else {
                const float fx = std::clamp((ox + 0.5f) * w / rw - 0.5f, 0.0f, w - 1.0f);
                const u32 x0 = static_cast<u32>(fx), y0 = static_cast<u32>(fy);
                const u32 x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
                const u32 ax = static_cast<u32>((fx - x0) * 256),
                          ay = static_cast<u32>((fy - y0) * 256);
                const auto top = pixel(x0, y0) * (256 - ax) + pixel(x1, y0) * ax;
                const auto bottom = pixel(x0, y1) * (256 - ax) + pixel(x1, y1) * ax;
                c = (top * (256 - ay) + bottom * ay) / 65536;
            }
            row[ox] = 0xFF000000u | c.r() << 16 | c.g() << 8 | c.b();
        }
    }
}

} // Anonymous namespace

void RendererSoftware::RenderFrameOutput() {
    Layout::FramebufferLayout layout;
    if (!GetFrameOutputLayout(layout)) {
        frame_output = {};
        return;
    }
    frame_output.assign(layout.width * layout.height, 0xFF000000u);
    drawing_frame_output = true;
    const bool filter = UseLinearFiltering();
    drawing_frame_output = false;
    if (layout.top_screen_enabled) {
        DrawScreen(frame_output, layout.width, screen_infos[0], layout.top_screen, filter);
    }
    if (layout.bottom_screen_enabled) {
        DrawScreen(frame_output, layout.width, screen_infos[2], layout.bottom_screen, filter);
    }
    DeliverFrameOutput(reinterpret_cast<const u8*>(frame_output.data()), layout.width,
                       layout.height, layout.width * 4);
}

} // namespace SwRenderer
