#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

float SdBox(float px, float py, float cx, float cy, float hx, float hy, float r) {
    const float qx = std::fabs(px - cx) - hx + r;
    const float qy = std::fabs(py - cy) - hy + r;
    const float out_x = std::max(qx, 0.0f);
    const float out_y = std::max(qy, 0.0f);
    return std::sqrt(out_x * out_x + out_y * out_y) + std::min(std::max(qx, qy), 0.0f) - r;
}

float SdSegment(float px, float py, float ax, float ay, float bx, float by, float r) {
    const float pax = px - ax;
    const float pay = py - ay;
    const float bax = bx - ax;
    const float bay = by - ay;
    const float denom = bax * bax + bay * bay;
    const float h = denom > 0.0f ? std::clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    const float dx = pax - bax * h;
    const float dy = pay - bay * h;
    return std::sqrt(dx * dx + dy * dy) - r;
}

float SdCupBody(float x, float y) {
    // Cup spans roughly x in [0.16, 0.68], y in [0.34, 0.79] with a flat top and rounded bottom.
    const float d_box = SdBox(x, y, 0.42f, 0.56f, 0.25f, 0.22f, 0.12f);
    // Flatten the top rim above y = 0.44 so only the bottom is rounded.
    const float d_top = SdBox(x, y, 0.42f, 0.43f, 0.25f, 0.09f, 0.02f);
    return std::min(d_box, d_top);
}

float SdHandle(float x, float y) {
    const float dx = x - 0.67f;
    const float dy = y - 0.55f;
    const float dist = std::sqrt(dx * dx + dy * dy);
    const float ring = std::fabs(dist - 0.125f) - 0.036f;
    // Keep only the right half of the ring (x >= 0.67).
    return std::max(ring, 0.67f - x);
}

float SdSaucer(float x, float y) {
    return SdSegment(x, y, 0.14f, 0.87f, 0.70f, 0.87f, 0.035f);
}

float SdSteam(float x, float y) {
    // Two gentle vertical steam wisps above the cup when active.
    const float s1 = SdSegment(x, y, 0.33f, 0.13f, 0.35f, 0.26f, 0.028f);
    const float s2 = SdSegment(x, y, 0.50f, 0.10f, 0.52f, 0.25f, 0.028f);
    return std::min(s1, s2);
}

void BlendPixel(float& dst_r, float& dst_g, float& dst_b, float& dst_a,
                float src_r, float src_g, float src_b, float src_a) {
    const float inv = 1.0f - src_a;
    dst_r = src_r * src_a + dst_r * inv;
    dst_g = src_g * src_a + dst_g * inv;
    dst_b = src_b * src_a + dst_b * inv;
    dst_a = src_a + dst_a * inv;
}

} // namespace

namespace TrayIconRender {

bool IsTaskbarLightTheme() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0,
            KEY_READ,
            &key) != ERROR_SUCCESS) {
        return false;
    }

    DWORD value = 0;
    DWORD type = 0;
    DWORD size = sizeof(value);
    bool light = false;
    if (RegQueryValueExW(key, L"SystemUsesLightTheme", nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) ==
            ERROR_SUCCESS &&
        type == REG_DWORD) {
        light = (value != 0);
    }
    RegCloseKey(key);
    return light;
}

HICON CreateCoffeeIcon(bool active, bool light_taskbar, int size_px) {
    const int size = std::clamp(size_px, 16, 128);

    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = size;
    bi.bV5Height = -size; // top-down DIB
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC screen_dc = GetDC(nullptr);
    HBITMAP color_bmp = CreateDIBSection(screen_dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen_dc);
    if (!color_bmp || !bits) {
        if (color_bmp) {
            DeleteObject(color_bmp);
        }
        return nullptr;
    }

    // Foreground stroke color adapts to light vs dark taskbar.
    const float fg_r = light_taskbar ? 0.11f : 0.96f;
    const float fg_g = light_taskbar ? 0.13f : 0.97f;
    const float fg_b = light_taskbar ? 0.16f : 0.98f;

    // Warm coffee-amber fill when active.
    const float fill_r = light_taskbar ? 0.84f : 0.96f;
    const float fill_g = light_taskbar ? 0.45f : 0.62f;
    const float fill_b = light_taskbar ? 0.05f : 0.12f;

    constexpr int kSub = 4;
    const float inv_sub = 1.0f / static_cast<float>(kSub * kSub);
    const float aa = 0.65f / static_cast<float>(size);
    const float stroke_half = 0.036f;

    auto* pixels = static_cast<uint32_t*>(bits);
    for (int py = 0; py < size; ++py) {
        for (int px = 0; px < size; ++px) {
            float acc_r = 0.0f;
            float acc_g = 0.0f;
            float acc_b = 0.0f;
            float acc_a = 0.0f;

            for (int sy = 0; sy < kSub; ++sy) {
                const float y = (static_cast<float>(py) + (static_cast<float>(sy) + 0.5f) / kSub) / static_cast<float>(size);
                for (int sx = 0; sx < kSub; ++sx) {
                    const float x = (static_cast<float>(px) + (static_cast<float>(sx) + 0.5f) / kSub) / static_cast<float>(size);

                    float sr = 0.0f;
                    float sg = 0.0f;
                    float sb = 0.0f;
                    float sa = 0.0f;

                    const float d_cup = SdCupBody(x, y);
                    if (active) {
                        const float fill_cov = std::clamp(0.5f - d_cup / aa, 0.0f, 1.0f);
                        if (fill_cov > 0.0f) {
                            BlendPixel(sr, sg, sb, sa, fill_r, fill_g, fill_b, fill_cov);
                        }
                    }

                    const float d_outline = std::fabs(d_cup) - stroke_half;
                    const float d_handle = SdHandle(x, y);
                    const float d_saucer = SdSaucer(x, y);
                    float d_fg = std::min(d_outline, std::min(d_handle, d_saucer));
                    if (active) {
                        d_fg = std::min(d_fg, SdSteam(x, y));
                    }

                    const float fg_cov = std::clamp(0.5f - d_fg / aa, 0.0f, 1.0f);
                    if (fg_cov > 0.0f) {
                        BlendPixel(sr, sg, sb, sa, fg_r, fg_g, fg_b, fg_cov);
                    }

                    acc_r += sr;
                    acc_g += sg;
                    acc_b += sb;
                    acc_a += sa;
                }
            }

            const float r = acc_r * inv_sub;
            const float g = acc_g * inv_sub;
            const float b = acc_b * inv_sub;
            const float a = acc_a * inv_sub;

            const auto byte_r = static_cast<uint32_t>(std::clamp(r * 255.0f + 0.5f, 0.0f, 255.0f));
            const auto byte_g = static_cast<uint32_t>(std::clamp(g * 255.0f + 0.5f, 0.0f, 255.0f));
            const auto byte_b = static_cast<uint32_t>(std::clamp(b * 255.0f + 0.5f, 0.0f, 255.0f));
            const auto byte_a = static_cast<uint32_t>(std::clamp(a * 255.0f + 0.5f, 0.0f, 255.0f));

            pixels[py * size + px] = (byte_a << 24) | (byte_r << 16) | (byte_g << 8) | byte_b;
        }
    }

    HBITMAP mask_bmp = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO icon_info{};
    icon_info.fIcon = TRUE;
    icon_info.hbmMask = mask_bmp;
    icon_info.hbmColor = color_bmp;

    HICON icon = CreateIconIndirect(&icon_info);
    if (mask_bmp) {
        DeleteObject(mask_bmp);
    }
    DeleteObject(color_bmp);
    return icon;
}

} // namespace TrayIconRender
