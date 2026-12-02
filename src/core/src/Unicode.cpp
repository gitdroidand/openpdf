#include "openpdf/core/Unicode.hpp"

#include <algorithm>

namespace openpdf::core {

namespace {

constexpr char32_t kReplacementCharacter = 0xFFFD;

void appendUtf8(std::string& out, char32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool isHighSurrogate(uint16_t unit) noexcept {
    return unit >= 0xD800 && unit <= 0xDBFF;
}

bool isLowSurrogate(uint16_t unit) noexcept {
    return unit >= 0xDC00 && unit <= 0xDFFF;
}

void appendUtf16(std::u16string& out, char32_t cp) {
    if (cp <= 0xFFFF) {
        out.push_back(static_cast<char16_t>(cp));
        return;
    }
    cp -= 0x10000;
    out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
    out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
}

} // namespace

std::string utf16ToUtf8(std::u16string_view text) {
    return utf16ToUtf8(reinterpret_cast<const uint16_t*>(text.data()), text.size());
}

std::string utf16ToUtf8(const uint16_t* units, std::size_t count) {
    std::string out;
    if (!units) return out;
    out.reserve(count);

    for (std::size_t i = 0; i < count; ++i) {
        const uint16_t unit = units[i];
        if (unit == 0) {
            break;
        }
        if (isHighSurrogate(unit)) {
            if (i + 1 < count && isLowSurrogate(units[i + 1])) {
                const char32_t cp = 0x10000 +
                    ((static_cast<char32_t>(unit) - 0xD800) << 10) +
                    (static_cast<char32_t>(units[i + 1]) - 0xDC00);
                appendUtf8(out, cp);
                ++i;
            } else {
                appendUtf8(out, kReplacementCharacter);
            }
        } else if (isLowSurrogate(unit)) {
            appendUtf8(out, kReplacementCharacter);
        } else {
            appendUtf8(out, unit);
        }
    }
    return out;
}

std::u16string utf8ToUtf16(std::string_view text) {
    std::u16string out;
    out.reserve(text.size());

    std::size_t i = 0;
    const auto size = text.size();
    while (i < size) {
        const auto lead = static_cast<unsigned char>(text[i]);
        char32_t cp = 0;
        std::size_t extra = 0;

        if (lead < 0x80) {
            cp = lead;
        } else if ((lead & 0xE0) == 0xC0) {
            cp = lead & 0x1F;
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            cp = lead & 0x0F;
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            cp = lead & 0x07;
            extra = 3;
        } else {
            appendUtf16(out, kReplacementCharacter);
            ++i;
            continue;
        }

        if (i + extra >= size) {
            appendUtf16(out, kReplacementCharacter);
            break;
        }

        bool valid = true;
        for (std::size_t j = 1; j <= extra; ++j) {
            const auto continuation = static_cast<unsigned char>(text[i + j]);
            if ((continuation & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (continuation & 0x3F);
        }

        // Reject overlong encodings, surrogate code points, and out-of-range
        // values; each malformed sequence becomes a single replacement char.
        if (!valid ||
            (extra == 1 && cp < 0x80) ||
            (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) ||
            cp > 0x10FFFF ||
            (cp >= 0xD800 && cp <= 0xDFFF)) {
            appendUtf16(out, kReplacementCharacter);
            ++i;
            continue;
        }

        appendUtf16(out, cp);
        i += extra + 1;
    }
    return out;
}

std::vector<uint16_t> utf8ToUtf16Buffer(std::string_view text) {
    const auto converted = utf8ToUtf16(text);
    std::vector<uint16_t> buffer;
    buffer.reserve(converted.size() + 1);
    for (const char16_t unit : converted) {
        buffer.push_back(static_cast<uint16_t>(unit));
    }
    buffer.push_back(0);
    return buffer;
}

} // namespace openpdf::core
