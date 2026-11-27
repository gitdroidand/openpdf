#pragma once

#include "openpdf/core/Types.hpp"
#include <vector>
#include <string>

namespace openpdf::domain {

struct OutlineItem {
    std::string title;
    core::PageIndex pageIndex{-1};
    double destY{0.0};
    std::vector<OutlineItem> children;
};

struct SearchResult {
    core::PageIndex pageIndex{0};
    std::string matchText;
    std::string contextSnippet;
    std::vector<core::RectF> boundingBoxes;
};

struct AttachmentInfo {
    std::string name;
    std::string description;
    uint64_t sizeBytes{0};
    std::string mimeType;
};

} // namespace openpdf::domain
