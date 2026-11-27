#pragma once

#include "openpdf/core/Types.hpp"
#include <cstdint>
#include <vector>

namespace openpdf::engine {

enum class PixelFormat {
    RGBA8888,
    BGRA8888
};

struct RenderedBitmap {
    int width{0};
    int height{0};
    int strideBytes{0};
    PixelFormat format{PixelFormat::RGBA8888};
    std::vector<uint8_t> pixels;

    [[nodiscard]] bool isValid() const noexcept {
        return width > 0 && height > 0 && !pixels.empty();
    }
};

struct RenderOptions {
    double scale{1.0};
    double dpi{96.0};
    core::Rotation rotation{core::Rotation::Deg0};
    core::RgbaColor backgroundColor{255, 255, 255, 255};
    bool renderAnnotations{true};
};

} // namespace openpdf::engine
