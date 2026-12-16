// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of VolumePreviewWorker: the thread that shows one slice of the volume, before and after the
// downscale and the filters, while the user changes them. The filters are the ones of the image
// processing library: what is tested here is the worker, and above all that the preview of a slice
// computed on a slab of the volume (to be fast) is the slice of the filters run on the whole volume.

#include <QImage>
#include <QSignalSpy>
#include <QtTest>

#include "image_adapters.hpp"
#include "volume_drawing.hpp"
#include "volume_preprocess.hpp"
#include "volume_preview_worker.hpp"
#include "volume_processing.hpp"

#include <cstdint>
#include <memory>

using namespace fluvel;

namespace
{

/// A volume of noise (the same each time), with a bright ball so that the slices differ.
std::shared_ptr<const AnyVolume> noisyBall(int w, int h, int d)
{
    fluvel_ip::VolumeOwner<std::uint8_t> v(w, h, d, 0);

    std::uint32_t seed = 777;

    for (int z = 0; z < d; ++z)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                seed = seed * 1664525u + 1013904223u;
                int value = static_cast<int>(seed >> 26); // 0..63

                const double dx = x - w / 2.0;
                const double dy = y - h / 2.0;
                const double dz = z - d / 2.0;

                if (dx * dx + dy * dy + dz * dz < 0.06 * w * h)
                    value += 150;

                v.at(x, y, z) = static_cast<std::uint8_t>(value);
            }

    return std::make_shared<const AnyVolume>(std::move(v));
}

VolumeComputeConfig medianConfig()
{
    VolumeComputeConfig config;
    config.filter.medianEnabled = true;
    config.filter.medianRadius = 1;

    return config;
}

/// The slice of the filters run on the whole volume: what the preview must show.
QImage wholeVolumeSlice(const std::shared_ptr<const AnyVolume>& volume,
                        const VolumeComputeConfig& config, int slice)
{
    const auto processed = preprocessVolume(volume, config, volume_processing::noiseRange(*volume));

    const int factor =
        config.downscale.downscaleEnabled ? std::max(config.downscale.downscaleFactor, 1) : 1;

    return toQImageCopy(volume_drawing::sliceToGray8(*processed, VolumeOrientation{},
                                                     fluvel_ip::VolumeAxis::Axial, slice / factor,
                                                     volume->defaultWindow()));
}

} // namespace

class TestVolumePreviewWorker : public QObject
{
    Q_OBJECT

private slots:
    void theAnswerCarriesTheIdAndTheSliceAtTheSizeOfTheVolume()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        worker.submit(9, noisyBall(30, 20, 12), VolumeOrientation{}, 5, VolumeComputeConfig{});

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(0).toULongLong(), quint64{9});
        QCOMPARE(ready.at(0).at(1).value<QImage>().size(), QSize(30, 20));
        QCOMPARE(ready.at(0).at(2).value<QImage>().size(), QSize(30, 20));
    }

    void withNothingEnabledTheTwoImagesAreTheSame()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        worker.submit(1, noisyBall(30, 20, 12), VolumeOrientation{}, 5, VolumeComputeConfig{});

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(2).value<QImage>(), ready.at(0).at(1).value<QImage>());
    }

    void theSliceIsTheOneAsked()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        const auto volume = noisyBall(30, 20, 12);

        worker.submit(1, volume, VolumeOrientation{}, 2, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        worker.submit(2, volume, VolumeOrientation{}, 6, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 20000);

        const QImage expected = toQImageCopy(volume_drawing::sliceToGray8(
            *volume, VolumeOrientation{}, fluvel_ip::VolumeAxis::Axial, 6, volume->defaultWindow()));

        QCOMPARE(ready.at(1).at(1).value<QImage>(), expected);
        QVERIFY(ready.at(0).at(1).value<QImage>() != ready.at(1).at(1).value<QImage>());
    }

    void aSliceOutOfTheVolumeIsBroughtBackToTheNearestOne()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        const auto volume = noisyBall(30, 20, 12);

        worker.submit(1, volume, VolumeOrientation{}, -4, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        worker.submit(2, volume, VolumeOrientation{}, 0, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 20000);

        worker.submit(3, volume, VolumeOrientation{}, 500, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 3, 20000);

        worker.submit(4, volume, VolumeOrientation{}, 11, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 4, 20000);

        QCOMPARE(ready.at(0).at(1).value<QImage>(), ready.at(1).at(1).value<QImage>());
        QCOMPARE(ready.at(2).at(1).value<QImage>(), ready.at(3).at(1).value<QImage>());
    }

    void theFiltersChangeTheProcessedImageOnly()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        const auto volume = noisyBall(30, 20, 12);

        worker.submit(1, volume, VolumeOrientation{}, 5, medianConfig());

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QVERIFY(ready.at(0).at(2).value<QImage>() != ready.at(0).at(1).value<QImage>());
        QCOMPARE(ready.at(0).at(2).value<QImage>().size(), QSize(30, 20));
        QVERIFY(ready.at(0).at(3).toDouble() > 0.0);
    }

    // The core of the worker: the filters are run on a slab of the volume, and the slice must be
    // the one of the filters run on the whole volume, for each slice (the borders of the volume
    // and the middle) and for each filter that looks around the slice.
    void theSlabGivesTheSliceOfTheWholeVolume_data()
    {
        QTest::addColumn<int>("slice");
        QTest::addColumn<bool>("median");
        QTest::addColumn<bool>("aniso");
        QTest::addColumn<bool>("gaussian");
        QTest::addColumn<int>("factor");

        for (const int slice : {0, 1, 7, 13, 14})
        {
            const QByteArray s = QByteArray::number(slice);

            QTest::newRow(("median " + s).constData()) << slice << true << false << false << 1;
            QTest::newRow(("aniso " + s).constData()) << slice << false << true << false << 1;
            QTest::newRow(("gaussian " + s).constData()) << slice << false << false << true << 1;
            QTest::newRow(("all " + s).constData()) << slice << true << true << true << 1;
            QTest::newRow(("all, downscale 2, " + s).constData())
                << slice << true << true << true << 2;
        }
    }

    void theSlabGivesTheSliceOfTheWholeVolume()
    {
        QFETCH(int, slice);
        QFETCH(bool, median);
        QFETCH(bool, aniso);
        QFETCH(bool, gaussian);
        QFETCH(int, factor);

        const auto volume = noisyBall(24, 18, 15);

        VolumeComputeConfig config;
        config.filter.medianEnabled = median;
        config.filter.anisoEnabled = aniso;
        config.filter.anisoIterations = 3;
        config.filter.gaussianEnabled = gaussian;
        config.filter.gaussianSigma = 1.0f;
        config.downscale.downscaleEnabled = factor > 1;
        config.downscale.downscaleFactor = factor;

        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        worker.submit(1, volume, VolumeOrientation{}, slice, config);

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(2).value<QImage>(), wholeVolumeSlice(volume, config, slice));
    }

    void theDownscaleReducesTheProcessedImageOnly()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        VolumeComputeConfig config;
        config.downscale.downscaleEnabled = true;
        config.downscale.downscaleFactor = 2;

        worker.submit(1, noisyBall(32, 20, 12), VolumeOrientation{}, 4, config);

        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        QCOMPARE(ready.at(0).at(1).value<QImage>().size(), QSize(32, 20));
        QCOMPARE(ready.at(0).at(2).value<QImage>().size(), QSize(16, 10));
    }

    void onlyTheLatestOfSeveralRequestsIsAnswered()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        const auto volume = noisyBall(40, 30, 20);

        for (quint64 id = 1; id <= 20; ++id)
            worker.submit(id, volume, VolumeOrientation{}, static_cast<int>(id % 20),
                          medianConfig());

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

    void aMissingOrEmptyVolumeIsAnsweredWithNothing()
    {
        VolumePreviewWorker worker;
        QSignalSpy ready(&worker, &VolumePreviewWorker::previewReady);

        worker.submit(1, nullptr, VolumeOrientation{}, 0, VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);

        worker.submit(2, std::make_shared<const AnyVolume>(), VolumeOrientation{}, 0,
                      VolumeComputeConfig{});
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 20000);

        for (int i = 0; i < 2; ++i)
        {
            QCOMPARE(ready.at(i).at(0).toULongLong(), quint64(i + 1));
            QVERIFY(ready.at(i).at(1).value<QImage>().isNull());
            QVERIFY(ready.at(i).at(2).value<QImage>().isNull());
        }
    }

    void theWorkerCanBeDestroyedWithRequestsWaiting()
    {
        const auto volume = noisyBall(48, 48, 24);

        for (int i = 0; i < 10; ++i)
        {
            VolumePreviewWorker worker;

            for (quint64 id = 1; id <= 5; ++id)
                worker.submit(id, volume, VolumeOrientation{}, 10, medianConfig());
        }
    }
};

QTEST_GUILESS_MAIN(TestVolumePreviewWorker)

#include "test_volume_preview_worker.moc"
