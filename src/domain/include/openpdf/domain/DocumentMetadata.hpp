#pragma once

#include <cstdint>
#include <string>

namespace openpdf::domain {

struct DocumentMetadata {
    std::string title;
    std::string author;
    std::string subject;
    std::string keywords;
    std::string creator;
    std::string producer;
    std::string creationDate;
    std::string modificationDate;
    std::string pdfVersion;
    uint64_t fileSizeBytes{0};
    int pageCount{0};
    bool isEncrypted{false};
};

} // namespace openpdf::domain
