#include "PlatformBackend.hpp"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <filesystem>
#include <string>
#include <vector>

namespace openpdf::platform::detail {
namespace {

constexpr wchar_t kProgId[] = L"Vellum.pdf";
constexpr wchar_t kApplicationId[] = L"Vellum.exe";

std::wstring classesKey(const std::wstring& subKey) {
    return L"Software\\Classes\\" + subKey;
}

bool setRegistryString(
    const std::wstring& subKey,
    const wchar_t* valueName,
    const std::wstring& value) {
    HKEY key = nullptr;
    const std::wstring fullKey = classesKey(subKey);
    if (RegCreateKeyExW(
            HKEY_CURRENT_USER, fullKey.c_str(), 0, nullptr,
            REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }

    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG status = RegSetValueExW(
        key, valueName, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

bool setRegistryEmptyValue(const std::wstring& subKey, const wchar_t* valueName) {
    HKEY key = nullptr;
    const std::wstring fullKey = classesKey(subKey);
    if (RegCreateKeyExW(
            HKEY_CURRENT_USER, fullKey.c_str(), 0, nullptr,
            REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }

    // OpenWithProgids entries are conventionally empty REG_NONE values.
    const LONG status = RegSetValueExW(key, valueName, 0, REG_NONE, nullptr, 0);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

bool queryRegistryString(
    const std::wstring& subKey,
    const wchar_t* valueName,
    std::wstring& output) {
    const std::wstring fullKey = classesKey(subKey);
    DWORD byteCount = 0;
    LONG status = RegGetValueW(
        HKEY_CURRENT_USER, fullKey.c_str(), valueName, RRF_RT_REG_SZ,
        nullptr, nullptr, &byteCount);
    if (status != ERROR_SUCCESS || byteCount < sizeof(wchar_t)) return false;

    std::vector<wchar_t> buffer(byteCount / sizeof(wchar_t) + 1, L'\0');
    status = RegGetValueW(
        HKEY_CURRENT_USER, fullKey.c_str(), valueName, RRF_RT_REG_SZ,
        nullptr, buffer.data(), &byteCount);
    if (status != ERROR_SUCCESS) return false;

    output.assign(buffer.data());
    return true;
}

std::wstring quotedCommand(const std::filesystem::path& executablePath) {
    return L"\"" + executablePath.wstring() + L"\" \"%1\"";
}

class WindowsFileAssociation final : public IFileAssociation {
public:
    bool isSupported() const noexcept override { return true; }

    bool isRegisteredForCurrentUser() const override {
        std::wstring command;
        return queryRegistryString(
                   std::wstring(kProgId) + L"\\shell\\open\\command", nullptr, command) &&
               command.find(L"%1") != std::wstring::npos;
    }

    core::VoidResult registerForCurrentUser(
        const std::filesystem::path& executablePath) override {
        if (executablePath.empty()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument,
                "Executable path is required for PDF association registration."));
        }

        std::error_code pathError;
        const auto absolutePath = std::filesystem::absolute(executablePath, pathError);
        if (pathError || !std::filesystem::is_regular_file(absolutePath, pathError) || pathError) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument,
                "The Vellum executable path is not a valid file."));
        }

        const std::wstring command = quotedCommand(absolutePath);
        const std::wstring icon = L"\"" + absolutePath.wstring() + L"\",0";
        const std::wstring applicationKey = std::wstring(L"Applications\\") + kApplicationId;
        bool success = true;

        success = success && setRegistryString(kProgId, nullptr, L"PDF Document");
        success = success && setRegistryString(
            std::wstring(kProgId) + L"\\DefaultIcon", nullptr, icon);
        success = success && setRegistryString(
            std::wstring(kProgId) + L"\\shell\\open\\command", nullptr, command);

        // Register under Open With only; never overwrite the user's UserChoice.
        success = success && setRegistryEmptyValue(L".pdf\\OpenWithProgids", kProgId);
        success = success && setRegistryString(
            std::wstring(applicationKey) + L"\\shell\\open\\command", nullptr, command);
        success = success && setRegistryString(applicationKey, L"FriendlyAppName", L"Vellum");
        success = success && setRegistryString(
            applicationKey, L"ApplicationDescription", L"PDF Reader and Document Workspace");
        success = success && setRegistryString(
            applicationKey + L"\\DefaultIcon", nullptr, icon);
        success = success && setRegistryString(
            applicationKey + L"\\SupportedTypes", L".pdf", L"");

        if (!success) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::PermissionDenied,
                "Failed to write per-user PDF association registry entries.",
                absolutePath.string()));
        }

        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return {};
    }
};

class WindowsRecycleBin final : public IRecycleBin {
public:
    bool isSupported() const noexcept override { return true; }

    core::VoidResult moveToRecycleBin(const std::filesystem::path& filePath) override {
        if (filePath.empty()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "No file path supplied."));
        }

        std::error_code pathError;
        const auto absolutePath = std::filesystem::absolute(filePath, pathError);
        if (pathError || !std::filesystem::exists(absolutePath, pathError) || pathError) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "The item to recycle does not exist."));
        }

        // SHFileOperationW requires a double-NUL-terminated path list.
        std::wstring from = absolutePath.wstring();
        from.push_back(L'\0');
        from.push_back(L'\0');

        SHFILEOPSTRUCTW operation{};
        operation.wFunc = FO_DELETE;
        operation.pFrom = from.c_str();
        operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;

        const int result = SHFileOperationW(&operation);
        if (result != 0 || operation.fAnyOperationsAborted) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied,
                "The item could not be moved to the Recycle Bin.",
                absolutePath.string()));
        }
        return {};
    }
};

} // namespace

std::shared_ptr<IFileAssociation> createPlatformFileAssociation() {
    return std::make_shared<WindowsFileAssociation>();
}

std::shared_ptr<IRecycleBin> createPlatformRecycleBin() {
    return std::make_shared<WindowsRecycleBin>();
}

} // namespace openpdf::platform::detail
