#pragma once

#include "openpdf/core/Types.hpp"
#include <cstdint>
#include <string>

namespace openpdf::domain {

struct Bookmark {
    std::string id;
    std::string documentId;
    core::PageIndex pageIndex{0};
    std::string title;
    int64_t createdAtEpochMs{0};
};

} // namespace openpdf::domain
