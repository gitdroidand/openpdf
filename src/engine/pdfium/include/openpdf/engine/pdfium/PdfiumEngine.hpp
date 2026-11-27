#pragma once

#include "openpdf/engine/IPdfEngine.hpp"

namespace openpdf::engine::pdfium {

class PdfiumEngine final : public IPdfEngine {
public:
    PdfiumEngine();
    ~PdfiumEngine() override;

    PdfiumEngine(const PdfiumEngine&) = delete;
    PdfiumEngine& operator=(const PdfiumEngine&) = delete;

    [[nodiscard]] std::string engineName() const override;
    [[nodiscard]] std::string engineVersion() const override;
    [[nodiscard]] bool isAvailable() const noexcept override;
    [[nodiscard]] std::string unavailableReason() const override;

    [[nodiscard]] core::Result<std::shared_ptr<IPdfDocument>> openDocument(
        const std::filesystem::path& filePath,
        const OpenDocumentOptions& options = {}) override;
};

} // namespace openpdf::engine::pdfium
