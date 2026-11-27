#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include <fpdf_attachment.h>
#include <fpdf_doc.h>
#include <fpdf_text.h>
#include <fpdfview.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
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

std::string utf16ToUtf8(const unsigned short* utf16, unsigned long byteLen) {
    if (!utf16 || byteLen <= 2) return {};
    std::string out;
    const unsigned long count = byteLen / 2;
    for (unsigned long i = 0; i < count; ++i) {
        const uint16_t ch = utf16[i];
        if (ch == 0) break;
        if (ch < 0x80) {
            out.push_back(static_cast<char>(ch));
        } else if (ch < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (ch >> 6)));
            out.push_back(static_cast<char>(0x80 | (ch & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (ch >> 12)));
            out.push_back(static_cast<char>(0x80 | ((ch >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (ch & 0x3F)));
        }
    }
    return out;
}

std::vector<unsigned short> utf8ToUtf16(const std::string& s) {
    std::vector<unsigned short> out;
    out.reserve(s.size() + 1);
    for (unsigned char c : s) {
        out.push_back(static_cast<unsigned short>(c));
    }
    out.push_back(0);
    return out;
}

struct PdfiumDocState {
    FPDF_DOCUMENT doc{nullptr};
    std::filesystem::path filePath;
    uint64_t fileSizeBytes{0};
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
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Render cancelled"));
        }

        std::lock_guard lock(state_->mutex);
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(core::Error::make(core::ErrorCode::Cancelled, "Render cancelled"));
        }

        FPDF_PAGE page = FPDF_LoadPage(state_->doc, index_);
        if (!page) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidPdf, "Failed to load PDF page"));
        }

        const bool swapWH = (options.rotation == core::Rotation::Deg90 || options.rotation == core::Rotation::Deg270);
        const double ptW = swapWH ? sizePt_.height : sizePt_.width;
        const double ptH = swapWH ? sizePt_.width : sizePt_.height;
        const double scale = (options.dpi / 72.0) * options.scale;
        const int pxW = std::max(1, static_cast<int>(std::round(ptW * scale)));
        const int pxH = std::max(1, static_cast<int>(std::round(ptH * scale)));

        RenderedBitmap bmp;
        bmp.width = pxW;
        bmp.height = pxH;
        bmp.strideBytes = pxW * 4;
        bmp.format = PixelFormat::BGRA8888;
        bmp.pixels.resize(static_cast<std::size_t>(bmp.strideBytes) * pxH);

        FPDF_BITMAP fpdfBmp = FPDFBitmap_CreateEx(
            pxW, pxH, FPDFBitmap_BGRA, bmp.pixels.data(), bmp.strideBytes);
        if (!fpdfBmp) {
            FPDF_ClosePage(page);
            return std::unexpected(core::Error::make(core::ErrorCode::OutOfMemory, "Failed to create PDFium bitmap"));
        }

        const FPDF_DWORD bgArgb =
            (static_cast<FPDF_DWORD>(options.backgroundColor.a) << 24) |
            (static_cast<FPDF_DWORD>(options.backgroundColor.r) << 16) |
            (static_cast<FPDF_DWORD>(options.backgroundColor.g) << 8) |
            static_cast<FPDF_DWORD>(options.backgroundColor.b);
        FPDFBitmap_FillRect(fpdfBmp, 0, 0, pxW, pxH, bgArgb);

        int rot = 0;
        if (options.rotation == core::Rotation::Deg90) rot = 1;
        else if (options.rotation == core::Rotation::Deg180) rot = 2;
        else if (options.rotation == core::Rotation::Deg270) rot = 3;

        int flags = FPDF_LCD_TEXT;
        if (options.renderAnnotations) flags |= FPDF_ANNOT;

        FPDF_RenderPageBitmap(fpdfBmp, page, 0, 0, pxW, pxH, rot, flags);
        FPDFBitmap_Destroy(fpdfBmp);
        FPDF_ClosePage(page);

        return bmp;
    }

    core::Result<std::string> extractText() const override {
        std::lock_guard lock(state_->mutex);
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        FPDF_PAGE page = FPDF_LoadPage(state_->doc, index_);
        if (!page) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidPdf, "Failed to load PDF page"));
        }
        FPDF_TEXTPAGE textPage = FPDFText_LoadPage(page);
        if (!textPage) {
            FPDF_ClosePage(page);
            return std::string{};
        }
        const int count = FPDFText_CountChars(textPage);
        std::string result;
        if (count > 0) {
            std::vector<unsigned short> buf(static_cast<std::size_t>(count) + 1, 0);
            const int written = FPDFText_GetText(textPage, 0, count, buf.data());
            if (written > 0) {
                result = utf16ToUtf8(buf.data(), static_cast<unsigned long>(written) * 2);
            }
        }
        FPDFText_ClosePage(textPage);
        FPDF_ClosePage(page);
        return result;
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
        std::lock_guard lock(state_->mutex);
        return state_->doc ? FPDF_GetPageCount(state_->doc) : 0;
    }

    domain::DocumentMetadata metadata() const override {
        std::lock_guard lock(state_->mutex);
        domain::DocumentMetadata meta;
        meta.fileSizeBytes = state_->fileSizeBytes;
        if (!state_->doc) return meta;

        meta.pageCount = FPDF_GetPageCount(state_->doc);
        auto readTag = [&](const char* tag) -> std::string {
            const unsigned long len = FPDF_GetMetaText(state_->doc, tag, nullptr, 0);
            if (len <= 2) return {};
            std::vector<unsigned short> buf(len / 2 + 1, 0);
            FPDF_GetMetaText(state_->doc, tag, buf.data(), len);
            return utf16ToUtf8(buf.data(), len);
        };
        meta.title = readTag("Title");
        meta.author = readTag("Author");
        meta.subject = readTag("Subject");
        meta.keywords = readTag("Keywords");
        meta.creator = readTag("Creator");
        meta.producer = readTag("Producer");
        meta.creationDate = readTag("CreationDate");
        meta.modificationDate = readTag("ModDate");

        int ver = 0;
        if (FPDF_GetFileVersion(state_->doc, &ver)) {
            meta.pdfVersion = std::to_string(ver / 10) + "." + std::to_string(ver % 10);
        }
        return meta;
    }

    core::Result<std::shared_ptr<IPdfPage>> page(core::PageIndex index) override {
        std::lock_guard lock(state_->mutex);
        if (!state_->doc) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Document is closed"));
        }
        const int count = FPDF_GetPageCount(state_->doc);
        if (index < 0 || index >= count) {
            return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Page index out of range"));
        }
        FS_SIZEF sz{};
        if (!FPDF_GetPageSizeByIndexF(state_->doc, index, &sz)) {
            sz.width = 612.0f;
            sz.height = 792.0f;
        }
        return std::make_shared<PdfiumPage>(state_, index, core::SizeF{sz.width, sz.height});
    }

    core::Result<std::vector<domain::OutlineItem>> outline() const override {
        std::lock_guard lock(state_->mutex);
        std::vector<domain::OutlineItem> items;
        if (!state_->doc) return items;

        auto collect = [&](auto& self, FPDF_BOOKMARK bm, std::vector<domain::OutlineItem>& out) -> void {
            while (bm) {
                domain::OutlineItem item;
                const unsigned long len = FPDFBookmark_GetTitle(bm, nullptr, 0);
                if (len > 2) {
                    std::vector<unsigned short> buf(len / 2 + 1, 0);
                    FPDFBookmark_GetTitle(bm, buf.data(), len);
                    item.title = utf16ToUtf8(buf.data(), len);
                }
                FPDF_DEST dest = FPDFBookmark_GetDest(state_->doc, bm);
                if (dest) {
                    item.pageIndex = FPDFDest_GetDestPageIndex(state_->doc, dest);
                }
                if (FPDF_BOOKMARK child = FPDFBookmark_GetFirstChild(state_->doc, bm)) {
                    self(self, child, item.children);
                }
                out.push_back(std::move(item));
                bm = FPDFBookmark_GetNextSibling(state_->doc, bm);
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
            FPDF_ATTACHMENT att = FPDFDoc_GetAttachment(state_->doc, i);
            if (!att) continue;
            domain::AttachmentInfo info;
            const unsigned long len = FPDFAttachment_GetName(att, nullptr, 0);
            if (len > 2) {
                std::vector<unsigned short> buf(len / 2 + 1, 0);
                FPDFAttachment_GetName(att, buf.data(), len);
                info.name = utf16ToUtf8(buf.data(), len);
            }
            out.push_back(std::move(info));
        }
        return out;
    }

    core::Result<std::vector<domain::SearchResult>> search(
        const std::string& query,
        bool caseSensitive) const override {
        std::lock_guard lock(state_->mutex);
        std::vector<domain::SearchResult> results;
        if (!state_->doc || query.empty()) return results;

        const auto utf16Query = utf8ToUtf16(query);
        const int count = FPDF_GetPageCount(state_->doc);
        const unsigned long flags = caseSensitive ? FPDF_MATCHCASE : 0;

        for (int i = 0; i < count; ++i) {
            FPDF_PAGE page = FPDF_LoadPage(state_->doc, i);
            if (!page) continue;
            FPDF_TEXTPAGE textPage = FPDFText_LoadPage(page);
            if (textPage) {
                FPDF_SCHHANDLE sch = FPDFText_FindStart(textPage, utf16Query.data(), flags, 0);
                if (sch) {
                    while (FPDFText_FindNext(sch)) {
                        domain::SearchResult sr;
                        sr.pageIndex = i;
                        sr.matchText = query;
                        sr.contextSnippet = query;
                        results.push_back(std::move(sr));
                    }
                    FPDFText_FindClose(sch);
                }
                FPDFText_ClosePage(textPage);
            }
            FPDF_ClosePage(page);
        }
        return results;
    }

private:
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
    const char* pwd = options.password.empty() ? nullptr : options.password.c_str();
    FPDF_DOCUMENT doc = FPDF_LoadDocument(pathUtf8.c_str(), pwd);
    if (!doc) {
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
    state->doc = doc;
    state->filePath = filePath;
    state->fileSizeBytes = size;

    return std::make_shared<PdfiumDocument>(std::move(state));
}

} // namespace openpdf::engine::pdfium
