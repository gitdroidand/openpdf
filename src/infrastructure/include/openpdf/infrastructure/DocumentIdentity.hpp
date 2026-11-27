#pragma once

#include "openpdf/core/Error.hpp"
#include <filesystem>
#include <string>

namespace openpdf::infrastructure {

class DocumentIdentity {
public:
    /// Computes a stable document ID from file size and content sample (fast for large PDFs).
    [[nodiscard]] static core::Result<std::string> computeId(const std::filesystem::path& filePath);
};

} // namespace openpdf::infrastructure
