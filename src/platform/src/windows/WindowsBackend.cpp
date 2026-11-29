#include "PlatformBackend.hpp"
#include <QString>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <string>

namespace openpdf::platform::detail {

namespace {

constexpr const wchar_t* kProgId = L"OpenPDFSuite.pdf";
constexpr const wchar_t* kApplicationId = L"OpenPDFSuite.exe";

bool setRegistryString(
    const std::wstring& subKey,
    const wchar_t* valueName,
    const std::wstring& value,
    DWORD type = REG_SZ) {
    HKEY key = nullptr;
    const std::wstring full = L"Software\\Classes\\" + subKey;
    if (RegCreateKeyExW(
            HKEY_CURRENT_USER,
            full.c_str(),
            0,
            nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_WRITE,
            nullptr,
            &key,
            nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG result = RegSetValueExW(
        key,
        valueName,
        type == REG_SZ ? 0 : 0,
        type,
        reinterpret_cast<const BYTE*>(value.c_str()),
        bytes);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool queryRegistryString(const std::wstring& subKey, const wchar_t* valueName, std::wstring& out) {
    const std::wstring full = L"Software\\Classes\\" + subKey;
    wchar_t buffer[2048]{};
    DWORD size = sizeof(buffer);
    const LONG result = RegGetValueW(
        HKEY_CURRENT_USER,
        full.c_str(),
        valueName,
        RRF_RT_REG_SZ,
        nullptr,
        buffer,
        &size);
    if (result != ERROR_SUCCESS) {
        return false;
    }
    out.assign(buffer);
    return true;
}

std::wstring quotedCommand(const std::filesystem::path& executablePath) {
    // Always quote the executable and the document placeholder so paths with
    // spaces and Unicode characters are forwarded intact by the shell.
    return L"\"" + executablePath.wstring() + L"\" \"%1\"";
}

class WindowsFileAssociation final : public IFileAssociation {
public:
    bool isSupported() const noexcept override { return true; }

    bool isRegisteredForCurrentUser() const override {
        std::wstring command;
        return queryRegistryString(std::wstring(kProgId) + L"\\shell\\open\\command", nullptr, command) &&
               command.find(L"%1") != std::wstring::npos;
    }

    core::VoidResult registerForCurrentUser(const std::filesystem::path& executablePath) override {
        if (executablePath.empty()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument,
                "Executable path is required for PDF association registration."));
        }

        const std::wstring command = quotedCommand(executablePath);
        const std::wstring icon = L"\"" + executablePath.wstring() + L"\",0";
        const std::wstring appKey = std::wstring(L"Applications\\") + kApplicationId;
        bool ok = true;

        ok = ok && setRegistryString(kProgId, nullptr, L"PDF Document");
        ok = ok && setRegistryString(std::wstring(kProgId) + L"\\DefaultIcon", nullptr, icon);
        ok = ok && setRegistryString(std::wstring(kProgId) + L"\\shell\\open\\command", nullptr, command);

        // "Open With" entry without taking over the user's default handler.
        ok = ok && setRegistryString(L".pdf\\OpenWithProgids", kProgId, L"");

        ok = ok && setRegistryString(std::wstring(appKey) + L"\\shell\\open\\command", nullptr, command);
        ok = ok && setRegistryString(appKey, L"FriendlyAppName", L"OpenPDF Suite");
        ok = ok && setRegistryString(appKey, L"ApplicationCompany", L"OpenPDF Suite");
        ok = ok && setRegistryString(appKey + L"\\DefaultIcon", nullptr, icon);
        ok = ok && setRegistryString(appKey + L"\\SupportedTypes", L".pdf", L"");

        if (!ok) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::PermissionDenied,
                "Failed to write per-user PDF association registry entries.",
                executablePath.string()));
        }

        // Tell Explorer that associations changed. The user's default handler
        // is deliberately left untouched.
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return {};
    }
};

class WindowsRecycleBin final : public IRecycleBin {
public:
    bool isSupported() const noexcept override { return true; }

    core::VoidResult moveToRecycleBin(const std::filesystem::path& filePath) override {
        const std::wstring path = filePath.wstring();
        if (path.empty()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument,
                "No file path supplied."));
        }

        // SHFileOperation requires a double-NUL-terminated path list.
        std::wstring from = path;
        from.push_back(L'\0');
        from.push_back(L'\0');

        SHFILEOPSTRUCTW op{};
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;

        const int result = SHFileOperationW(&op);
        if (result != 0 || op.fAnyOperationsAborted) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied,
                "The file could not be moved to the Recycle Bin.",
                filePath.string()));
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
