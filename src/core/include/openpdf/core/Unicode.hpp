#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace openpdf::core {

/// Converts a UTF-16 code unit sequence to UTF-8.
///
/// Unpaired surrogates are replaced with U+FFFD so that malformed PDF text
/// never produces invalid UTF-8 byte sequences.
[[nodiscard]] std::string utf16ToUtf8(std::u16string_view text);
[[nodiscard]] std::string utf16ToUtf8(const uint16_t* units, std::size_t count);

/// Converts a UTF-8 sequence to UTF-16. Invalid byte sequences are replaced
/// with U+FFFD. Supplementary characters are emitted as surrogate pairs.
[[nodiscard]] std::u16string utf8ToUtf16(std::string_view text);

/// UTF-8 to a null-terminated UTF-16 buffer suitable for the PDFium C API.
[[nodiscard]] std::vector<uint16_t> utf8ToUtf16Buffer(std::string_view text);

} // namespace openpdf::core
