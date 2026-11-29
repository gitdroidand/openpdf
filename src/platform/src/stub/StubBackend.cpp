#include "PlatformBackend.hpp"

namespace openpdf::platform::detail {

namespace {

class UnsupportedFileAssociation final : public IFileAssociation {
public:
    bool isSupported() const noexcept override { return false; }
    bool isRegisteredForCurrentUser() const override { return false; }
    core::VoidResult registerForCurrentUser(const std::filesystem::path&) override {
        return std::unexpected(core::Error::make(
            core::ErrorCode::NotSupported,
            "PDF file association is not implemented on this platform."));
    }
};

class UnsupportedRecycleBin final : public IRecycleBin {
public:
    bool isSupported() const noexcept override { return false; }
    core::VoidResult moveToRecycleBin(const std::filesystem::path&) override {
        return std::unexpected(core::Error::make(
            core::ErrorCode::NotSupported,
            "Recycle Bin integration is not implemented on this platform."));
    }
};

} // namespace

std::shared_ptr<IFileAssociation> createPlatformFileAssociation() {
    return std::make_shared<UnsupportedFileAssociation>();
}

std::shared_ptr<IRecycleBin> createPlatformRecycleBin() {
    return std::make_shared<UnsupportedRecycleBin>();
}

} // namespace openpdf::platform::detail
