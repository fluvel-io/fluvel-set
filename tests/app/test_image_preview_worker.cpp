// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of ImagePreviewWorker: the thread that computes the preview of the downscale and of the
// filters while the user changes them. The filters themselves are the ones of the image
// processing library (tested with it): what is tested here is the worker, the id that the answer
// carries, the latest request that replaces the older ones, the images that are not filtered and
// the size of the preview.

#include <QImage>
#include <QSignalSpy>
#include <QtTest>

#include "image_preview_worker.hpp"

#include <memory>

using namespace fluvel;

namespace
{

/// A noisy gray image (the same each time), which a median filter changes.
QImage noisy(int width = 64, int height = 48, QImage::Format format = QImage::Format_Grayscale8)
{
    QImage image(width, height, QImage::Format_RGB32);

    std::uint32_t seed = 4321;

    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            seed = seed * 1664525u + 1013904223u;
            const int v = static_cast<int>(seed >> 24);
            image.setPixel(x, y, qRgb(v, v, v));
        }

    return image.convertToFormat(format);
}

DownscaleParams downscale(bool enabled, int factor = 2)
{
    DownscaleParams d;
    d.downscaleEnabled = enabled;
    d.downscaleFactor = factor;

    return d;
}

fluvel_ip::ProcessingParams median()
{
    fluvel_ip::ProcessingParams p;
    p.processingEnabled = true;
    p.medianFilterEnabled = true;
    p.medianKernelSize = 5;

    return p;
}

} // namespace

class TestImagePreviewWorker : public QObject
{
    Q_OBJECT

private slots:
    void theAnswerCarriesTheIdOfTheRequestAndTheImageAtItsSize()
    {
        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        worker.submit(42, noisy(), downscale(false), {});

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(0).toULongLong(), quint64{42});

        // Nothing enabled: the preview is the image, twice.
        QCOMPARE(ready.at(0).at(1).value<QImage>().size(), QSize(64, 48));
        QCOMPARE(ready.at(0).at(2).value<QImage>().size(), QSize(64, 48));
        QCOMPARE(ready.at(0).at(2).value<QImage>(), ready.at(0).at(1).value<QImage>());
    }

    void theDownscaleReducesBothImages_data()
    {
        QTest::addColumn<int>("factor");

        QTest::newRow("2") << 2;
        QTest::newRow("4") << 4;
        QTest::newRow("8") << 8;
    }

    void theDownscaleReducesBothImages()
    {
        QFETCH(int, factor);

        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        worker.submit(1, noisy(64, 48), downscale(true, factor), {});

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        const QSize expected(64 / factor, 48 / factor);

        QCOMPARE(ready.at(0).at(1).value<QImage>().size(), expected);
        QCOMPARE(ready.at(0).at(2).value<QImage>().size(), expected);
    }

    void theFiltersChangeTheProcessedImageOnly()
    {
        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        const QImage input = noisy();

        worker.submit(1, input, downscale(false), {});
        worker.submit(2, input, downscale(false), median());

        QTRY_VERIFY_WITH_TIMEOUT(ready.count() >= 1 && ready.last().at(0).toULongLong() == 2,
                                 20000);

        const auto& answer = ready.last();

        // The image before the filters is unchanged, the other is filtered, at the same size,
        // and the time of the filters is given.
        QCOMPARE(answer.at(1).value<QImage>(), input);
        QVERIFY(answer.at(2).value<QImage>() != input);
        QCOMPARE(answer.at(2).value<QImage>().size(), input.size());
        QVERIFY(answer.at(3).toDouble() > 0.0);
    }

    void aColorImageIsFilteredToo()
    {
        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        const QImage input = noisy(64, 48, QImage::Format_RGB32);

        worker.submit(1, input, downscale(false), median());

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QVERIFY(ready.at(0).at(2).value<QImage>() != input);
        QCOMPARE(ready.at(0).at(2).value<QImage>().size(), input.size());
    }

    void onlyTheLatestOfSeveralRequestsIsAnswered()
    {
        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        // The requests arrive faster than they are run: the ones that are not run yet are
        // replaced by the latest. Whatever the timing, the last answer is the one of the last
        // request, and the ids never go back.
        for (quint64 id = 1; id <= 20; ++id)
            worker.submit(id, noisy(), downscale(false), median());

        QTRY_VERIFY_WITH_TIMEOUT(ready.count() >= 1 && ready.last().at(0).toULongLong() == 20,
                                 20000);

        QTest::qWait(200);

        quint64 previous = 0;

        for (const auto& answer : ready)
        {
            QVERIFY(answer.at(0).toULongLong() > previous);
            previous = answer.at(0).toULongLong();
        }

        QCOMPARE(previous, quint64{20});
        QVERIFY(ready.count() < 20);
    }

    void aNullImageIsAnsweredWithNothing()
    {
        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        worker.submit(7, QImage(), downscale(true), median());

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(0).toULongLong(), quint64{7});
        QVERIFY(ready.at(0).at(1).value<QImage>().isNull());
        QVERIFY(ready.at(0).at(2).value<QImage>().isNull());
    }

    void anImageThatTheFiltersDoNotHandleIsGivenBackAsItIs()
    {
        ImagePreviewWorker worker;
        QSignalSpy ready(&worker, &ImagePreviewWorker::previewReady);

        // Neither gray nor RGB32: not downscaled, not filtered, and the user is shown it.
        const QImage input = noisy(64, 48, QImage::Format_ARGB32);

        worker.submit(3, input, downscale(true), median());

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(1).value<QImage>(), input);
        QCOMPARE(ready.at(0).at(2).value<QImage>(), input);
    }

    void theWorkerCanBeDestroyedWithRequestsWaiting()
    {
        for (int i = 0; i < 10; ++i)
        {
            ImagePreviewWorker worker;

            for (quint64 id = 1; id <= 5; ++id)
                worker.submit(id, noisy(256, 192), downscale(false), median());
        }
    }
};

QTEST_GUILESS_MAIN(TestImagePreviewWorker)

#include "test_image_preview_worker.moc"
