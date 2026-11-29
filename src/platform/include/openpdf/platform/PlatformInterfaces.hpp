#pragma once

#include "openpdf/core/Error.hpp"
#include <filesystem>

namespace openpdf::platform {

class IFileAssociation {
public:
    virtual ~IFileAssociation() = default;

    [[nodiscard]] virtual bool isSupported() const noexcept = 0;
    [[nodiscard]] virtual bool isRegisteredForCurrentUser() const = 0;

    /// Registers the application under HKEY_CURRENT_USER so it appears in
    /// "Open With" without changing the user's default PDF application.
    [[nodiscard]] virtual core::VoidResult registerForCurrentUser(
        const std::filesystem::path& executablePath) = 0;
};

class IRecycleBin {
public:
    virtual ~IRecycleBin() = default;

    [[nodiscard]] virtual bool isSupported() const noexcept = 0;

    /// Moves a file to the operating system Recycle Bin. Never permanently
    /// deletes the file. Returns an error when the operation fails.
    [[nodiscard]] virtual core::VoidResult moveToRecycleBin(
        const std::filesystem::path& filePath) = 0;
};

} // namespace openpdf::platform
