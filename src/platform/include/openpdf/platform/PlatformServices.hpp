#pragma once

#include "openpdf/platform/FileSystemWatcher.hpp"
#include "openpdf/platform/NativeFileDialog.hpp"
#include "openpdf/platform/PlatformInterfaces.hpp"
#include <memory>

namespace openpdf::platform {

/// Composition root for operating-system integration. Application and
/// presentation code depend on these interfaces instead of OS APIs.
struct PlatformServices {
    std::shared_ptr<IFileAssociation> fileAssociation;
    std::shared_ptr<IRecycleBin> recycleBin;
    std::shared_ptr<INativeFileDialog> fileDialog;

    [[nodiscard]] static PlatformServices createDefault();
};

} // namespace openpdf::platform
