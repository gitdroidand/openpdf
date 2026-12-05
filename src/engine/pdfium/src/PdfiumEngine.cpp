// Prevent Windows SDK min/max macros from breaking std::min/std::max.
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/core/Unicode.hpp"
#include <fpdf_attachment.h>
#include <fpdf_doc.h>
#include <fpdf_text.h>
#include <fpdfview.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

namespace openpdf::engine::pdfium {

namespace {

std::mutex g_pdfiumInitMutex;
int g_pdfiumRefCount = 0;

void retainPdfium() {
    std::lock_guard lock(g_pdfiumInitMutex);
    if (g_pdfiumRefCount++ == 0) {
        FPDF_LIBRARY_CONFIG config{};
        config.version = 2;
        FPDF_InitLibraryWithConfig(&config);
    }
}

void releasePdfium() {
    std::lock_guard lock(g_pdfiumInitMutex);
    if (--g_pdfiumRefCount == 0) {
        FPDF_DestroyLibrary();
    }
}

// PDFium returns UTF-16LE byte buffers. Conversions are centralised in
// openpdf::core so surrogate pairs and malformed input are handled once.
std::string utf16BufferToUtf8(const std::vector<unsigned short>& buffer, unsigned long byteLen) {
    if (buffer.empty() || byteLen < 2) return {};
    return core::utf16ToUtf8(
        reinterpret_cast<const uint16_t*>(buffer.data()),
        static_cast<std::size_t>(byteLen / 2));
}

/// Reads a metadata value; PDFium reports a byte length including the null
/// terminator and requires a matching buffer size.
std::string readMetaText(FPDF_DOCUMENT doc, const char* tag) {
    const unsigned long len = FPDF_GetMetaText(doc, tag, nullptr, 0);
    if (len <= 2) return {};
    std::vector<unsigned short> buffer(len / 2 + 1, 0);
    const unsigned long written = FPDF_GetMetaText(doc, tag, buffer.data(), len);
    if (written <= 2) return {};
    return utf16BufferToUtf8(buffer, std::min<unsigned long>(written, len));
}

std::string readBookmarkTitle(FPDF_BOOKMARK bookmark) {
    const unsigned long len = FPDFBookmark_GetTitle(bookmark, nullptr, 0);
    if (len <= 2) return {};
    std::vector<unsigned short> buffer(len / 2 + 1, 0);
    const unsigned long written = FPDFBookmark_GetTitle(bookmark, buffer.data(), len);
    if (written <= 2) return {};
    return utf16BufferToUtf8(buffer, std::min<unsigned long>(written, len));
}

std::string readAttachmentName(FPDF_ATTACHMENT attachment) {
    const unsigned long len = FPDFAttachment_GetName(attachment, nullptr, 0);
    if (len <= 2) return {};
    std::vector<unsigned short> buffer(len / 2 + 1, 0);
    const unsigned long written = FPDFAttachment_GetName(attachment, buffer.data(), len);
    if (written <= 2) return {};
    return utf16BufferToUtf8(buffer, std::min<unsigned long>(written, len));
}

/// Extracts `count` text characters starting at `start`.
std::string textAt(FPDF_TEXTPAGE textPage, int start, int count) {
    if (!textPage || start < 0 || count <= 0) return {};
    std::vector<unsigned short> buffer(static_cast<std::size_t>(count) + 1, 0);
    const int written = FPDFText_GetText(textPage, start, count, buffer.data());
    if (written <= 0) return {};
    return core::utf16ToUtf8(
        reinterpret_cast<const uint16_t*>(buffer.data()),
        static_cast<std::size_t>(written));
}

std::string normaliseWhitespace(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    bool previousWasSpace = false;
    for (const unsigned char c : input) {
        const bool isSpace = c == ' ' || c == '\t' || c == '\r' || c == '\n';
        if (isSpace) {
            if (!previousWasSpace && !out.empty()) {
                out.push_back(' ');
            }
            previousWasSpace = true;
        } else {
            out.push_back(static_cast<char>(c));
            previousWasSpace = false;
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

// --- RAII wrappers for PDFium handles -------------------------------------

struct PageHandle {
    explicit PageHandle(FPDF_PAGE value) : page(value) {}
    ~PageHandle() { if (page) FPDF_ClosePage(page); }
    PageHandle(const PageHandle&) = delete;
    PageHandle& operator=(const PageHandle&) = delete;
    FPDF_PAGE get() const noexcept { return page; }
    explicit operator bool() const noexcept { return page != nullptr; }
    FPDF_PAGE page{nullptr};
};

struct TextPageHandle {
    explicit TextPageHandle(FPDF_TEXTPAGE value) : textPage(value) {}
    ~TextPageHandle() { if (textPage) FPDFText_ClosePage(textPage); }
    TextPageHandle(const TextPageHandle&) = delete;
    TextPageHandle& operator=(const TextPageHandle&) = delete;
    FPDF_TEXTPAGE get() const noexcept { return textPage; }
    explicit operator bool() const noexcept { return textPage != nullptr; }
    FPDF_TEXTPAGE textPage{nullptr};
};

struct BitmapHandle {
    explicit BitmapHandle(FPDF_BITMAP value) : bitmap(value) {}
    ~BitmapHandle() { if (bitmap) FPDFBitmap_Destroy(bitmap); }
    BitmapHandle(const BitmapHandle&) = delete;
    BitmapHandle& operator=(const BitmapHandle&) = delete;
    FPDF_BITMAP get() const noexcept { return bitmap; }
    explicit operator bool() const noexcept { return bitmap != nullptr; }
    FPDF_BITMAP bitmap{nullptr};
};

struct SearchHandle {
    explicit SearchHandle(FPDF_SCHHANDLE value) : handle(value) {}
    ~SearchHandle() { if (handle) FPDFText_FindClose(handle); }
    SearchHandle(const SearchHandle&) = delete;
    SearchHandle& operator=(const SearchHandle&) = delete;
    FPDF_SCHHANDLE get() const noexcept { return handle; }
    explicit operator bool() const noexcept { return handle != nullptr; }
    FPDF_SCHHANDLE handle{nullptr};
};

// Bound a single render allocation to 64 MiB of BGRA pixel storage.
constexpr int kMaxBitmapDimension = 12000;
constexpr std::size_t kMaxBitmapBytes = 64u * 1024u * 1024u;

struct PdfiumDocState {
    FPDF_DOCUMENT doc{nullptr};
    std::filesystem::path filePath;
    uint64_t fileSizeBytes{0};
    int pageCount{0};
    /// PDFium documents must not be used concurrently. This mutex serializes
    /// every operation on one document; independent documents can render in
    /// parallel because each owns a distinct mutex and PDFium handle.
    mutable std::mutex mutex;

    ~PdfiumDocState() {
        std::lock_guard lock(mutex);
        if (doc) {
            FPDF_CloseDocument(doc);
            doc = nullptr;
        }
    }
};

class PdfiumPage final : public IPdfPage {
public:
    PdfiumPage(std::shared_ptr<PdfiumDocState> state, core::PageIndex index, core::SizeF sizePt)
        : state_(std::move(state))
        , index_(index)
        , sizePt_(sizePt) {}

    core::PageIndex index() const noexcept override { return index_; }
    core::SizeF sizePoints() const noexcept override { return sizePt_; }

    core::Result<RenderedBitmap> render(
        const RenderOptions& options,
        const std::atomic_bool* cancelFlag) const override {
        auto cancelled = [&]() {
            return cancelFlag && cancelFlag->load(std::memory_order_relaxed);
        };
        if (cancelled()) {
            return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Render cancelled"));
        }
        if (!std::isfinite(options.scale) || options.scale <= 0.0 ||
            !std::isfinite(options.dpi) || options.dpi <= 0.0) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "Invalid render scale or DPI"));
        }

        std::lock_guard lock(state_->mutex);
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }

        PageHandle page(FPDF_LoadPage(state_->doc, index_));
        if (!page) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidPdf, "Failed to load PDF page"));
        }
        if (cancelled()) {
            return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Render cancelled"));
        }

        const bool swapWH = (options.rotation == core::Rotation::Deg90 || options.rotation == core::Rotation::Deg270);
        const double ptW = swapWH ? sizePt_.height : sizePt_.width;
        const double ptH = swapWH ? sizePt_.width : sizePt_.height;
        const double scale = (options.dpi / 72.0) * options.scale;
        const double rawW = ptW * scale;
        const double rawH = ptH * scale;

        if (!std::isfinite(rawW) || !std::isfinite(rawH) || rawW <= 0.0 || rawH <= 0.0) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "Invalid page dimensions"));
        }
        if (rawW > kMaxBitmapDimension || rawH > kMaxBitmapDimension) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::OutOfMemory,
                "Requested page bitmap exceeds the configured dimension limit"));
        }

        const int pxW = std::max(1, static_cast<int>(std::llround(rawW)));
        const int pxH = std::max(1, static_cast<int>(std::llround(rawH)));
        const std::size_t stride = static_cast<std::size_t>(pxW) * 4u;
        const std::size_t height = static_cast<std::size_t>(pxH);
        if (height > std::numeric_limits<std::size_t>::max() / stride ||
            stride * height > kMaxBitmapBytes) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::OutOfMemory,
                "Requested page bitmap exceeds the 64 MiB per-render memory limit"));
        }
        const std::size_t byteCount = stride * height;

        RenderedBitmap bitmap;
        bitmap.width = pxW;
        bitmap.height = pxH;
        bitmap.strideBytes = static_cast<int>(stride);
        bitmap.format = PixelFormat::BGRA8888;
        try {
            bitmap.pixels.resize(byteCount);
        } catch (const std::bad_alloc&) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::OutOfMemory, "Unable to allocate the requested page bitmap"));
        }

        BitmapHandle fpdfBitmap(FPDFBitmap_CreateEx(
            pxW, pxH, FPDFBitmap_BGRA, bitmap.pixels.data(), static_cast<int>(stride)));
        if (!fpdfBitmap) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::OutOfMemory, "Failed to create PDFium bitmap"));
        }

        const FPDF_DWORD bgArgb =
            (static_cast<FPDF_DWORD>(options.backgroundColor.a) << 24) |
            (static_cast<FPDF_DWORD>(options.backgroundColor.r) << 16) |
            (static_cast<FPDF_DWORD>(options.backgroundColor.g) << 8) |
            static_cast<FPDF_DWORD>(options.backgroundColor.b);
        FPDFBitmap_FillRect(fpdfBitmap.get(), 0, 0, pxW, pxH, bgArgb);

        int rotation = 0;
        if (options.rotation == core::Rotation::Deg90) rotation = 1;
        else if (options.rotation == core::Rotation::Deg180) rotation = 2;
        else if (options.rotation == core::Rotation::Deg270) rotation = 3;

        int flags = FPDF_LCD_TEXT;
        if (options.renderAnnotations) flags |= FPDF_ANNOT;

        // PDFium does not expose a mid-render cancellation hook. The flag is
        // checked immediately before and after this call; the scheduler also
        // drops the result if cancellation arrives while rendering.
        FPDF_RenderPageBitmap(fpdfBitmap.get(), page.get(), 0, 0, pxW, pxH, rotation, flags);

        if (cancelled()) {
            return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Render cancelled"));
        }
        return bitmap;
    }

    core::Result<std::string> extractText() const override {
        std::lock_guard lock(state_->mutex);
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        PageHandle page(FPDF_LoadPage(state_->doc, index_));
        if (!page) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidPdf, "Failed to load PDF page"));
        }
        TextPageHandle textPage(FPDFText_LoadPage(page.get()));
        if (!textPage) {
            return std::string{};
        }
        const int count = FPDFText_CountChars(textPage.get());
        return textAt(textPage.get(), 0, count);
    }

private:
    std::shared_ptr<PdfiumDocState> state_;
    core::PageIndex index_;
    core::SizeF sizePt_;
};

class PdfiumDocument final : public IPdfDocument {
public:
    explicit PdfiumDocument(std::shared_ptr<PdfiumDocState> state)
        : state_(std::move(state)) {}

    int pageCount() const noexcept override {
        return state_ ? state_->pageCount : 0;
    }

    domain::DocumentMetadata metadata() const override {
        std::lock_guard lock(state_->mutex);
        domain::DocumentMetadata meta;
        meta.fileSizeBytes = state_->fileSizeBytes;
        if (!state_->doc) return meta;

        meta.pageCount = state_->pageCount;
        meta.title = readMetaText(state_->doc, "Title");
        meta.author = readMetaText(state_->doc, "Author");
        meta.subject = readMetaText(state_->doc, "Subject");
        meta.keywords = readMetaText(state_->doc, "Keywords");
        meta.creator = readMetaText(state_->doc, "Creator");
        meta.producer = readMetaText(state_->doc, "Producer");
        meta.creationDate = readMetaText(state_->doc, "CreationDate");
        meta.modificationDate = readMetaText(state_->doc, "ModDate");

        int version = 0;
        if (FPDF_GetFileVersion(state_->doc, &version)) {
            meta.pdfVersion = std::to_string(version / 10) + "." + std::to_string(version % 10);
        }
        return meta;
    }

    core::Result<std::shared_ptr<IPdfPage>> page(core::PageIndex index) const override {
        std::lock_guard lock(state_->mutex);
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        if (index < 0 || index >= state_->pageCount) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Page index out of range"));
        }
        FS_SIZEF size{};
        if (!FPDF_GetPageSizeByIndexF(state_->doc, index, &size) ||
            !std::isfinite(size.width) || !std::isfinite(size.height) ||
            size.width <= 0.0f || size.height <= 0.0f) {
            size.width = 612.0f;
            size.height = 792.0f;
        }
        return std::make_shared<PdfiumPage>(
            state_, index, core::SizeF{static_cast<double>(size.width), static_cast<double>(size.height)});
    }

    core::Result<std::vector<core::SizeF>> pageSizes() const override {
        std::lock_guard lock(state_->mutex);
        std::vector<core::SizeF> sizes;
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        sizes.reserve(static_cast<std::size_t>(state_->pageCount));
        for (int i = 0; i < state_->pageCount; ++i) {
            FS_SIZEF size{};
            if (!FPDF_GetPageSizeByIndexF(state_->doc, i, &size) ||
                !std::isfinite(size.width) || !std::isfinite(size.height) ||
                size.width <= 0.0f || size.height <= 0.0f) {
                sizes.push_back({612.0, 792.0});
            } else {
                sizes.push_back({static_cast<double>(size.width), static_cast<double>(size.height)});
            }
        }
        return sizes;
    }

    core::Result<std::vector<domain::OutlineItem>> outline() const override {
        std::lock_guard lock(state_->mutex);
        std::vector<domain::OutlineItem> items;
        if (!state_->doc) return items;

        auto collect = [&](auto& self, FPDF_BOOKMARK bookmark, std::vector<domain::OutlineItem>& out) -> void {
            while (bookmark) {
                domain::OutlineItem item;
                item.title = readBookmarkTitle(bookmark);
                if (FPDF_DEST dest = FPDFBookmark_GetDest(state_->doc, bookmark); dest) {
                    item.pageIndex = FPDFDest_GetDestPageIndex(state_->doc, dest);
                }
                if (FPDF_BOOKMARK child = FPDFBookmark_GetFirstChild(state_->doc, bookmark); child) {
                    self(self, child, item.children);
                }
                out.push_back(std::move(item));
                bookmark = FPDFBookmark_GetNextSibling(state_->doc, bookmark);
            }
        };
        if (FPDF_BOOKMARK root = FPDFBookmark_GetFirstChild(state_->doc, nullptr)) {
            collect(collect, root, items);
        }
        return items;
    }

    core::Result<std::vector<domain::AttachmentInfo>> attachments() const override {
        std::lock_guard lock(state_->mutex);
        std::vector<domain::AttachmentInfo> out;
        if (!state_->doc) return out;
        const int count = FPDFDoc_GetAttachmentCount(state_->doc);
        for (int i = 0; i < count; ++i) {
            FPDF_ATTACHMENT attachment = FPDFDoc_GetAttachment(state_->doc, i);
            if (!attachment) continue;
            domain::AttachmentInfo info;
            info.name = readAttachmentName(attachment);
            out.push_back(std::move(info));
        }
        return out;
    }

    core::Result<std::vector<domain::SearchResult>> search(
        const std::string& query,
        bool caseSensitive) const override {
        SearchOptions options;
        options.query = query;
        options.caseSensitive = caseSensitive;

        std::lock_guard lock(state_->mutex);
        std::vector<domain::SearchResult> results;
        if (!state_->doc || query.empty()) return results;

        for (int i = 0; i < state_->pageCount; ++i) {
            auto pageResult = searchPageLocked(i, options, nullptr);
            if (!pageResult.has_value()) {
                return std::unexpected(pageResult.error());
            }
            for (auto& result : *pageResult) {
                results.push_back(std::move(result));
            }
        }
        return results;
    }

    core::Result<std::vector<domain::SearchResult>> searchPage(
        core::PageIndex index,
        const SearchOptions& options,
        const std::atomic_bool* cancelFlag) const override {
        std::lock_guard lock(state_->mutex);
        return searchPageLocked(index, options, cancelFlag);
    }

private:
    core::Result<std::vector<domain::SearchResult>> searchPageLocked(
        core::PageIndex index,
        const SearchOptions& options,
        const std::atomic_bool* cancelFlag) const {
        auto cancelled = [&]() {
            return cancelFlag && cancelFlag->load(std::memory_order_relaxed);
        };
        if (cancelled()) {
            return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Search cancelled"));
        }
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        if (index < 0 || index >= state_->pageCount) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Page index out of range"));
        }

        std::vector<domain::SearchResult> results;
        if (options.query.empty()) return results;

        PageHandle page(FPDF_LoadPage(state_->doc, index));
        if (!page) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidPdf, "Failed to load PDF page"));
        }
        TextPageHandle textPage(FPDFText_LoadPage(page.get()));
        if (!textPage) {
            return results;
        }

        const auto queryUtf16 = core::utf8ToUtf16Buffer(options.query);
        unsigned long flags = 0;
        if (options.caseSensitive) flags |= FPDF_MATCHCASE;
        if (options.wholeWord) flags |= FPDF_MATCHWHOLEWORD;

        SearchHandle search(FPDFText_FindStart(textPage.get(), queryUtf16.data(), flags, 0));
        if (!search) {
            return results;
        }

        const int characterCount = FPDFText_CountChars(textPage.get());
        const int limit = options.maxResults > 0 ? options.maxResults : std::numeric_limits<int>::max();

        while (FPDFText_FindNext(search.get())) {
            if (static_cast<int>(results.size()) >= limit) break;
            if (cancelled()) {
                return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Search cancelled"));
            }

            const int start = FPDFText_GetSchResultIndex(search.get());
            const int matchCount = FPDFText_GetSchCount(search.get());
            if (start < 0 || matchCount <= 0) continue;

            domain::SearchResult result;
            result.pageIndex = index;
            result.matchText = normaliseWhitespace(textAt(textPage.get(), start, matchCount));
            if (result.matchText.empty()) {
                result.matchText = options.query;
            }

            const int contextStart = std::max(0, start - 40);
            const int contextEnd = std::min(characterCount, start + matchCount + 80);
            result.contextSnippet = normaliseWhitespace(
                textAt(textPage.get(), contextStart, std::max(0, contextEnd - contextStart)));

            const int rectCount = FPDFText_CountRects(textPage.get(), start, matchCount);
            const int rectLimit = std::min(rectCount, 64);
            result.boundingBoxes.reserve(static_cast<std::size_t>(rectLimit));
            for (int rectIndex = 0; rectIndex < rectLimit; ++rectIndex) {
                double left = 0.0;
                double top = 0.0;
                double right = 0.0;
                double bottom = 0.0;
                if (FPDFText_GetRect(textPage.get(), rectIndex, &left, &top, &right, &bottom)) {
                    result.boundingBoxes.push_back(
                        {left, top, std::max(0.0, right - left), std::max(0.0, bottom - top)});
                }
            }

            results.push_back(std::move(result));
        }
        return results;
    }

    std::shared_ptr<PdfiumDocState> state_;
};

} // namespace

PdfiumEngine::PdfiumEngine() {
    retainPdfium();
}

PdfiumEngine::~PdfiumEngine() {
    releasePdfium();
}

std::string PdfiumEngine::engineName() const {
    return "PDFium";
}

std::string PdfiumEngine::engineVersion() const {
    return "chromium/8179";
}

bool PdfiumEngine::isAvailable() const noexcept {
    return true;
}

std::string PdfiumEngine::unavailableReason() const {
    return {};
}

core::Result<std::shared_ptr<IPdfDocument>> PdfiumEngine::openDocument(
    const std::filesystem::path& filePath,
    const OpenDocumentOptions& options) {
    std::error_code ec;
    if (!std::filesystem::exists(filePath, ec) || !std::filesystem::is_regular_file(filePath, ec)) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::FileNotFound,
            "PDF file not found",
            filePath.string()));
    }

    const uint64_t size = std::filesystem::file_size(filePath, ec);
    if (ec || size == 0) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::InvalidPdf,
            "PDF file is empty or unreadable",
            filePath.string()));
    }

    const auto u8 = filePath.u8string();
    const std::string pathUtf8(reinterpret_cast<const char*>(u8.data()), u8.size());
    const char* password = options.password.empty() ? nullptr : options.password.c_str();
    FPDF_DOCUMENT document = FPDF_LoadDocument(pathUtf8.c_str(), password);
    if (!document) {
        const unsigned long err = FPDF_GetLastError();
        if (err == FPDF_ERR_PASSWORD) {
            return std::unexpected(core::Error::make(
                options.password.empty() ? core::ErrorCode::PasswordRequired : core::ErrorCode::InvalidPassword,
                options.password.empty() ? "Password required to open PDF" : "Incorrect PDF password",
                pathUtf8));
        }
        if (err == FPDF_ERR_FILE) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied,
                "Cannot read PDF file",
                pathUtf8));
        }
        return std::unexpected(core::Error::make(
            core::ErrorCode::InvalidPdf,
            "Invalid or corrupted PDF document",
            pathUtf8));
    }

    auto state = std::make_shared<PdfiumDocState>();
    state->doc = document;
    state->filePath = filePath;
    state->fileSizeBytes = size;
    state->pageCount = FPDF_GetPageCount(document);

    return std::make_shared<PdfiumDocument>(std::move(state));
}

} // namespace openpdf::engine::pdfium
