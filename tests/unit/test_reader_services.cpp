#include "openpdf/core/Unicode.hpp"
#include "openpdf/domain/DocumentStructures.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/PageLayoutEngine.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "reader/DocumentCanvas.hpp"
#include "reader/PageListModel.hpp"
#include "reader/SearchController.hpp"
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QThread>
#include <QtTest/QtTest>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <future>
#include <mutex>
#include <random>
#include <thread>

using namespace openpdf;
using namespace openpdf::core;
using namespace openpdf::rendering;

namespace {

engine::RenderedBitmap makeBitmap(std::size_t bytes = 1024, int width = 16, int height = 16) {
    engine::RenderedBitmap bitmap;
    bitmap.width = width;
    bitmap.height = height;
    bitmap.strideBytes = width * 4;
    bitmap.format = engine::PixelFormat::BGRA8888;
    bitmap.pixels.assign(bytes, 0x40);
    return bitmap;
}

class SimplePage final : public engine::IPdfPage {
public:
    explicit SimplePage(core::PageIndex index, core::SizeF size = {612.0, 792.0})
        : index_(index), size_(size) {}

    core::PageIndex index() const noexcept override { return index_; }
    core::SizeF sizePoints() const noexcept override { return size_; }

    core::Result<engine::RenderedBitmap> render(
        const engine::RenderOptions&,
        const std::atomic_bool* cancelFlag) const override {
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(Error::make(ErrorCode::Cancelled, "cancelled"));
        }
        return makeBitmap();
    }

    core::Result<std::string> extractText() const override { return "text"; }

private:
    core::PageIndex index_;
    core::SizeF size_;
};

class SimpleDocument final : public engine::IPdfDocument {
public:
    explicit SimpleDocument(int pages) : pages_(pages) {}

    int pageCount() const noexcept override { return pages_; }

    domain::DocumentMetadata metadata() const override {
        domain::DocumentMetadata metadata;
        metadata.pageCount = pages_;
        metadata.title = "Reader services fixture";
        return metadata;
    }

    core::Result<std::shared_ptr<engine::IPdfPage>> page(core::PageIndex index) const override {
        if (index < 0 || index >= pages_) {
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "out of range"));
        }
        return std::make_shared<SimplePage>(index);
    }

    core::Result<std::vector<core::SizeF>> pageSizes() const override {
        pageSizesCalls.fetch_add(1, std::memory_order_relaxed);
        if (QCoreApplication::instance() &&
            QThread::currentThread() == QCoreApplication::instance()->thread()) {
            pageSizesOnGuiThread.store(true, std::memory_order_relaxed);
        }
        std::vector<core::SizeF> sizes;
        sizes.reserve(static_cast<std::size_t>(pages_));
        for (int i = 0; i < pages_; ++i) {
            sizes.push_back({600.0 + (i % 7) * 10.0, 800.0 + (i % 5) * 20.0});
        }
        return sizes;
    }

    core::Result<std::vector<domain::OutlineItem>> outline() const override { return {}; }
    core::Result<std::vector<domain::AttachmentInfo>> attachments() const override { return {}; }

    core::Result<std::vector<domain::SearchResult>> search(
        const std::string& query,
        bool) const override {
        std::vector<domain::SearchResult> out;
        if (query.empty()) return out;
        for (int i = 0; i < pages_; ++i) {
            out.push_back({i, query, "context", {}});
        }
        return out;
    }

    core::Result<std::vector<domain::SearchResult>> searchPage(
        core::PageIndex index,
        const engine::SearchOptions& options,
        const std::atomic_bool* cancelFlag) const override {
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(Error::make(ErrorCode::Cancelled, "cancelled"));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(searchDelayMs));
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(Error::make(ErrorCode::Cancelled, "cancelled"));
        }
        std::vector<domain::SearchResult> out;
        if (!options.query.empty() && index >= 0 && index < pages_) {
            out.push_back({index, options.query, "context", {{10.0, 10.0, 50.0, 12.0}}});
        }
        return out;
    }

    int searchDelayMs{0};
    mutable std::atomic<int> pageSizesCalls{0};
    mutable std::atomic_bool pageSizesOnGuiThread{false};

private:
    int pages_;
};

struct RenderGate {
    std::mutex mutex;
    std::condition_variable cv;
    bool open{false};
    std::atomic<int> started{0};

    void release() {
        {
            std::lock_guard lock(mutex);
            open = true;
        }
        cv.notify_all();
    }
};

class GatedPage final : public engine::IPdfPage {
public:
    GatedPage(core::PageIndex index, std::shared_ptr<RenderGate> gate)
        : index_(index), gate_(std::move(gate)) {}

    core::PageIndex index() const noexcept override { return index_; }
    core::SizeF sizePoints() const noexcept override { return {612.0, 792.0}; }

    core::Result<engine::RenderedBitmap> render(
        const engine::RenderOptions&,
        const std::atomic_bool* cancelFlag) const override {
        gate_->started.fetch_add(1);
        while (true) {
            if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
                return std::unexpected(Error::make(ErrorCode::Cancelled, "cancelled"));
            }
            {
                std::lock_guard lock(gate_->mutex);
                if (gate_->open) break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            return std::unexpected(Error::make(ErrorCode::Cancelled, "cancelled"));
        }
        return makeBitmap();
    }

    core::Result<std::string> extractText() const override { return {}; }

private:
    core::PageIndex index_;
    std::shared_ptr<RenderGate> gate_;
};

class GatedDocument final : public engine::IPdfDocument {
public:
    explicit GatedDocument(std::shared_ptr<RenderGate> gate)
        : gate_(std::move(gate)) {}

    int pageCount() const noexcept override { return 1; }
    domain::DocumentMetadata metadata() const override { return {}; }

    core::Result<std::shared_ptr<engine::IPdfPage>> page(core::PageIndex index) const override {
        if (index != 0) {
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "out of range"));
        }
        return std::make_shared<GatedPage>(0, gate_);
    }

    core::Result<std::vector<core::SizeF>> pageSizes() const override {
        return std::vector<core::SizeF>{{612.0, 792.0}};
    }
    core::Result<std::vector<domain::OutlineItem>> outline() const override { return {}; }
    core::Result<std::vector<domain::AttachmentInfo>> attachments() const override { return {}; }
    core::Result<std::vector<domain::SearchResult>> search(const std::string&, bool) const override {
        return {};
    }

private:
    std::shared_ptr<RenderGate> gate_;
};

RenderCacheKey keyFor(const std::string& documentId, int page, bool thumbnail = false) {
    RenderCacheKey key;
    key.documentId = documentId;
    key.pageIndex = page;
    key.scalePercent = thumbnail ? 10 : 100;
    key.dprPercent = 100;
    key.rotation = Rotation::Deg0;
    key.background = ReadingBackground::Light;
    key.isThumbnail = thumbnail;
    return key;
}

} // namespace

class TestReaderServices : public QObject {
    Q_OBJECT
private slots:
    void testUnicodeConversion() {
        const std::u16string unicode = u"ASCII \u00E9 \u4E2D \U0001F600";
        const std::string utf8 = utf16ToUtf8(unicode);
        QVERIFY(utf8.find("\xF0\x9F\x98\x80") != std::string::npos);

        const auto roundTrip = utf8ToUtf16(utf8);
        QCOMPARE(roundTrip, unicode);

        const uint16_t loneSurrogate[] = {0xD800, 0x0041};
        const auto replaced = utf16ToUtf8(loneSurrogate, 2);
        QVERIFY(replaced.find("\xEF\xBF\xBD") != std::string::npos);
        QVERIFY(replaced.find('A') != std::string::npos);

        const auto buffer = utf8ToUtf16Buffer("A");
        QCOMPARE(buffer.size(), std::size_t(2));
        QCOMPARE(buffer.back(), uint16_t(0));
    }

    void testLargeDocumentLayoutBinarySearch() {
        constexpr int pageCount = 100000;
        std::vector<core::SizeF> sizes;
        sizes.reserve(pageCount);
        for (int i = 0; i < pageCount; ++i) {
            sizes.push_back({500.0 + (i % 7) * 13.0, 700.0 + (i % 5) * 23.0});
        }

        PageLayoutEngine layout;
        LayoutConfig config;
        config.viewMode = ViewMode::Continuous;
        config.zoomMode = ZoomMode::Custom;
        config.zoomFactor = 1.0;
        config.dpi = 72.0;

        QElapsedTimer buildTimer;
        buildTimer.start();
        layout.configure(config, {1000.0, 800.0}, sizes);
        const qint64 buildMs = buildTimer.elapsed();

        QCOMPARE(static_cast<int>(layout.items().size()), pageCount);
        QVERIFY(buildMs < 2000);

        std::mt19937 rng(12345);
        std::uniform_real_distribution<double> scrollDistribution(
            0.0, layout.totalContentSize().height + 500.0);

        for (int sample = 0; sample < 500; ++sample) {
            const double scrollY = scrollDistribution(rng);
            const core::RectF viewport{0.0, scrollY, 1000.0, 800.0};
            const auto actual = layout.visiblePages(viewport);

            std::vector<core::PageIndex> expected;
            for (const auto& item : layout.items()) {
                if (item.rect.y + item.rect.height >= viewport.y &&
                    item.rect.y <= viewport.y + viewport.height) {
                    expected.push_back(item.pageIndex);
                }
            }
            QVERIFY(actual == expected);

            core::PageIndex expectedPrimary = layout.items().back().pageIndex;
            for (const auto& item : layout.items()) {
                if (item.rect.y + item.rect.height >= scrollY + 20.0) {
                    expectedPrimary = item.pageIndex;
                    break;
                }
            }
            QCOMPARE(layout.primaryPageAt(scrollY), expectedPrimary);
        }

        QVERIFY(layout.pageRect(50000).width > 0.0);
        QCOMPARE(layout.pageRect(50000).x, layout.items()[50000].rect.x);
        QCOMPARE(layout.pageRect(50000).y, layout.items()[50000].rect.y);
        QCOMPARE(layout.pageRect(50000).width, layout.items()[50000].rect.width);
        QCOMPARE(layout.pageRect(50000).height, layout.items()[50000].rect.height);

        QElapsedTimer queryTimer;
        queryTimer.start();
        std::size_t totalVisible = 0;
        for (int i = 0; i < 10000; ++i) {
            totalVisible += layout.visiblePages(
                {0.0, static_cast<double>(i * 97), 1000.0, 800.0}).size();
        }
        const qint64 queryMs = queryTimer.elapsed();
        qInfo() << "Layout:" << pageCount << "pages built in" << buildMs
                << "ms; 10000 viewport queries in" << queryMs << "ms, visible items"
                << totalVisible;
        QVERIFY(queryMs < 1000);
    }

    void testLayoutCoverPageAndAnchor() {
        PageLayoutEngine layout;
        LayoutConfig config;
        config.viewMode = ViewMode::CoverPage;
        config.zoomMode = ZoomMode::Custom;
        config.zoomFactor = 1.0;
        config.dpi = 72.0;
        layout.configure(config, {1000.0, 800.0}, {
            {600.0, 800.0}, {600.0, 800.0}, {600.0, 800.0},
            {600.0, 800.0}, {600.0, 800.0}
        });

        layout.setCurrentPage(0);
        QCOMPARE(layout.items().size(), std::size_t(1));
        QCOMPARE(layout.items().front().pageIndex, 0);

        layout.setCurrentPage(1);
        QCOMPARE(layout.items().size(), std::size_t(2));
        QCOMPARE(layout.items()[0].pageIndex, 1);
        QCOMPARE(layout.items()[1].pageIndex, 2);

        layout.setCurrentPage(3);
        QCOMPARE(layout.items()[0].pageIndex, 3);
        QCOMPARE(layout.items()[1].pageIndex, 4);

        config.viewMode = ViewMode::Continuous;
        layout.setConfig(config);
        const auto anchor = layout.anchorAt(layout.pageRect(2).y + 100.0);
        QCOMPARE(anchor.pageIndex, 2);
        const double restored = layout.scrollForAnchor(anchor);
        QVERIFY(std::abs(restored - (layout.pageRect(2).y + 100.0)) < 1.0);
    }

    void testCacheSharedAccessAndPageInvalidation() {
        RenderCache cache(4096);
        const auto key = keyFor("doc", 1);
        cache.put(key, makeBitmap(1024));
        auto shared = cache.getShared(key);
        QVERIFY(shared);
        QCOMPARE(cache.currentMemoryBytes(), std::size_t(1024));

        cache.put(keyFor("doc", 2), makeBitmap(1024));
        cache.invalidatePage("doc", 1);
        QVERIFY(!cache.getShared(key));
        QVERIFY(cache.getShared(keyFor("doc", 2)));
        QCOMPARE(cache.entryCount(), std::size_t(1));
    }

    void testSchedulerPerDocumentCancellation() {
        auto cache = std::make_shared<RenderCache>(1 << 20);
        RenderScheduler scheduler(cache, 1);
        auto gate = std::make_shared<RenderGate>();
        auto slowDocument = std::make_shared<GatedDocument>(gate);
        auto fastDocument = std::make_shared<SimpleDocument>(1);

        std::promise<bool> slowCalled;
        auto slowFuture = slowCalled.get_future();
        RenderRequest slow;
        slow.key = keyFor("slow-doc", 0);
        slow.document = slowDocument;
        slow.onComplete = [&slowCalled](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            slowCalled.set_value(result.has_value());
        };
        scheduler.enqueue(slow);

        QTRY_VERIFY_WITH_TIMEOUT(gate->started.load() >= 1, 2000);

        std::promise<bool> fastCalled;
        auto fastFuture = fastCalled.get_future();
        RenderRequest fast;
        fast.key = keyFor("fast-doc", 0);
        fast.document = fastDocument;
        fast.onComplete = [&fastCalled](const RenderCacheKey&, core::Result<engine::RenderedBitmap> result) {
            fastCalled.set_value(result.has_value());
        };
        scheduler.enqueue(fast);

        scheduler.cancelDocument("slow-doc");
        gate->release();

        QCOMPARE(fastFuture.wait_for(std::chrono::seconds(3)), std::future_status::ready);
        QVERIFY(fastFuture.get());
        QVERIFY(cache->getShared(keyFor("fast-doc", 0)));

        // The cancelled slow job must not report a successful bitmap. Its
        // callback may be skipped entirely.
        if (slowFuture.wait_for(std::chrono::milliseconds(100)) == std::future_status::ready) {
            QVERIFY(!slowFuture.get());
        }
        QCOMPARE(scheduler.inFlightCount(), std::size_t(0));
    }

    void testSchedulerDeduplicatesEquivalentRequests() {
        auto cache = std::make_shared<RenderCache>(1 << 20);
        RenderScheduler scheduler(cache, 1);
        auto gate = std::make_shared<RenderGate>();
        auto document = std::make_shared<GatedDocument>(gate);

        std::atomic<int> callbacks{0};
        auto makeRequest = [&]() {
            RenderRequest request;
            request.key = keyFor("dedup-doc", 0);
            request.document = document;
            request.onComplete = [&callbacks](const RenderCacheKey&, core::Result<engine::RenderedBitmap>) {
                callbacks.fetch_add(1);
            };
            return request;
        };

        scheduler.enqueue(makeRequest());
        QTRY_VERIFY_WITH_TIMEOUT(gate->started.load() >= 1, 2000);
        scheduler.enqueue(makeRequest());

        QCOMPARE(scheduler.inFlightCount(), std::size_t(1));
        QCOMPARE(scheduler.queuedCount(), std::size_t(0));

        gate->release();
        QTRY_COMPARE_WITH_TIMEOUT(callbacks.load(), 1, 3000);
        QTest::qWait(50);
        QCOMPARE(callbacks.load(), 1);
    }

    void testSchedulerShutdownWithActiveJob() {
        auto cache = std::make_shared<RenderCache>(1 << 20);
        auto gate = std::make_shared<RenderGate>();
        auto document = std::make_shared<GatedDocument>(gate);

        {
            RenderScheduler scheduler(cache, 2);
            for (int i = 0; i < 4; ++i) {
                RenderRequest request;
                request.key = keyFor("shutdown-doc", i);
                request.document = document;
                request.onComplete = [](const RenderCacheKey&, core::Result<engine::RenderedBitmap>) {};
                scheduler.enqueue(std::move(request));
            }
            QTRY_VERIFY_WITH_TIMEOUT(gate->started.load() >= 1, 2000);
            // Destructor must cancel the loop and join all workers promptly.
        }
        QVERIFY(true);
    }

    void testSearchControllerDeliversAndCancels() {
        auto document = std::make_shared<SimpleDocument>(25);
        ui::SearchController controller;
        controller.setDocument(document);

        int delivered = 0;
        connect(&controller, &ui::SearchController::resultsBatch, this,
            [&delivered](const std::vector<domain::SearchResult>& results) {
                delivered += static_cast<int>(results.size());
            });
        QSignalSpy finished(&controller, &ui::SearchController::finished);

        controller.start("needle", false, false);
        QVERIFY(finished.wait(5000));
        QCOMPARE(delivered, 25);
        QCOMPARE(finished.takeFirst().at(0).toInt(), 25);

        auto slowDocument = std::make_shared<SimpleDocument>(400);
        slowDocument->searchDelayMs = 3;
        controller.setDocument(slowDocument);
        delivered = 0;
        controller.start("needle", false, false);
        QTest::qWait(25);
        controller.cancel();
        QTest::qWait(50);
        QVERIFY(delivered < 400);
        QVERIFY(!controller.isSearching());
    }

    void testPageListModelIsLazyAndBounded() {
        auto cache = std::make_shared<RenderCache>(1 << 20);
        auto scheduler = std::make_shared<RenderScheduler>(cache, 1);
        auto document = std::make_shared<SimpleDocument>(5000);
        ui::PageListModel model(cache, scheduler);
        model.setDocument("page-model-doc", document);

        QCOMPARE(document->pageSizesCalls.load(std::memory_order_relaxed), 0);
        QCOMPARE(model.rowCount(), 5000);
        QCOMPARE(model.data(model.index(3, 0), ui::PageListModel::PageIndexRole).toInt(), 3);

        QSignalSpy loaded(&model, &ui::PageListModel::thumbnailLoaded);
        (void)model.data(model.index(3, 0), Qt::DecorationRole);
        QVERIFY(loaded.wait(3000));
        QVERIFY(cache->getShared(keyFor("page-model-doc", 3, true)));
        QCOMPARE(document->pageSizesCalls.load(std::memory_order_relaxed), 0);

        model.clear();
        QCOMPARE(model.rowCount(), 0);
    }

    void testCanvasLoadsPageGeometryOffGuiThread() {
        auto cache = std::make_shared<RenderCache>(1 << 20);
        auto scheduler = std::make_shared<RenderScheduler>(cache, 1);
        auto document = std::make_shared<SimpleDocument>(12000);
        ui::DocumentCanvas canvas(cache, scheduler);
        canvas.resize(900, 700);
        canvas.setDocument("async-geometry-doc", document);

        QTRY_VERIFY_WITH_TIMEOUT(canvas.isLayoutReady(), 10000);
        QCOMPARE(document->pageSizesCalls.load(std::memory_order_relaxed), 1);
        QVERIFY(!document->pageSizesOnGuiThread.load(std::memory_order_relaxed));
        QCOMPARE(canvas.pageCount(), 12000);
    }

    void testSearchSurvivesExternalDocumentReset() {
        ui::SearchController controller;
        {
            auto document = std::make_shared<SimpleDocument>(3);
            controller.setDocument(document);
            document.reset(); // controller is now the only owner
        }
        QSignalSpy finished(&controller, &ui::SearchController::finished);
        controller.start("text", false, false);
        QVERIFY(finished.wait(3000));
        QCOMPARE(finished.takeFirst().at(0).toInt(), 3);
        controller.clearDocument();
    }
};

QTEST_MAIN(TestReaderServices)
#include "test_reader_services.moc"
