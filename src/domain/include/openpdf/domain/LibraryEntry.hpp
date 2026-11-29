#pragma once

#include <cstdint>
#include <string>

namespace openpdf::domain {

/// Criteria used by the Home Screen library presentation.
enum class LibrarySortCriteria {
    Name = 0,
    DateAdded = 1,
    DateModified = 2,
    FileSize = 3,
    PageCount = 4
};

enum class LibraryViewMode {
    Grid = 0,
    List = 1
};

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

    // PDF document metadata (optional, may be empty when unavailable).
    std::string author;
    std::string subject;
    std::string creator;
    std::string producer;
    std::string creationDate;
    std::string modificationDate;

    // Filesystem / indexing bookkeeping.
    std::string folderRoot;          ///< Registered folder this entry was discovered through.
    int64_t lastModifiedEpochMs{0};  ///< Filesystem last-modified timestamp at last index.
    int64_t lastIndexedEpochMs{0};   ///< When the entry was last inspected.

    // Application references.
    std::string thumbnailRef;        ///< Cached thumbnail file name (not the full path).
    int lastReadPage{0};             ///< Zero-based page index of the persisted reading position.
};

} // namespace openpdf::domain
