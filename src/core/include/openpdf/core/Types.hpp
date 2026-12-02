#pragma once

#include <cstdint>
#include <string>

namespace openpdf::core {

using PageIndex = int;

enum class ViewMode {
    Continuous,
    SinglePage,
    TwoPage,
    /// First page shown alone, followed by two-page spreads.
    CoverPage
};

enum class ZoomMode {
    Custom,
    FitWidth,
    FitPage
};

enum class Rotation {
    Deg0 = 0,
    Deg90 = 90,
    Deg180 = 180,
    Deg270 = 270
};

enum class ReadingBackground {
    Light,
    Sepia,
    Dark
};

enum class ThemeMode {
    Light,
    Dark
};

struct SizeF {
    double width{0.0};
    double height{0.0};
};

struct RectF {
    double x{0.0};
    double y{0.0};
    double width{0.0};
    double height{0.0};
};

struct RgbaColor {
    uint8_t r{255};
    uint8_t g{255};
    uint8_t b{255};
    uint8_t a{255};
};

} // namespace openpdf::core
