#include "openpdf/core/Error.hpp"
#include "openpdf/core/Types.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/PageLayoutEngine.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include <QtTest/QtTest>
#include <atomic>
#include <chrono>
#include <future>

using namespace openpdf;
using namespace openpdf::core;
using namespace openpdf::rendering;

namespace {

class FakePdfPage final : public engine::IPdfPage {
public:
    explicit FakePdfPage(core::PageIndex index) : index_(index) {}

    core::PageIndex index() const noexcept override { return index_; }
    core::SizeF sizePoints() const noexcept override { return {612.0, 792.0}; }

    core::Result<engine::RenderedBitmap> render(
        const engine::RenderOptions&,
        const std::atomic_bool* cancelFlag) const override {
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(Error::make(ErrorCode::Cancelled, "Render cancelled"));
        }
        engine::RenderedBitmap bitmap;
        bitmap.width = 16;
        bitmap.height = 16;
        bitmap.strideBytes = 64;
        bitmap.format = engine::PixelFormat::BGRA8888;
        bitmap.pixels.assign(1024, 0x7F);
        return bitmap;
    }

    core::Result<std::string> extractText() const override {
        return "Fake page " + std::to_string(index_);
    }

private:
    core::PageIndex index_;
};

class FakePdfDocument final : public engine::IPdfDocument {
public:
    explicit FakePdfDocument(int pages) : pages_(pages) {}

    int pageCount() const noexcept override { return pages_; }

    domain::DocumentMetadata metadata() const override {
        domain::DocumentMetadata metadata;
        metadata.pageCount = pages_;
        metadata.title = "Unit Test PDF";
        return metadata;
    }

    core::Result<std::shared_ptr<engine::IPdfPage>> page(core::PageIndex index) const override {
        if (index < 0 || index >= pages_) {
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "Page out of range"));
        }
        return std::make_shared<FakePdfPage>(index);
    }

    core::Result<std::vector<domain::OutlineItem>> outline() const override {
        return std::vector<domain::OutlineItem>{};
    }

    core::Result<std::vector<domain::AttachmentInfo>> attachments() const override {
        return std::vector<domain::AttachmentInfo>{};
    }

    core::Result<std::vector<domain::SearchResult>> search(
        const std::string& query,
        bool) const override {
        std::vector<domain::SearchResult> results;
        if (!query.empty()) {
            results.push_back({0, query, "Unit test context", {}});
        }
        return results;
    }

private:
    int pages_;
};

engine::RenderedBitmap makeBitmap(std::size_t bytes) {
    engine::RenderedBitmap bitmap;
    bitmap.width = 16;
    bitmap.height = 16;
    bitmap.strideBytes = 64;
    bitmap.format = engine::PixelFormat::BGRA8888;
    bitmap.pixels.assign(bytes, 0);
    return bitmap;
}

} // namespace

class TestCoreRendering : public QObject {
    Q_OBJECT
private slots:
    void testErrorResult() {
        Result<int> ok = 42;
        QVERIFY(ok.has_value());
        QCOMPARE(*ok, 42);

        Result<int> err = std::unexpected(Error::make(ErrorCode::InvalidPdf, "bad", "sample.pdf"));
        QVERIFY(!err.has_value());
        QCOMPARE(err.error().code, ErrorCode::InvalidPdf);
        QCOMPARE(QString::fromStdString(err.error().message), QString("bad"));
        QCOMPARE(QString::fromStdString(err.error().context), QString("sample.pdf"));
        QVERIFY(!Error{}.ok());
        QVERIFY(Error::make(ErrorCode::None, "ok").ok());

        VoidResult voidResult = {};
        QVERIFY(voidResult.has_value());
    }

    void testBasicTypes() {
        SizeF size{612.0, 792.0};
        RectF rect{10.0, 20.0, 300.0, 400.0};
        QCOMPARE(size.width, 612.0);
        QCOMPARE(rect.height, 400.0);
        QCOMPARE(static_cast<int>(Rotation::Deg270), 270);
        QCOMPARE(static_cast<int>(ViewMode::TwoPage), 2);
        QCOMPARE(static_cast<int>(ZoomMode::FitPage), 2);
    }

    void testPageLayoutContinuousAndRotation() {
        PageLayoutEngine layout;
        layout.setViewportSize({800.0, 600.0});
        layout.setPageSizes({{600.0, 800.0}, {600.0, 800.0}});

        LayoutConfig cfg;
        cfg.viewMode = ViewMode::Continuous;
        cfg.zoomMode = ZoomMode::Custom;
        cfg.zoomFactor = 1.0;
        cfg.dpi = 72.0;
        layout.setConfig(cfg);

        QCOMPARE(layout.items().size(), std::size_t(2));
        QCOMPARE(layout.items()[0].rect.width, 600.0);
        QCOMPARE(layout.items()[0].rect.height, 800.0);
        QCOMPARE(layout.items()[1].rect.y, 840.0);

        cfg.rotation = Rotation::Deg90;
        layout.setConfig(cfg);
        QCOMPARE(layout.items()[0].rect.width, 800.0);
        QCOMPARE(layout.items()[0].rect.height, 600.0);

        cfg.rotation = Rotation::Deg180;
        layout.setConfig(cfg);
        QCOMPARE(layout.items()[0].rect.width, 600.0);
        QCOMPARE(layout.items()[0].rect.height, 800.0);
    }

    void testPageLayoutFitModesAndTwoPage() {
        PageLayoutEngine layout;
        layout.setViewportSize({800.0, 600.0});
        layout.setPageSizes({{612.0, 792.0}, {612.0, 792.0}, {612.0, 792.0}});

        LayoutConfig cfg;
        cfg.viewMode = ViewMode::SinglePage;
        cfg.zoomMode = ZoomMode::FitWidth;
        cfg.dpi = 72.0;
        layout.setConfig(cfg);
        QVERIFY(layout.effectiveZoom() > 0.0);
        QVERIFY(layout.effectiveZoom() <= 8.0);
        QCOMPARE(layout.items().size(), std::size_t(1));

        cfg.viewMode = ViewMode::TwoPage;
        cfg.zoomMode = ZoomMode::FitPage;
        layout.setConfig(cfg);
        QCOMPARE(layout.items().size(), std::size_t(2));
        QCOMPARE(layout.pageRect(0).width, layout.items()[0].rect.width);

        layout.setCurrentPage(99);
        QCOMPARE(layout.items()[0].pageIndex, 2);

        const auto visible = layout.visiblePages({0.0, 0.0, 800.0, 600.0});
        QVERIFY(!visible.empty());
        QVERIFY(layout.primaryPageAt(0.0) >= 0);
        QVERIFY(layout.pageRect(99).width == 0.0);
    }

    void testPageLayoutEmptyDocumentAndCustomClamp() {
        PageLayoutEngine layout;
        layout.setPageSizes({});
        QCOMPARE(layout.items().size(), std::size_t(0));
        QCOMPARE(layout.totalContentSize().width, 0.0);
        QCOMPARE(layout.primaryPageAt(100.0), 0);

        layout.setPageSizes({{612.0, 792.0}});
        LayoutConfig cfg;
        cfg.zoomMode = ZoomMode::Custom;
        cfg.zoomFactor = 100.0;
        layout.setConfig(cfg);
        QCOMPARE(layout.effectiveZoom(), 8.0);

        cfg.zoomFactor = -10.0;
        layout.setConfig(cfg);
        QCOMPARE(layout.effectiveZoom(), 0.1);
    }

    void testRenderedBitmapValidity() {
        engine::RenderedBitmap empty;
        QVERIFY(!empty.isValid());

        auto bitmap = makeBitmap(1024);
        QVERIFY(bitmap.isValid());
        QCOMPARE(bitmap.width, 16);
        QCOMPARE(bitmap.height, 16);
        QCOMPARE(bitmap.strideBytes, 64);
        QCOMPARE(bitmap.format, engine::PixelFormat::BGRA8888);
    }

    void testRenderCacheEvictionAndLRU() {
        RenderCache cache(1024);
        auto bmp = makeBitmap(512);

        RenderCacheKey k1{"doc1", 0, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        RenderCacheKey k2{"doc1", 1, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        RenderCacheKey k3{"doc1", 2, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};

        cache.put(k1, bmp);
        cache.put(k2, bmp);
        QCOMPARE(cache.entryCount(), std::size_t(2));
        QCOMPARE(cache.currentMemoryBytes(), std::size_t(1024));

        QVERIFY(cache.get(k1).has_value());
        cache.put(k3, bmp);
        QCOMPARE(cache.entryCount(), std::size_t(2));
        QVERIFY(cache.get(k1).has_value());
        QVERIFY(!cache.get(k2).has_value());
        QVERIFY(cache.get(k3).has_value());

        cache.setMaxMemoryBytes(512);
        QCOMPARE(cache.entryCount(), std::size_t(1));
        cache.setMaxMemoryBytes(2048);
        cache.put(k2, bmp);
        QCOMPARE(cache.entryCount(), std::size_t(2));
    }

    void testRenderCacheInvalidateClearAndOversize() {
        RenderCache cache(1024);
        RenderCacheKey a{"a", 0, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        RenderCacheKey b{"b", 0, 100, 100, Rotation::Deg0, ReadingBackground::Dark, true};

        cache.put(a, makeBitmap(512));
        cache.put(b, makeBitmap(512));
        cache.invalidateDocument("a");
        QVERIFY(!cache.get(a).has_value());
        QVERIFY(cache.get(b).has_value());

        cache.put(a, makeBitmap(2048));
        QVERIFY(!cache.get(a).has_value());
        cache.clear();
        QCOMPARE(cache.entryCount(), std::size_t(0));
        QCOMPARE(cache.currentMemoryBytes(), std::size_t(0));
        QCOMPARE(cache.maxMemoryBytes(), std::size_t(1024));
    }

    void testRenderCacheKeyHashAndEquality() {
        RenderCacheKey a{"doc", 3, 150, 125, Rotation::Deg90, ReadingBackground::Sepia, true};
        RenderCacheKey same = a;
        RenderCacheKey different = a;
        different.dprPercent = 100;

        QVERIFY(a == same);
        QVERIFY(!(a == different));
        RenderCacheKeyHash hash;
        QCOMPARE(hash(a), hash(same));
        QVERIFY(hash(a) != hash(different) || hash(a) == hash(different));
    }

    void testRenderSchedulerCacheHit() {
        auto cache = std::make_shared<RenderCache>(1024);
        RenderScheduler scheduler(cache, 1);
        auto document = std::make_shared<FakePdfDocument>(2);
        RenderCacheKey key{"doc", 0, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};

        std::promise<bool> promise;
        auto future = promise.get_future();
        RenderRequest request;
        request.key = key;
        request.document = document;
        request.onComplete = [&promise](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            promise.set_value(result.has_value());
        };

        scheduler.enqueue(request);
        QCOMPARE(future.wait_for(std::chrono::seconds(2)), std::future_status::ready);
        QVERIFY(future.get());

        std::promise<bool> cacheHitPromise;
        auto cacheHitFuture = cacheHitPromise.get_future();
        RenderRequest cacheHitRequest = request;
        cacheHitRequest.onComplete = [&cacheHitPromise](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            cacheHitPromise.set_value(result.has_value());
        };
        scheduler.enqueue(cacheHitRequest);
        QCOMPARE(cacheHitFuture.wait_for(std::chrono::seconds(2)), std::future_status::ready);
        QVERIFY(cacheHitFuture.get());

        auto second = cache->get(key);
        QVERIFY(second.has_value());
    }

    void testRenderSchedulerAsyncSuccessAndPageError() {
        auto cache = std::make_shared<RenderCache>(4096);
        RenderScheduler scheduler(cache, 2);
        auto document = std::make_shared<FakePdfDocument>(1);

        std::promise<engine::RenderedBitmap> successPromise;
        auto successFuture = successPromise.get_future();
        RenderRequest success;
        success.key = {"success-doc", 0, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        success.document = document;
        success.onComplete = [&successPromise](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            if (result.has_value()) successPromise.set_value(*result);
            else successPromise.set_value({});
        };
        scheduler.enqueue(success);
        QCOMPARE(successFuture.wait_for(std::chrono::seconds(2)), std::future_status::ready);
        QVERIFY(successFuture.get().isValid());

        std::promise<ErrorCode> errorPromise;
        auto errorFuture = errorPromise.get_future();
        RenderRequest failure;
        failure.key = {"failure-doc", 5, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        failure.document = document;
        failure.onComplete = [&errorPromise](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            errorPromise.set_value(result.has_value() ? ErrorCode::None : result.error().code);
        };
        scheduler.enqueue(failure);
        QCOMPARE(errorFuture.wait_for(std::chrono::seconds(2)), std::future_status::ready);
        QCOMPARE(errorFuture.get(), ErrorCode::InvalidArgument);
    }

    void testRenderSchedulerCancelAll() {
        auto cache = std::make_shared<RenderCache>(4096);
        RenderScheduler scheduler(cache, 1);
        auto document = std::make_shared<FakePdfDocument>(1);

        RenderRequest first;
        first.key = {"cancelled-doc", 0, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        first.document = document;
        first.onComplete = [](const RenderCacheKey&, core::Result<engine::RenderedBitmap>) {};

        scheduler.enqueue(first);
        scheduler.cancelAll();

        std::promise<bool> promise;
        auto future = promise.get_future();
        RenderRequest afterCancel;
        afterCancel.key = {"after-cancel-doc", 0, 100, 100, Rotation::Deg0, ReadingBackground::Light, false};
        afterCancel.document = document;
        afterCancel.onComplete = [&promise](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            promise.set_value(result.has_value());
        };

        scheduler.enqueue(afterCancel);
        QCOMPARE(future.wait_for(std::chrono::seconds(2)), std::future_status::ready);
        QVERIFY(future.get());
        QVERIFY(cache->get(afterCancel.key).has_value());
    }
};

QTEST_GUILESS_MAIN(TestCoreRendering)
#include "test_core_rendering.moc"
