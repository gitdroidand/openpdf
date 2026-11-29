#pragma once

#include "openpdf/platform/PlatformInterfaces.hpp"
#include <memory>

namespace openpdf::platform::detail {

std::shared_ptr<IFileAssociation> createPlatformFileAssociation();
std::shared_ptr<IRecycleBin> createPlatformRecycleBin();

} // namespace openpdf::platform::detail
