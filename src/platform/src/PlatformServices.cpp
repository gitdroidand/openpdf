#include "openpdf/platform/PlatformServices.hpp"
#include "PlatformBackend.hpp"

namespace openpdf::platform {

PlatformServices PlatformServices::createDefault() {
    PlatformServices services;
    services.fileAssociation = detail::createPlatformFileAssociation();
    services.recycleBin = detail::createPlatformRecycleBin();
    services.fileDialog = std::shared_ptr<INativeFileDialog>(createNativeFileDialog());
    return services;
}

} // namespace openpdf::platform
