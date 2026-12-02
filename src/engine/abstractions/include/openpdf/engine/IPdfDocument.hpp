#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/core/Types.hpp"
#include "openpdf/domain/DocumentMetadata.hpp"
#include "openpdf/domain/DocumentStructures.hpp"
#include "openpdf/engine/IPdfPage.hpp"
#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace openpdf::engine {

struct SearchOptions {
    std::string query;
    bool caseSensitive{false};
    bool wholeWord{false};
    /// Hard upper bound for a single page-result set. Zero means unlimited.
    int maxResults{0};
};

class IPdfDocument {
public:
    virtual ~IPdfDocument() = default;

    [[nodiscard]] virtual int pageCount() const noexcept = 0;
    [[nodiscard]] virtual domain::DocumentMetadata metadata() const = 0;
    [[nodiscard]] virtual core::Result<std::shared_ptr<IPdfPage>> page(core::PageIndex index) const = 0;

    /// Returns all page sizes without loading page content. Implementations
    /// should override this in bulk; the default is a correct but slow fallback.
    [[nodiscard]] virtual core::Result<std::vector<core::SizeF>> pageSizes() const;

    [[nodiscard]] virtual core::Result<std::vector<domain::OutlineItem>> outline() const = 0;
    [[nodiscard]] virtual core::Result<std::vector<domain::AttachmentInfo>> attachments() const = 0;

    [[nodiscard]] virtual core::Result<std::vector<domain::SearchResult>> search(
        const std::string& query,
        bool caseSensitive = false) const = 0;

    /// Searches a single page. The default implementation delegates to
    /// `search()` and filters the result. Engines should override this to
    /// support incremental searching and cooperative cancellation.
    [[nodiscard]] virtual core::Result<std::vector<domain::SearchResult>> searchPage(
        core::PageIndex index,
        const SearchOptions& options,
        const std::atomic_bool* cancelFlag = nullptr) const;
};

inline core::Result<std::vector<core::SizeF>> IPdfDocument::pageSizes() const {
    const int count = pageCount();
    std::vector<core::SizeF> sizes;
    sizes.reserve(static_cast<std::size_t>(std::max(0, count)));
    for (int i = 0; i < count; ++i) {
        auto pageResult = page(i);
        if (!pageResult.has_value()) {
            return std::unexpected(pageResult.error());
        }
        sizes.push_back((*pageResult)->sizePoints());
    }
    return sizes;
}

inline core::Result<std::vector<domain::SearchResult>> IPdfDocument::searchPage(
    core::PageIndex index,
    const SearchOptions& options,
    const std::atomic_bool* cancelFlag) const {
    if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::Cancelled, "Search cancelled"));
    }
    if (index < 0 || index >= pageCount()) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::InvalidArgument, "Page index out of range"));
    }

    auto all = search(options.query, options.caseSensitive);
    if (!all.has_value()) {
        return all;
    }

    std::vector<domain::SearchResult> filtered;
    for (auto& result : *all) {
        if (result.pageIndex != index) {
            continue;
        }
        if (options.maxResults > 0 &&
            static_cast<int>(filtered.size()) >= options.maxResults) {
            break;
        }
        filtered.push_back(std::move(result));
    }
    return filtered;
}

} // namespace openpdf::engine
