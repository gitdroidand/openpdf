#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include <filesystem>
#include <memory>
#include <string>

namespace openpdf::engine {

struct OpenDocumentOptions {
    std::string password;
};

class IPdfEngine {
public:
    virtual ~IPdfEngine() = default;

    [[nodiscard]] virtual std::string engineName() const = 0;
    [[nodiscard]] virtual std::string engineVersion() const = 0;
    [[nodiscard]] virtual bool isAvailable() const noexcept = 0;
    [[nodiscard]] virtual std::string unavailableReason() const = 0;

    [[nodiscard]] virtual core::Result<std::shared_ptr<IPdfDocument>> openDocument(
        const std::filesystem::path& filePath,
        const OpenDocumentOptions& options = {}) = 0;
};

} // namespace openpdf::engine
