#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/core/Types.hpp"
#include "openpdf/domain/DocumentMetadata.hpp"
#include "openpdf/domain/DocumentStructures.hpp"
#include "openpdf/engine/IPdfPage.hpp"
#include <memory>
#include <string>
#include <vector>

namespace openpdf::engine {

class IPdfDocument {
public:
    virtual ~IPdfDocument() = default;

    [[nodiscard]] virtual int pageCount() const noexcept = 0;
    [[nodiscard]] virtual domain::DocumentMetadata metadata() const = 0;
    [[nodiscard]] virtual core::Result<std::shared_ptr<IPdfPage>> page(core::PageIndex index) = 0;

    [[nodiscard]] virtual core::Result<std::vector<domain::OutlineItem>> outline() const = 0;
    [[nodiscard]] virtual core::Result<std::vector<domain::AttachmentInfo>> attachments() const = 0;
    [[nodiscard]] virtual core::Result<std::vector<domain::SearchResult>> search(
        const std::string& query,
        bool caseSensitive = false) const = 0;
};

} // namespace openpdf::engine
