// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of ImageController, with the real worker (a small image, so that a run is short): the
// loading of an image (files, errors, warnings, DICOM through a reader that the test gives), the
// image displayed according to the downscale and to the background, the contour styled for the
// display, the commands that go to the worker and its answers. The text of the diagnostics and what
// is drawn on the screen are not tested here.

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "contour_layers.hpp"
#include "image_controller.hpp"

using namespace fluvel;

namespace
{

constexpr int kSize = 64;
constexpr int kTimeoutMs = 60000;

constexpr int kShortWaitMs = 50;

/// Size of the image of a run that gives many frames (about 8), and the time in which it must end
/// when each frame is acknowledged: without the acknowledgements the worker waits 250 ms for
/// each frame, so the run would last about two seconds.
constexpr int kLargeSize = 256;
constexpr int kWithoutStallMs = 1000;

/// The color of the image of a test that has colors.
constexpr QRgb kColor = qRgb(200, 40, 40);

/// Bytes of a file that no image reader knows.
const QByteArray kGarbage("this is not an image at all");

/// Orientation that a phone held upright writes in a JPEG file, right after its start marker:
/// to be turned by 90 degrees (Qt does not write it, it turns the image instead).
constexpr int kJpegStartSize = 2;
const QByteArray kQuarterTurnExif = QByteArray::fromHex("ffe10022"             // Exif segment
                                                        "457869660000"         // "Exif"
                                                        "4d4d002a00000008"     // TIFF header
                                                        "0001"                 // one entry
                                                        "01120003000000010006" // orientation: 6
                                                        "0000"
                                                        "00000000");

/// Part of a PNG that is kept to make a damaged file: its header is read, its data are cut.
constexpr int kKeptPercent = 40;

/// A dark image with a bright disc in the middle.
QImage scene(int size = kSize)
{
    QImage image(size, size, QImage::Format_Grayscale8);
    image.fill(QColor(30, 30, 30));

    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(220, 220, 220));
    painter.drawEllipse(QPointF(size / 2.0, size / 2.0), size * 0.3, size * 0.3);
    painter.end();

    return image;
}

/// The initial contour: a small white disc inside the bright one.
QImage smallDisc(int size = kSize)
{
    QImage phi(size, size, QImage::Format_Grayscale8);
    phi.fill(Qt::black);

    QPainter painter(&phi);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPointF(size / 2.0, size / 2.0), size * 0.12, size * 0.12);
    painter.end();

    return phi;
}

ImageSessionSettings session(int downscaleFactor = 1,
                             BackgroundImage background = BackgroundImage::Preprocessed)
{
    ImageSessionSettings s;
    s.compute.initialPhi = smallDisc();
    s.compute.downscale.downscaleEnabled = downscaleFactor > 1;
    s.compute.downscale.downscaleFactor = downscaleFactor;
    s.display.background = background;

    return s;
}

/// Filters that change the image a lot.
fluvel_ip::ProcessingParams strongMedian()
{
    fluvel_ip::ProcessingParams p;
    p.processingEnabled = true;
    p.medianFilterEnabled = true;
    p.medianKernelSize = 9;

    return p;
}

QList<WorkerState> states(const QSignalSpy& spy)
{
    QList<WorkerState> list;

    for (const auto& arguments : spy)
        list << arguments.at(0).value<WorkerState>();

    return list;
}

int whitePixels(const QImage& mask)
{
    int count = 0;

    for (int y = 0; y < mask.height(); ++y)
        for (int x = 0; x < mask.width(); ++x)
            count += qGray(mask.pixel(x, y)) == 255 ? 1 : 0;

    return count;
}

} // namespace

class TestImageController : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    QString path(const QString& name) const
    {
        return dir_.filePath(name);
    }

    /// Writes an image and gives its path.
    QString write(const QString& name, const QImage& image, const char* format = nullptr) const
    {
        const QString file = path(name);

        if (!image.save(file, format))
            qFatal("cannot write %s", qPrintable(file));

        return file;
    }

    QString writeBytes(const QString& name, const QByteArray& bytes) const
    {
        const QString file = path(name);
        QFile out(file);

        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size())
            qFatal("cannot write %s", qPrintable(file));

        return file;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());

        qRegisterMetaType<WorkerState>("fluvel::WorkerState");
    }

    //
    // Loading
    //

    void anEmptyPathDoesNothing()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.loadImage(QString());

        QCOMPARE(errors.count(), 0);
        QCOMPARE(opened.count(), 0);
    }

    void aFileThatDoesNotExistIsAnError()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.loadImage(path("missing.png"));

        QCOMPARE(errors.count(), 1);
        QVERIFY(errors.at(0).at(0).toString().contains("missing.png"));
        QCOMPARE(opened.count(), 0);
    }

    void aFolderIsAnError()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.loadImage(dir_.path());

        QCOMPARE(errors.count(), 1);
        QCOMPARE(opened.count(), 0);
    }

    void aFileThatIsNotAnImageIsAnError()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.loadImage(writeBytes("garbage.png", kGarbage));

        QCOMPARE(errors.count(), 1);
        QCOMPARE(opened.count(), 0);
    }

    void aDamagedImageIsAnErrorAndTheImageBeforeIsKept()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.loadImage(write("good.png", scene()));
        QCOMPARE(opened.count(), 1);

        // The header is there, the data are cut.
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(scene().save(&buffer, "PNG"));

        controller.loadImage(writeBytes("damaged.png", bytes.left(bytes.size() * kKeptPercent / 100)));

        QCOMPARE(errors.count(), 1);
        QCOMPARE(opened.count(), 1);
    }

    void anImageIsOpenedAndGivenAsInputAndDisplayed()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy warnings(&controller, &ImageController::warningOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);
        QSignalSpy input(&controller, &ImageController::inputImageReady);
        QSignalSpy displayed(&controller, &ImageController::displayedImageReady);

        const QString file = write("scene.png", scene());

        controller.loadImage(file);

        QCOMPARE(opened.count(), 1);
        QCOMPARE(opened.at(0).at(0).toString(), file);
        QCOMPARE(input.count(), 1);
        QCOMPARE(input.at(0).at(0).value<QImage>(), scene());
        QVERIFY(displayed.count() >= 1);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(warnings.count(), 0);
    }

    void aPhotoStoredTurnedIsShownUpright()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy input(&controller, &ImageController::inputImageReady);

        const QImage stored = scene().copy(0, 0, kSize, kSize / 2);

        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(stored.save(&buffer, "JPG"));
        bytes.insert(kJpegStartSize, kQuarterTurnExif);

        controller.loadImage(writeBytes("portrait.jpg", bytes));

        QCOMPARE(input.count(), 1);
        QCOMPARE(input.at(0).at(0).value<QImage>().size(), stored.size().transposed());
    }

    void aGrayImageStaysGrayAndAColorImageBecomesRgb32()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy input(&controller, &ImageController::inputImageReady);

        controller.loadImage(write("gray.png", scene()));

        QCOMPARE(input.last().at(0).value<QImage>().format(), QImage::Format_Grayscale8);

        QImage color = scene().convertToFormat(QImage::Format_RGB32);
        color.setPixel(0, 0, kColor);

        controller.loadImage(write("color.png", color));

        QCOMPARE(input.last().at(0).value<QImage>().format(), QImage::Format_RGB32);

        // A color image whose pixels are all gray is a gray image.
        controller.setImage(scene().convertToFormat(QImage::Format_RGB32), "gray-as-color");

        QCOMPARE(input.last().at(0).value<QImage>().format(), QImage::Format_Grayscale8);
    }

    void anExtensionThatDoesNotMatchTheFormatIsAWarningAndTheImageIsLoaded()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy warnings(&controller, &ImageController::warningOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        // A PNG under the name of a JPEG.
        QFile::copy(write("real.png", scene()), path("fake.jpg"));

        controller.loadImage(path("fake.jpg"));

        QCOMPARE(warnings.count(), 1);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(opened.count(), 1);
    }

    void anImageOfMoreThanEightBitsIsConvertedWithAWarning()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy warnings(&controller, &ImageController::warningOccurred);
        QSignalSpy input(&controller, &ImageController::inputImageReady);

        const QImage deep = scene().convertToFormat(QImage::Format_Grayscale16);

        controller.loadImage(write("deep.png", deep));

        QCOMPARE(warnings.count(), 1);
        QCOMPARE(input.count(), 1);
        QCOMPARE(input.at(0).at(0).value<QImage>().format(), QImage::Format_Grayscale8);
    }

    void anImageGivenDirectlyIsTakenUnderItsName()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy opened(&controller, &ImageController::imageOpened);
        QSignalSpy input(&controller, &ImageController::inputImageReady);

        controller.setImage(scene(), "from-a-content-uri");

        QCOMPARE(opened.count(), 1);
        QCOMPARE(opened.at(0).at(0).toString(), QString("from-a-content-uri"));
        QCOMPARE(input.at(0).at(0).value<QImage>(), scene());
    }

    void aNullImageGivenDirectlyIsIgnored()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy opened(&controller, &ImageController::imageOpened);
        QSignalSpy input(&controller, &ImageController::inputImageReady);

        controller.setImage(QImage(), "nothing");

        QCOMPARE(opened.count(), 0);
        QCOMPARE(input.count(), 0);
    }

    //
    // DICOM, through the reader of the test
    //

    void theReaderIsUsedForADicomFileOnly()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);
        QSignalSpy input(&controller, &ImageController::inputImageReady);

        QStringList read;

        controller.setDicomReader(
            [&read](const QString& file)
            {
                read << file;

                ImageFileResult result;
                result.image = scene();

                return result;
            });

        const QString dicom = writeBytes("slice.dcm", kGarbage);
        const QString png = write("plain.png", scene());

        controller.loadImage(png);
        QVERIFY(read.isEmpty());

        controller.loadImage(dicom);

        QCOMPARE(read, QStringList{dicom});
        QCOMPARE(errors.count(), 0);
        QCOMPARE(opened.count(), 2);
        QCOMPARE(opened.at(1).at(0).toString(), dicom);
        QCOMPARE(input.at(1).at(0).value<QImage>(), scene());
    }

    void aDicomFileThatTheReaderRefusesIsAnErrorWithItsMessage()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.setDicomReader(
            [](const QString&)
            {
                ImageFileResult result;
                result.error = "the reader says no";

                return result;
            });

        controller.loadImage(writeBytes("bad.dcm", kGarbage));

        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.at(0).at(0).toString(), QString("the reader says no"));
        QCOMPARE(opened.count(), 0);
    }

    void theWarningsOfTheReaderAreGiven_data()
    {
        QTest::addColumn<bool>("firstFrameOnly");
        QTest::addColumn<bool>("reducedTo8Bits");
        QTest::addColumn<int>("warnings");

        QTest::newRow("none") << false << false << 0;
        QTest::newRow("several images") << true << false << 1;
        QTest::newRow("more than 8 bits") << false << true << 1;
        QTest::newRow("both") << true << true << 2;
    }

    void theWarningsOfTheReaderAreGiven()
    {
        QFETCH(bool, firstFrameOnly);
        QFETCH(bool, reducedTo8Bits);
        QFETCH(int, warnings);

        ImageController controller(session(), nullptr);
        QSignalSpy warned(&controller, &ImageController::warningOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.setDicomReader(
            [=](const QString&)
            {
                ImageFileResult result;
                result.image = scene();
                result.firstFrameOnly = firstFrameOnly;
                result.reducedTo8Bits = reducedTo8Bits;

                return result;
            });

        controller.loadImage(writeBytes("warn.dcm", kGarbage));

        QCOMPARE(warned.count(), warnings);
        QCOMPARE(opened.count(), 1);
    }

    void withoutAReaderADicomFileIsNotOpened()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy errors(&controller, &ImageController::errorOccurred);
        QSignalSpy opened(&controller, &ImageController::imageOpened);

        controller.loadImage(writeBytes("noreader.dcm", kGarbage));

        QCOMPARE(errors.count(), 1);
        QCOMPARE(opened.count(), 0);
    }

    //
    // The image that is displayed
    //

    void theDisplayedImageFollowsTheDownscaleAndTheBackground_data()
    {
        QTest::addColumn<int>("factor");
        QTest::addColumn<bool>("source");

        QTest::newRow("no downscale, preprocessed") << 1 << false;
        QTest::newRow("no downscale, source") << 1 << true;
        QTest::newRow("x2, preprocessed") << 2 << false;
        QTest::newRow("x2, source") << 2 << true;
        QTest::newRow("x4, preprocessed") << 4 << false;
        QTest::newRow("x4, source") << 4 << true;
    }

    void theDisplayedImageFollowsTheDownscaleAndTheBackground()
    {
        QFETCH(int, factor);
        QFETCH(bool, source);

        ImageController controller(
            session(factor, source ? BackgroundImage::Source : BackgroundImage::Preprocessed),
            nullptr);
        QSignalSpy displayed(&controller, &ImageController::displayedImageReady);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");

        // The image of the worker comes after the one without filters: the last one is shown.
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);
        QTest::qWait(100);

        const int expected = source ? kSize : kSize / factor;

        QCOMPARE(displayed.last().at(0).value<QImage>().size(), QSize(expected, expected));
    }

    void theBackgroundIsChangedWithoutNewComputation()
    {
        ImageController controller(session(2), nullptr);
        QSignalSpy displayed(&controller, &ImageController::displayedImageReady);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);
        QTest::qWait(100);

        const int before = displayed.count();
        const int changes = state.count();

        DisplayConfig display = session(2).display;
        display.background = BackgroundImage::Source;

        controller.onImageDisplaySettingsChanged(display);

        QCOMPARE(displayed.count(), before + 1);
        QCOMPARE(displayed.last().at(0).value<QImage>(), scene());

        // The same background: nothing is sent again, and the worker is not asked anything.
        controller.onImageDisplaySettingsChanged(display);
        QTest::qWait(100);

        QCOMPARE(displayed.count(), before + 1);
        QCOMPARE(state.count(), changes);
    }

    void theFiltersChangeTheImageThatIsDisplayed()
    {
        ImageSessionSettings settings = session();
        settings.compute.processing = strongMedian();

        ImageController controller(settings, nullptr);
        QSignalSpy displayed(&controller, &ImageController::displayedImageReady);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);
        QTRY_VERIFY_WITH_TIMEOUT(displayed.last().at(0).value<QImage>() != scene(), kTimeoutMs);
    }

    void theImageDisplayedAfterSeveralChangesIsTheOneOfTheLastConfiguration()
    {
        ImageSessionSettings filtered = session();
        filtered.compute.processing = strongMedian();

        ImageController controller(session(), nullptr);
        QSignalSpy displayed(&controller, &ImageController::displayedImageReady);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);

        // Filtered, then at once without filters: only the second one is to be seen at the end.
        controller.onImageSettingsChanged(filtered);
        controller.onImageSettingsChanged(session());

        QTest::qWait(500);
        QTRY_COMPARE_WITH_TIMEOUT(displayed.last().at(0).value<QImage>(), scene(), kTimeoutMs);
        QTest::qWait(500);

        QCOMPARE(displayed.last().at(0).value<QImage>(), scene());
    }

    void withoutAnImageOrAContourNothingStarts()
    {
        ImageSessionSettings noContour = session();
        noContour.compute.initialPhi = QImage();

        ImageController controller(noContour, nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);
        QSignalSpy contour(&controller, &ImageController::contourUpdated);

        // No image yet: a change of settings starts nothing.
        controller.onImageSettingsChanged(session());

        // An image, but no initial contour.
        controller.onImageSettingsChanged(noContour);
        controller.setImage(scene(), "scene");

        QTest::qWait(200);

        QCOMPARE(state.count(), 0);
        QCOMPARE(contour.count(), 0);
    }

    //
    // The contour
    //

    void aNewConfigurationClearsTheContourAndTheWorkerStartsAgain()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy contour(&controller, &ImageController::contourUpdated);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");

        // The contour is cleared, then the initial one comes.
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 2, kTimeoutMs);
        QVERIFY(contour.at(0).at(0).value<QVector<PointLayer>>().isEmpty());
        QVERIFY(!contour.last().at(0).value<QVector<PointLayer>>().isEmpty());

        const int before = contour.count();

        controller.onImageSettingsChanged(session());

        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= before + 2, kTimeoutMs);
        QVERIFY(contour.at(before).at(0).value<QVector<PointLayer>>().isEmpty());
        QVERIFY(!contour.last().at(0).value<QVector<PointLayer>>().isEmpty());
        QVERIFY(states(state).contains(WorkerState::Ready));
    }

    void theContourIsStyledWithTheDisplayConfiguration()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy contour(&controller, &ImageController::contourUpdated);

        // No contour yet: a change of style sends nothing.
        DisplayConfig display = session().display;
        display.contour.outerColor = {1, 2, 3};
        controller.onImageDisplaySettingsChanged(display);

        QCOMPARE(contour.count(), 0);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(!contour.isEmpty() &&
                                     !contour.last().at(0).value<QVector<PointLayer>>().isEmpty(),
                                 kTimeoutMs);

        // The same contour, restyled: the colors and the visibility follow.
        display.contour.outerColor = {10, 20, 30};
        display.contour.innerVisible = false;

        const int before = contour.count();
        controller.onImageDisplaySettingsChanged(display);

        QCOMPARE(contour.count(), before + 1);

        const auto layers = contour.last().at(0).value<QVector<PointLayer>>();

        QCOMPARE(layers.at(contour_layers::kOuter).color, QColor(10, 20, 30));
        QVERIFY(layers.at(contour_layers::kOuter).visible);
        QVERIFY(!layers.at(contour_layers::kInner).visible);
    }

    void theContourIsScaledOnlyWhenTheSourceImageIsShown_data()
    {
        QTest::addColumn<bool>("source");
        QTest::addColumn<qreal>("scale");

        QTest::newRow("preprocessed") << false << 1.0;
        QTest::newRow("source") << true << 2.0;
    }

    void theContourIsScaledOnlyWhenTheSourceImageIsShown()
    {
        QFETCH(bool, source);
        QFETCH(qreal, scale);

        ImageController controller(
            session(2, source ? BackgroundImage::Source : BackgroundImage::Preprocessed), nullptr);
        QSignalSpy contour(&controller, &ImageController::contourUpdated);

        controller.setImage(scene(), "scene");

        QTRY_VERIFY_WITH_TIMEOUT(!contour.isEmpty() &&
                                     !contour.last().at(0).value<QVector<PointLayer>>().isEmpty(),
                                 kTimeoutMs);

        const auto layers = contour.last().at(0).value<QVector<PointLayer>>();

        QCOMPARE(layers.at(contour_layers::kOuter).scale, scale);
    }

    //
    // The commands
    //

    void theWorkerIsReadyAfterAnImageIsLoaded()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");

        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);
    }

    void convergeEndsAndTheSegmentationCoversTheObject_data()
    {
        QTest::addColumn<int>("factor");

        QTest::newRow("no downscale") << 1;
        QTest::newRow("x2") << 2;
    }

    void convergeEndsAndTheSegmentationCoversTheObject()
    {
        QFETCH(int, factor);

        ImageController controller(session(factor), nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);
        QSignalSpy result(&controller, &ImageController::segmentationReady);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);

        controller.requestSegmentation();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, kTimeoutMs);

        const int initial = whitePixels(result.at(0).at(0).value<QImage>());

        controller.converge();
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Finished), kTimeoutMs);

        controller.requestSegmentation();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 2, kTimeoutMs);

        // The mask is at the size of the image that was processed, with its contour.
        const QImage mask = result.at(1).at(0).value<QImage>();
        const int side = kSize / factor;

        QCOMPARE(mask.size(), QSize(side, side));
        QVERIFY(whitePixels(mask) > initial);
        QVERIFY(whitePixels(mask) < side * side / 2);
        QVERIFY(!result.at(1).at(1).value<QVector<PointLayer>>().isEmpty());
    }

    void theSegmentationIsStyledAsTheDisplayedContour()
    {
        ImageController controller(session(2, BackgroundImage::Source), nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);
        QSignalSpy result(&controller, &ImageController::segmentationReady);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);

        controller.requestSegmentation();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, kTimeoutMs);

        const auto layers = result.at(0).at(1).value<QVector<PointLayer>>();

        QCOMPARE(layers.at(contour_layers::kOuter).scale, 2.0);
    }

    void aStepIsOneIterationAndTheWorkerWaits()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);
        QSignalSpy contour(&controller, &ImageController::contourUpdated);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);

        const int before = contour.count();

        controller.step();

        QTRY_COMPARE_WITH_TIMEOUT(contour.count(), before + 1, kTimeoutMs);
        QCOMPARE(states(state).last(), WorkerState::Suspended);

        // Nothing goes on by itself.
        QTest::qWait(kShortWaitMs);

        QCOMPARE(contour.count(), before + 1);
    }

    void togglePauseResumesTheRunAndRestartStartsItAgain()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(), "scene");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);

        // From a step, the toggle resumes the run, which goes to its end.
        controller.step();
        QTRY_COMPARE_WITH_TIMEOUT(states(state).last(), WorkerState::Suspended, kTimeoutMs);

        const int suspended = state.count();

        controller.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(states(state).mid(suspended).contains(WorkerState::Running),
                                 kTimeoutMs);
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Finished), kTimeoutMs);

        // Restart: a new run, which goes to its end again.
        const int finished = state.count();

        controller.restart();
        QTRY_VERIFY_WITH_TIMEOUT(states(state).mid(finished).contains(WorkerState::Running),
                                 kTimeoutMs);
        QTRY_VERIFY_WITH_TIMEOUT(states(state).mid(finished).contains(WorkerState::Finished),
                                 kTimeoutMs);
    }

    void aRunDoesNotStallBecauseTheControllerAcknowledgesTheFrames()
    {
        ImageSessionSettings large = session();
        large.compute.initialPhi = smallDisc(kLargeSize);

        ImageController controller(large, nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);

        controller.setImage(scene(kLargeSize), "large");
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Ready), kTimeoutMs);

        // Each frame is acknowledged as soon as it is shown: the worker does not wait for the end
        // of its delay to publish the next one.
        controller.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Finished), kWithoutStallMs);
    }

    void requestingTheSegmentationWithoutAnImageIsAnsweredWithNothing()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy result(&controller, &ImageController::segmentationReady);

        controller.requestSegmentation();

        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, kTimeoutMs);
        QVERIFY(result.at(0).at(0).value<QImage>().isNull());
    }

    void theCommandsWithoutAnImageDoNothing()
    {
        ImageController controller(session(), nullptr);
        QSignalSpy state(&controller, &ImageController::stateChanged);
        QSignalSpy contour(&controller, &ImageController::contourUpdated);

        controller.togglePause();
        controller.step();
        controller.restart();
        controller.converge();

        QTest::qWait(200);

        QCOMPARE(state.count(), 0);
        QCOMPARE(contour.count(), 0);
    }

    void theControllerCanBeDestroyedWhileItRuns()
    {
        for (int i = 0; i < 5; ++i)
        {
            ImageController controller(session(), nullptr);

            controller.setImage(scene(), "scene");
            controller.togglePause();
            QTest::qWait(kShortWaitMs);
        }
    }
};

QTEST_MAIN(TestImageController)

#include "test_image_controller.moc"
