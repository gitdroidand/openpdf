#import <AppKit/AppKit.h>
#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>

#include "PlatformBackend.hpp"

#include <filesystem>
#include <memory>
#include <limits.h>
#include <string>

namespace openpdf::platform::detail {
namespace {

NSString* nsString(const std::filesystem::path& path) {
    const std::string utf8 = path.string();
    return [[NSString alloc] initWithBytes:utf8.data()
                                    length:utf8.size()
                                  encoding:NSUTF8StringEncoding];
}

std::string utf8String(NSString* value) {
    if (value == nil) return {};
    const char* bytes = value.UTF8String;
    return bytes == nullptr ? std::string{} : std::string(bytes);
}

NSURL* applicationBundleURL(const std::filesystem::path& executablePath) {
    std::filesystem::path candidate = executablePath;
    std::error_code error;
    if (std::filesystem::is_regular_file(candidate, error)) {
        candidate = candidate.parent_path();
    }

    while (!candidate.empty()) {
        if (candidate.extension() == ".app") {
            NSString* path = nsString(candidate);
            return path == nil ? nil : [NSURL fileURLWithPath:path isDirectory:YES];
        }
        const auto parent = candidate.parent_path();
        if (parent == candidate) break;
        candidate = parent;
    }
    return nil;
}

class MacOSFileAssociation final : public IFileAssociation {
public:
    bool isSupported() const noexcept override { return true; }

    bool isRegisteredForCurrentUser() const override {
        @autoreleasepool {
            CFArrayRef applications = nullptr;
            const OSStatus status = LSCopyApplicationURLsForBundleIdentifier(
                CFSTR("org.openpdf.vellum"), &applications);
            if (status != noErr || applications == nullptr) return false;

            bool found = false;
            const CFIndex count = CFArrayGetCount(applications);
            for (CFIndex index = 0; index < count; ++index) {
                const auto* url = static_cast<CFURLRef>(
                    CFArrayGetValueAtIndex(applications, index));
                if (url == nullptr) continue;
                CFStringRef path = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
                if (path != nullptr) {
                    char buffer[PATH_MAX]{};
                    if (CFStringGetCString(path, buffer, sizeof(buffer), kCFStringEncodingUTF8) &&
                        std::string(buffer).ends_with(".app")) {
                        found = true;
                    }
                    CFRelease(path);
                }
                if (found) break;
            }
            CFRelease(applications);
            return found;
        }
    }

    core::VoidResult registerForCurrentUser(
        const std::filesystem::path& executablePath) override {
        @autoreleasepool {
            NSURL* bundleURL = applicationBundleURL(executablePath);
            if (bundleURL == nil) {
                return std::unexpected(core::Error::make(
                    core::ErrorCode::InvalidArgument,
                    "The executable must be located inside a Vellum .app bundle.",
                    executablePath.string()));
            }

            const OSStatus status = LSRegisterURL(
                (__bridge CFURLRef)bundleURL, true);
            if (status != noErr) {
                return std::unexpected(core::Error::make(
                    core::ErrorCode::FileAccessDenied,
                    "Launch Services could not register the Vellum application bundle.",
                    std::to_string(status)));
            }
            return {};
        }
    }
};

class MacOSRecycleBin final : public IRecycleBin {
public:
    bool isSupported() const noexcept override { return true; }

    core::VoidResult moveToRecycleBin(
        const std::filesystem::path& filePath) override {
        if (filePath.empty()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "No file path supplied."));
        }

        @autoreleasepool {
            NSString* path = nsString(filePath);
            if (path == nil) {
                return std::unexpected(core::Error::make(
                    core::ErrorCode::InvalidArgument,
                    "The file path is not valid UTF-8.",
                    filePath.string()));
            }

            NSURL* sourceURL = [NSURL fileURLWithPath:path];
            NSFileManager* fileManager = [NSFileManager defaultManager];
            if (![fileManager fileExistsAtPath:path]) {
                return std::unexpected(core::Error::make(
                    core::ErrorCode::InvalidArgument,
                    "The item to move to Trash does not exist.",
                    filePath.string()));
            }

            NSURL* resultingURL = nil;
            NSError* error = nil;
            const BOOL moved = [fileManager trashItemAtURL:sourceURL
                                            resultingItemURL:&resultingURL
                                                       error:&error];
            if (!moved) {
                const std::string message = error == nil
                    ? "The item could not be moved to Trash."
                    : utf8String(error.localizedDescription);
                return std::unexpected(core::Error::make(
                    core::ErrorCode::FileAccessDenied, message, filePath.string()));
            }
            return {};
        }
    }
};

} // namespace

std::shared_ptr<IFileAssociation> createPlatformFileAssociation() {
    return std::make_shared<MacOSFileAssociation>();
}

std::shared_ptr<IRecycleBin> createPlatformRecycleBin() {
    return std::make_shared<MacOSRecycleBin>();
}

} // namespace openpdf::platform::detail
