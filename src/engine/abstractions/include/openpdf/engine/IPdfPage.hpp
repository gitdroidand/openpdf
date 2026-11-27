#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/core/Types.hpp"
#include "openpdf/engine/RenderTypes.hpp"
#include <atomic>
#include <string>

namespace openpdf::engine {

class IPdfPage {
public:
    virtual ~IPdfPage() = default;

    [[nodiscard]] virtual core::PageIndex index() const noexcept = 0;
    [[nodiscard]] virtual core::SizeF sizePoints() const noexcept = 0;

    [[nodiscard]] virtual core::Result<RenderedBitmap> render(
        const RenderOptions& options,
        const std::atomic_bool* cancelFlag = nullptr) const = 0;

    [[nodiscard]] virtual core::Result<std::string> extractText() const = 0;
};

} // namespace openpdf::engine
