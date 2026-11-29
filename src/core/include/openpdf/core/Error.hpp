#pragma once

#include <expected>
#include <string>
#include <utility>

namespace openpdf::core {

enum class ErrorCode {
    None = 0,
    Unknown,
    InvalidArgument,
    FileNotFound,
    FileAccessDenied,
    InvalidPdf,
    CorruptedPdf,
    PasswordRequired,
    InvalidPassword,
    UnsupportedFeature,
    EngineUnavailable,
    OutOfMemory,
    Cancelled,
    DatabaseError,
    IoError,
    NotSupported,
    PermissionDenied
};

struct Error {
    ErrorCode code{ErrorCode::Unknown};
    std::string message;
    std::string context;

    [[nodiscard]] bool ok() const noexcept { return code == ErrorCode::None; }

    static Error make(ErrorCode c, std::string msg, std::string ctx = {}) {
        return Error{c, std::move(msg), std::move(ctx)};
    }
};

template <typename T>
using Result = std::expected<T, Error>;

using VoidResult = std::expected<void, Error>;

} // namespace openpdf::core
