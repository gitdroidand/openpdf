#pragma once

#include "openpdf/core/Types.hpp"
#include <cstdint>
#include <string>

namespace openpdf::domain {

struct ReadingPosition {
    std::string documentId;
    core::PageIndex pageIndex{0};
    double scrollOffsetY{0.0};
    double zoomFactor{1.0};
    core::ZoomMode zoomMode{core::ZoomMode::FitWidth};
    core::ViewMode viewMode{core::ViewMode::Continuous};
    core::Rotation rotation{core::Rotation::Deg0};
    core::ReadingBackground background{core::ReadingBackground::Light};
    int64_t updatedAtEpochMs{0};
};

} // namespace openpdf::domain
