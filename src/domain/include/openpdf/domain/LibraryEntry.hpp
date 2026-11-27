#pragma once

#include <cstdint>
#include <string>

namespace openpdf::domain {

struct LibraryEntry {
    std::string documentId;
    std::string filePath;
    std::string fileName;
    std::string title;
    uint64_t fileSizeBytes{0};
    int pageCount{0};
    bool isPinned{false};
    bool isAvailable{true};
    int64_t lastOpenedEpochMs{0};
    int64_t addedAtEpochMs{0};
};

} // namespace openpdf::domain
