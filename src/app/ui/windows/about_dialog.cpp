// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "about_dialog.hpp"
#include "application_settings.hpp"
#include "file_utils.hpp"
#include "font_scale.hpp"
#include "icon_loader.hpp"
#include "video_exporter_utils.hpp"

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
#include "media_format_utils.hpp"
#endif

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
#include "ffmpeg_codec_utils.hpp"

extern "C"
{
#include <libavutil/avutil.h>
}

#endif

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QImageReader>
#include <QImageWriter>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimeZone>
#include <QUrl>

#include <QtGlobal>

#include "animated_tab_widget.hpp"

namespace fluvel
{

namespace
{

constexpr auto kProjectUrl = "https://fluvel-io.github.io/fluvel-set/";

QString buildVersionString()
{
    QString version = FLUVEL_VERSION;

#ifdef FLUVEL_BUILD_VERSION
    QString buildVersion = FLUVEL_BUILD_VERSION;

    // Avoid a duplicate when the tag equals the version
    if (buildVersion != version)
    {
        version += QString(" (%1)").arg(buildVersion);
    }
#endif

    return version;
}

const QString& buildType()
{
#ifdef QT_DEBUG
    static const QString value = QStringLiteral("Debug");
#else
    static const QString value = QStringLiteral("Release");
#endif

    return value;
}

QString packageType()
{
#ifdef FLUVEL_PACKAGE_TYPE
    return QString(FLUVEL_PACKAGE_TYPE);
#else
    if (qEnvironmentVariableIsSet("FLATPAK_ID"))
        return "Flatpak";

    if (qEnvironmentVariableIsSet("APPIMAGE"))
        return "AppImage";

    return "Native";
#endif
}

QString runtimeInfo()
{
    QString info;
    info += QSysInfo::prettyProductName() + "\n";
    info += "CPU: " + QSysInfo::currentCpuArchitecture();
    return info;
}

QString compilerInfo()
{
#if defined(__clang__)
    return QString("Clang %1.%2.%3")
        .arg(__clang_major__)
        .arg(__clang_minor__)
        .arg(__clang_patchlevel__);
#elif defined(__GNUC__)
    return QString("GCC %1.%2.%3").arg(__GNUC__).arg(__GNUC_MINOR__).arg(__GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
    return QString("MSVC %1 (%2)").arg(_MSC_VER).arg(_MSC_FULL_VER);
#else
    return "Unknown compiler";
#endif
}

QString formattedBuildDate()
{
    QString raw = FLUVEL_BUILD_TIMESTAMP;

    QDateTime dt = QDateTime::fromString(raw, "yyyy-MM-dd HH:mm:ss");

    if (!dt.isValid())
        return "Invalid date";

    // Force UTC
    dt.setTimeZone(QTimeZone::utc());

    // Fixed en-GB format
    return QLocale(QLocale::English, QLocale::UnitedKingdom)
        .toString(dt, "dd MMM yyyy, HH:mm:ss 'UTC'");
}

QString buildFingerprint()
{
    QString data;

    data += "Version:" FLUVEL_VERSION "\n";
    data += "Git:" FLUVEL_GIT_COMMIT "\n";
    data += QString("BuildType:%1\n").arg(buildType());
    data += "Qt:" + QString(qVersion()) + "\n";
    data += "Compiler:" + compilerInfo() + "\n";
    data += "CMake:" FLUVEL_CMAKE_VERSION "\n";
    data += "Package:" + packageType() + "\n";
    data += "Runtime:" + runtimeInfo() + "\n";
    data += "OS:" + QSysInfo::prettyProductName() + "\n";

    QByteArray hash = QCryptographicHash::hash(data.toUtf8(), QCryptographicHash::Sha256);

    return hash.toHex().left(16).toUpper();
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

QString ffmpegVersionString()
{
    return QString::fromLatin1(av_version_info());
}

QString availableVideoEncoders()
{
    QStringList encoders;

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    for (const CodecInfo& codec : FFmpegCodecUtils::availableCodecs())
    {
        if (codec.encoder == nullptr)
            continue;

        encoders.append(QStringLiteral("%1 (%2)").arg(exporter_utils::toString(codec.codec),
                                                      QString::fromLatin1(codec.encoder->name)));
    }

#endif

    if (!encoders.isEmpty())
        return encoders.join(QStringLiteral(", "));

    // No usable encoder: append a detection report to help diagnose why.
    QString report = QObject::tr("None");

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    report += QStringLiteral("<br><pre>%1</pre>")
                  .arg(FFmpegCodecUtils::diagnostics().toHtmlEscaped());
#endif

    return report;
}

#endif

} // namespace

AboutDialog::AboutDialog(QWidget* parent)
    : QDialog(parent)
{
    QSettings settings;

    setWindowTitle(tr("About Fluvel Set"));

    if (settings.contains("ui_geometry/about_dialog"))
        restoreGeometry(settings.value("ui_geometry/about_dialog").toByteArray());
    else
        resize(700, 400);

    ///////////////////////////////////////
    //////         Left Part        ///////
    ///////////////////////////////////////

    QLabel* iconLabel = new QLabel;
    iconLabel->setPixmap(il::appIcon().pixmap(48 * 3, 48 * 3));
    iconLabel->setAlignment(Qt::AlignCenter);

    QLabel* nameLabel = new QLabel("Fluvel Set");

    nameLabel->setStyleSheet(QString("font-size:%1;"
                                     "font-weight:700;"
                                     "color:#7662F2;")
                                 .arg(font_scale::css(1.8)));

    nameLabel->setAlignment(Qt::AlignCenter);

    QLabel* versionLabel = new QLabel;
    QFont font2;
    font_scale::apply(font2, 1.1);
    versionLabel->setFont(font2);

    QString shortVersion = FLUVEL_VERSION;

#ifdef FLUVEL_BUILD_VERSION
    if (QString(FLUVEL_BUILD_VERSION).startsWith("dev-"))
        shortVersion += "-dev (" FLUVEL_GIT_COMMIT ")";
#endif

    const QString verStr = QString(tr("Version ")) + shortVersion;

    versionLabel->setText(verStr);
    versionLabel->setAlignment(Qt::AlignCenter);
    versionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    QLabel* yearsLabel = new QLabel;
    QFont font3;
    font_scale::apply(font3, 0.9);
    yearsLabel->setFont(font3);
    yearsLabel->setText("© 2010–2026"
                        "\nFabien Bessy"
                        "\nLicensed under CeCILL v2.1");
    yearsLabel->setAlignment(Qt::AlignCenter);

    QPushButton* license = new QPushButton(tr("License"));
    license->setAutoDefault(false);

    QString locale = QLocale::system().name().section('_', 0, 0);

    const auto& config = ApplicationSettings::instance();
    const auto language = config.appLanguage();

    QString txtFile;
    if (language == Language::French || (language == Language::System && locale == "fr"))
        txtFile = QString(":/licenses/Licence_CeCILL_V2.1-fr.txt");
    else
        txtFile = QString(":/licenses/Licence_CeCILL_V2.1-en.txt");

    QFile file(txtFile);
    QTextEdit* licenseTextedit = new QTextEdit;

    if (file.open(QIODevice::ReadOnly))
        licenseTextedit->setText(QString::fromUtf8(file.readAll()));

    licenseTextedit->setReadOnly(true);

    QHBoxLayout* layoutLicense = new QHBoxLayout;
    layoutLicense->addWidget(licenseTextedit);

    licenseDialog_ = new QDialog(this);
    licenseDialog_->setWindowTitle(tr("License"));
    licenseDialog_->setLayout(layoutLicense);

    if (settings.contains("ui_geometry/license_window"))
    {
        licenseDialog_->restoreGeometry(
            settings.value("ui_geometry/license_window").toByteArray());
    }
    else
    {
        licenseDialog_->resize(500, 500);
    }

    connect(license, &QPushButton::clicked, licenseDialog_, &QDialog::show);

    // The licenses of the libraries distributed with the application, in the packages only.
    const QString thirdPartyLicenses = file_utils::thirdPartyLicensesFolder();
    QPushButton* thirdPartyLicensesButton = nullptr;

    if (!thirdPartyLicenses.isEmpty())
    {
        thirdPartyLicensesButton = new QPushButton(tr("Third-party licenses"));
        thirdPartyLicensesButton->setAutoDefault(false);

        connect(thirdPartyLicensesButton, &QPushButton::clicked, this,
                [thirdPartyLicenses]()
                { QDesktopServices::openUrl(QUrl::fromLocalFile(thirdPartyLicenses)); });
    }

    QVBoxLayout* leftLayout = new QVBoxLayout;
    leftLayout->addWidget(iconLabel);
    leftLayout->addWidget(nameLabel);
    leftLayout->addWidget(versionLabel);
    leftLayout->addWidget(yearsLabel);
    leftLayout->addSpacing(10);
    leftLayout->addWidget(license);

    if (thirdPartyLicensesButton)
        leftLayout->addWidget(thirdPartyLicensesButton);

    QLabel* linksLabel = new QLabel;

    linksLabel->setText(QString("<a href='https://fluvel-io.github.io/fluvel-set/docs/'>%1</a><br>"
                                "<a href='https://github.com/fluvel-io/fluvel-set/'>GitHub</a><br>"
                                "<a href='https://fluvel-io.github.io/fluvel-set/'>%2</a>")
                            .arg(tr("Documentation"), tr("Home")));

    linksLabel->setOpenExternalLinks(true);

    linksLabel->setAlignment(Qt::AlignCenter);

    linksLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);

    leftLayout->addSpacing(6);
    leftLayout->addWidget(linksLabel);

    leftLayout->addStretch(1);

    ///////////////////////////////////////
    ///////////////////////////////////////
    ///////////////////////////////////////

    ///////////////////////////////////////
    //////         Right Part        //////
    ///////////////////////////////////////

    QLabel* overviewLabel = new QLabel;
    overviewLabel->setAlignment(Qt::AlignJustify | Qt::AlignVCenter);
    overviewLabel->setWordWrap(true);

    overviewLabel->setText(
        tr("<p><b>Fluvel Set</b> is an application for segmenting images, real-time video and "
           "3D volumes with level-set active contours, built for fast, interactive "
           "experimentation. It can follow the contour evolution step by step, which makes it "
           "suited to research as well as to teaching.</p>"

           "<p>It includes preprocessing tools and quantitative evaluation metrics, and is free "
           "software.</p>"));

    QVBoxLayout* overviewLayout = new QVBoxLayout;
    overviewLayout->addWidget(overviewLabel);

    QLabel* scientificLabel = new QLabel;
    scientificLabel->setAlignment(Qt::AlignJustify | Qt::AlignVCenter);
    scientificLabel->setWordWrap(true);

    scientificLabel->setText(
        tr("<p><b>Scientific Background</b></p>"

           "<p>Fluvel Set integrates several fundamental methods in image segmentation, "
           "including discrete level-set approximation (Shi & Karl, 2008), "
           "region-based active contours (Chan & Vese, 2001), "
           "anisotropic diffusion filtering (Perona & Malik, 1990), "
           "and quantitative evaluation of segmentation results with standard overlap and "
           "distance measures.</p>"

           "<p>These methods provide a balance between computational efficiency, "
           "topological flexibility, and rigorous segmentation assessment.</p>"));

    QVBoxLayout* scientificLayout = new QVBoxLayout;
    scientificLayout->addWidget(scientificLabel);

    QLabel* authorLabel = new QLabel;
    authorLabel->setAlignment(Qt::AlignJustify | Qt::AlignVCenter);
    authorLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);

    authorLabel->setOpenExternalLinks(true);
    authorLabel->setWordWrap(true);

    authorLabel->setText(
        tr("<p><b>Fabien Bessy</b></p>"

           "<p>This project was originally developed in 2010 within the Pattern Recognition and "
           "Image Analysis research team, Laboratory of Computer Science (LIFAT), "
           "François Rabelais University, Tours, "
           "as part of the MSc in Medical Imaging.</p>"

           "<p>It has been modernized and extended in 2024–2026.</p>"

           "<p>Contact: "
           "<a href='mailto:fabien.bessy@gmail.com'>fabien.bessy@gmail.com</a></p>"));

    QVBoxLayout* authorLayout = new QVBoxLayout;
    authorLayout->addWidget(authorLabel);

    QTextEdit* techText = new QTextEdit;
    techText->setReadOnly(true);
    techText->setWordWrapMode(QTextOption::WordWrap);
    techText->setHtml(buildTechnicalSection());

    QVBoxLayout* techLayout = new QVBoxLayout;
    techLayout->addWidget(techText);

    QLabel* supportLabel = new QLabel;
    supportLabel->setAlignment(Qt::AlignJustify | Qt::AlignVCenter);
    supportLabel->setWordWrap(true);

    supportLabel->setText(
        tr("<p><b>Support Fluvel Set</b></p>"

           "<p>Fluvel Set is developed and maintained as an independent "
           "research-oriented project.</p>"

           "<p>If you find the software useful for research, teaching, "
           "or experimentation, you may support its continued development "
           "through a voluntary donation.</p>"

           "<p>Your support helps sustain long-term maintenance, "
           "improvements, and future extensions of the project.</p>"

           "<p><i>No features are restricted. Donations are entirely optional.</i></p>"));

    QPushButton* donate = new QPushButton(tr("Donate via PayPal"));
    donate->setAutoDefault(false);
    donate->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    connect(donate, &QPushButton::clicked, this,
            []()
            {
                QDesktopServices::openUrl(
                    QUrl("https://www.paypal.me/fabienbessy", QUrl::TolerantMode));
            });

    QVBoxLayout* supportLayout = new QVBoxLayout;
    supportLayout->addStretch();
    supportLayout->addWidget(supportLabel);
    supportLayout->addSpacing(16);
    supportLayout->addWidget(donate);
    supportLayout->addStretch();

    QWidget* page1 = new QWidget;
    QWidget* page2 = new QWidget;
    QWidget* page3 = new QWidget;
    QWidget* page4 = new QWidget;
    QWidget* page5 = new QWidget;
    page1->setLayout(overviewLayout);
    page2->setLayout(scientificLayout);
    page3->setLayout(authorLayout);
    page4->setLayout(techLayout);
    page5->setLayout(supportLayout);

    auto* tabs = new AnimatedTabWidget;

    tabs->setDocumentMode(true);
    tabs->setUsesScrollButtons(false);

    tabs->addTab(page1, tr("Overview"));
    tabs->addTab(page2, tr("Scientific"));
    tabs->addTab(page3, tr("Author"));
    tabs->addTab(page4, tr("Technical"));
    tabs->addTab(page5, tr("Support"));

    ///////////////////////////////////////
    ///////////////////////////////////////
    ///////////////////////////////////////

    QHBoxLayout* layoutThis = new QHBoxLayout;
    layoutThis->addLayout(leftLayout);
    layoutThis->addWidget(tabs);
    layoutThis->setSizeConstraint(QLayout::SetMinimumSize);

    this->setLayout(layoutThis);
}

void AboutDialog::openHomepage()
{
    QDesktopServices::openUrl(QUrl(kProjectUrl, QUrl::TolerantMode));
}

QString AboutDialog::featuresSection()
{
    // The options that were switched on, and whose library was found, at build time.
    const auto line = [](const QString& name, bool available)
    {
        return name + ": " + (available ? tr("available") : tr("not available in this build")) +
               "<br>";
    };

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
    constexpr bool volume = true;
#else
    constexpr bool volume = false;
#endif

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    constexpr bool rendering3d = true;
#else
    constexpr bool rendering3d = false;
#endif

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    constexpr bool camera = true;
#else
    constexpr bool camera = false;
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    constexpr bool media = true;
#else
    constexpr bool media = false;
#endif

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    constexpr bool videoExport = true;
#else
    constexpr bool videoExport = false;
#endif

    QString html;

    html += "<div style='font-size:" + font_scale::css(1.1) +
            "; font-weight:bold; margin-top:10px; margin-bottom:6px;'>" + tr("Features") + "</div>";

    html += "<div style='font-family:monospace; margin-bottom:8px;'>";
    html += line(tr("Volume session"), volume);
    html += line(tr("3D rendering"), rendering3d);
    html += line(tr("Camera source"), camera);
    html += line(tr("Media source"), media);
    html += line(tr("Video export"), videoExport);
    html += "</div>";

    return html;
}

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
QString AboutDialog::volumeFormatsSection()
{
    QString html;

    html += "<div style='margin-bottom:4px;'><b>" + tr("Volumes") + "</b></div>";

    html += "<div style='margin-left:12px; font-size:" + font_scale::css(0.9) +
            "; color:#444; margin-bottom:6px;'>";
    html += tr("Volumes are read by Fluvel Set, and a segmentation can be written as a mask. "
               "Image series and folders use the image formats above.");
    html += "</div>";

    html += "<div style='font-family:monospace; white-space:normal; word-wrap:break-word; "
            "margin-bottom:8px;'>";
    html += tr("Read") + ": NRRD (.nrrd, .nhdr), MetaImage (.mha, .mhd), " +
            "NIfTI-1 (.nii, .nii.gz), " + tr("raw (sizes asked)") + "<br>";
    html += tr("Write") + ": NRRD (.nrrd), NIfTI-1 (.nii, .nii.gz), " +
            tr("masks only (8 bits per voxel)") + "<br>";

    html += tr("Voxel types") + ": uint8, int8, uint16, int16, uint32, int32, float32 (float64 " +
            tr("is converted to float32") + ")<br>";

    // The compressed volumes are read with zlib, which is optional at build time.
#ifdef FLUVEL_HAS_ZLIB
    html += tr("Compressed (gzip)") + ": " + tr("supported");
#else
    html += tr("Compressed (gzip)") + ": " + tr("not supported (zlib not found at build time)");
#endif

    // DICOM is read with GDCM, which is optional at build time.
#ifdef FLUVEL_ENABLE_DICOM
    html += "<br>DICOM: " + tr("supported");
#else
    html += "<br>DICOM: " + tr("not supported (GDCM not found at build time)");
#endif

    html += "</div>";

    return html;
}
#endif

QString AboutDialog::buildTechnicalSection()
{
    const auto readFormatsRaw = QImageReader::supportedImageFormats();
    QStringList readFormats;
    readFormats.reserve(readFormatsRaw.size());

    for (const auto& f : readFormatsRaw)
    {
        readFormats << QString::fromLatin1(f).toUpper();
    }

    const auto writeFormatsRaw = QImageWriter::supportedImageFormats();
    QStringList writeFormats;
    writeFormats.reserve(writeFormatsRaw.size());

    for (const auto& f : writeFormatsRaw)
    {
        writeFormats << QString::fromLatin1(f).toUpper();
    }

    readFormats.sort();
    writeFormats.sort();

    QSettings s;
    QFileInfo info(s.fileName());
    QString configDir = info.dir().absolutePath();

    QString html;

    // =========================
    // Title
    // =========================

    html += "<div style='font-size:" + font_scale::css(1.4) +
            "; font-weight:bold; margin-bottom:12px;'>" + tr("Technical information") + "</div>";

    // =========================
    // Application
    // =========================

    html += "<div style='font-size:" + font_scale::css(1.2) +
            "; font-weight:bold; margin-top:8px;'>" + tr("Application") + "</div>";

    html += "<div style='margin-left:12px;'>";

    html += "<div style='margin-bottom:8px;'><b>" + tr("Version") + ":</b> " +
            buildVersionString() + "</div>";

    html += "<div style='margin-bottom:4px;'><b>" + tr("Configuration directory") + "</b></div>";

    html += "<div style='font-family:monospace; margin-bottom:8px;'>" + configDir + "</div>";

    // What this build has, then the formats of each feature.
    html += featuresSection();

    html += "<div style='font-size:" + font_scale::css(1.1) +
            "; font-weight:bold; margin-top:10px; margin-bottom:6px;'>" + tr("Formats") + "</div>";

    html += "<div style='margin-bottom:4px;'><b>" + tr("Images") + "</b></div>";

    html += "<div style='margin-left:12px; font-size:" + font_scale::css(0.9) +
            "; color:#444; margin-bottom:6px;'>";
    html += tr("Image format support is provided by Qt image format plugins.") + "<br>";
    html += tr("Available formats depend on the Qt installation and platform.");
    html += "</div>";

    html += "<div style='font-family:monospace; white-space:normal; word-wrap:break-word; "
            "margin-bottom:8px;'>";
    html += tr("Read") + ": " + readFormats.join(", ") + "<br>";
    html += tr("Write") + ": " + writeFormats.join(", ");
    html += "</div>";

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
    // The image session also opens a DICOM file, in a reduced mode (GDCM is optional).
    html += "<div style='margin-bottom:8px;'>DICOM: ";
#ifdef FLUVEL_ENABLE_DICOM
    html += tr("supported (reduced mode, shown in 8 bits)");
#else
    html += tr("not supported (GDCM not found at build time)");
#endif
    html += "</div>";

    html += volumeFormatsSection();
#endif

    // Only the video sources that this build has.
#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
    html += "<div style='margin-bottom:4px;'><b>" + tr("Media sources") + "</b></div>";

    html += "<div style='margin-left:12px; font-size:" + font_scale::css(0.9) +
            "; color:#444; margin-bottom:6px;'>";
    html += tr("Media source support is provided by Fluvel Set and Qt Multimedia.") + "<br>";
    html += tr("Available features depend on the platform and multimedia backend.");
    html += "</div>";

    html += "<div style='font-family:monospace; margin-bottom:8px;'>";
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    html += tr("Camera devices") + "<br>";
#endif
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    html += "HTTP / HTTPS<br>";
    html += "RTSP<br>";
    html += "HLS (M3U8)";
#endif
    html += "</div>";
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    html += "<div style='margin-bottom:4px;'><b>" + tr("Local video files") + "</b></div>";

    html += "<div style='font-family:monospace; white-space:normal; word-wrap:break-word; "
            "margin-bottom:8px;'>";
    html += tr("Video codecs: %1").arg(media_format_utils::supportedVideoCodecs()) + "<br>";
    html += tr("Audio codecs: %1").arg(media_format_utils::supportedAudioCodecs()) + "<br>";
    html += tr("File formats: %1").arg(media_format_utils::supportedMediaContainers());
    html += "</div>";
#endif

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    html += "<div style='margin-bottom:4px;'><b>" + tr("Video export") + "</b></div>";

    html += "<div style='margin-left:12px; font-size:" + font_scale::css(0.9) +
            "; color:#444; margin-bottom:6px;'>";
    html += tr("Video export support is provided by FFmpeg.") + "<br>";
    html += tr("Available encoders depend on the FFmpeg build bundled with the application, "
               "the platform, and available hardware.");
    html += "</div>";

    html += "<div style='font-family:monospace; white-space:normal; word-wrap:break-word; "
            "margin-bottom:8px;'>";

    html += QString("FFmpeg") + ": " + ffmpegVersionString() + "<br>";
    html += tr("Encoders") + ": " + availableVideoEncoders();

    html += "</div>";
#endif

    html += "</div>"; // end Application block

    // =========================
    // Environment
    // =========================

    html += "<div style='font-size:" + font_scale::css(1.2) +
            "; font-weight:bold; margin-top:14px;'>" + tr("Environment") + "</div>";

    html += "<div style='margin-left:12px; font-family:monospace; white-space:pre-wrap;'>" +
            runtimeInfo() + "<br>" + tr("Qt (runtime)") + ": " + QString(qVersion()) + "</div>";

    // =========================
    // Package
    // =========================

    html += "<div style='font-size:" + font_scale::css(1.2) +
            "; font-weight:bold; margin-top:14px;'>" + tr("Package") + "</div>";

    html += "<div style='margin-left:12px; font-family:monospace;'>" + tr("Type") + ": " +
            packageType() + "</div>";

    // =========================
    // Build
    // =========================

    html += "<div style='font-size:" + font_scale::css(1.2) +
            "; font-weight:bold; margin-top:14px;'>" + tr("Build") + "</div>";

    auto addLine = [&](const QString& label, const QString& value)
    {
        return label + ": " + value + "<br>";
    };

    QString htmlBlock =
        "<div style='margin-left:12px; font-family:monospace; white-space:pre-wrap;'>";

    htmlBlock += addLine(tr("Git commit"), FLUVEL_GIT_COMMIT);
    htmlBlock += addLine(tr("Build type"), buildType());
    htmlBlock += addLine(tr("Build origin"), FLUVEL_BUILD_ORIGIN);
    htmlBlock += addLine(tr("Build date (UTC)"), formattedBuildDate());
    htmlBlock += addLine(tr("Qt (build)"), QString(QT_VERSION_STR));
    htmlBlock += addLine(tr("Compiler"), compilerInfo());
    htmlBlock += addLine(tr("CMake"), FLUVEL_CMAKE_VERSION);

    htmlBlock += "</div>";

    html += htmlBlock;

    // =========================
    // Fingerprint
    // =========================

    html += "<div style='font-size:" + font_scale::css(1.2) +
            "; font-weight:bold; margin-top:14px;'>" + tr("Build fingerprint") + "</div>";

    html +=
        "<div style='margin-left:12px; font-family:monospace;'>" + buildFingerprint() + "</div>";

    return html;
}

void AboutDialog::closeEvent(QCloseEvent* event)
{
    QSettings settings;

    settings.setValue("ui_geometry/about_dialog", saveGeometry());
    settings.setValue("ui_geometry/license_window", licenseDialog_->saveGeometry());

    QDialog::closeEvent(event);
}

} // namespace fluvel
