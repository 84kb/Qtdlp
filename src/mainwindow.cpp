#include "mainwindow.h"

#include "downloadtask.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QFile>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QCloseEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStatusBar>
#include <QProcess>
#include <QProcessEnvironment>
#include <QInputDialog>
#include <QSizePolicy>
#include <QEventLoop>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QDialog>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QStorageInfo>
#include <QTranslator>
#include <algorithm>

namespace {
const QString kDefaultVideoFormat = QStringLiteral("bv*[ext=mp4]+ba[ext=m4a]/b[ext=mp4]/bv*+ba/b");

QString normalizedFormatText(const QString& raw, const QString& fallback = kDefaultVideoFormat) {
    const QString trimmed = raw.trimmed();
    if (!trimmed.isEmpty()) {
        return trimmed;
    }
    return fallback.trimmed().isEmpty() ? kDefaultVideoFormat : fallback.trimmed();
}

bool subtitleLangSelectionMayIncludeLiveChat(const QString& raw) {
    const QStringList parts = raw.split(',', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return true;
    }

    bool includesAll = false;
    bool includesLiveChat = false;
    bool excludesLiveChat = false;
    for (QString part : parts) {
        part = part.trimmed().toLower();
        if (part.isEmpty()) {
            continue;
        }
        if (part == "all") {
            includesAll = true;
            continue;
        }
        if (part == "live_chat") {
            includesLiveChat = true;
            continue;
        }
        if (part == "-live_chat") {
            excludesLiveChat = true;
        }
    }
    return !excludesLiveChat && (includesAll || includesLiveChat);
}

QString effectiveSubtitleConversion(bool embedSubs, const QString& subLang, const QString& convertSubs) {
    const QString trimmedConvert = convertSubs.trimmed();
    if (!embedSubs || (!trimmedConvert.isEmpty() && trimmedConvert != "none")) {
        return trimmedConvert;
    }
    if (!subtitleLangSelectionMayIncludeLiveChat(subLang)) {
        return trimmedConvert;
    }
    // YouTube premiere/live chat is downloaded as live_chat json, so force conversion
    // when embedding is requested to produce an embeddable subtitle stream.
    return QStringLiteral("srt");
}
}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setupUi();
    setupConnections();
    applyStyle();
    loadSettings();
}

void MainWindow::setupUi() {
    setWindowTitle(tr("Qtdlp - yt-dlp GUI"));
    resize(1320, 820);

    auto* root = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(14, 14, 14, 14);
    rootLayout->setSpacing(10);

    auto* tabs = new QTabWidget(this);
    auto* downloadTab = new QWidget(this);
    auto* monitorTab = new QWidget(this);
    auto* settingsTab = new QWidget(this);
    tabs->addTab(downloadTab, tr("Downloads"));
    tabs->addTab(monitorTab, tr("Channel Monitor"));
    tabs->addTab(settingsTab, tr("Settings"));
    rootLayout->addWidget(tabs, 1);
    setCentralWidget(root);

    auto* dlLayout = new QVBoxLayout(downloadTab);
    dlLayout->setSpacing(10);
    auto* dlSplitter = new QSplitter(Qt::Horizontal, downloadTab);
    auto* leftPane = new QWidget(downloadTab);
    auto* rightPane = new QWidget(downloadTab);
    auto* leftLayout = new QVBoxLayout(leftPane);
    auto* rightLayout = new QVBoxLayout(rightPane);
    leftLayout->setSpacing(10);
    rightLayout->setSpacing(10);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    auto* inputBox = new QGroupBox(tr("New Task"), leftPane);
    auto* inputForm = new QFormLayout(inputBox);
    m_urlEdit = new QLineEdit(leftPane);
    m_outputDirEdit = new QLineEdit(QDir::homePath() + "/Downloads", leftPane);
    auto* browseBtn = new QPushButton(tr("Browse"), leftPane);
    auto* outDirRow = new QHBoxLayout();
    outDirRow->addWidget(m_outputDirEdit, 1);
    outDirRow->addWidget(browseBtn);
    m_formatCombo = new QComboBox(leftPane);
    m_formatCombo->setEditable(true);
    m_formatCombo->addItems({kDefaultVideoFormat, "bv*+ba/b", "best", "mp4", "m4a", "mp3"});
    m_parallelSpin = new QSpinBox(leftPane);
    m_parallelSpin->setRange(1, 16);
    m_parallelSpin->setValue(3);
    inputForm->addRow(tr("URL:"), m_urlEdit);
    inputForm->addRow(tr("Save to:"), outDirRow);
    inputForm->addRow(tr("Format:"), m_formatCombo);
    inputForm->addRow(tr("Max parallel:"), m_parallelSpin);
    leftLayout->addWidget(inputBox);

    auto* presetRow = new QHBoxLayout();
    m_presetCombo = new QComboBox(leftPane);
    m_presetCombo->setEditable(false);
    m_savePresetButton = new QPushButton(tr("Save Preset"), leftPane);
    m_applyPresetButton = new QPushButton(tr("Apply Preset"), leftPane);
    m_deletePresetButton = new QPushButton(tr("Delete Preset"), leftPane);
    m_exportPresetButton = new QPushButton(tr("Export Preset"), leftPane);
    m_importPresetButton = new QPushButton(tr("Import Preset"), leftPane);
    presetRow->addWidget(new QLabel(tr("Preset:"), leftPane));
    presetRow->addWidget(m_presetCombo, 1);
    presetRow->addWidget(m_savePresetButton);
    presetRow->addWidget(m_applyPresetButton);
    presetRow->addWidget(m_deletePresetButton);
    presetRow->addWidget(m_exportPresetButton);
    presetRow->addWidget(m_importPresetButton);
    leftLayout->addLayout(presetRow);

    auto* optionsBox = new QGroupBox(tr("Options by Category"), leftPane);
    auto* optionsBoxLayout = new QVBoxLayout(optionsBox);
    auto* optionTabs = new QTabWidget(leftPane);
    auto createOptionsPage = [optionTabs, leftPane](const QString& title) {
        auto* scroll = new QScrollArea(leftPane);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* page = new QWidget(scroll);
        scroll->setWidget(page);
        optionTabs->addTab(scroll, title);
        return page;
    };
    auto* generalTab = createOptionsPage(tr("General"));
    auto* vaTab = createOptionsPage(tr("Video/Audio"));
    auto* networkTab = createOptionsPage(tr("Network"));
    auto* subtitlesTab = createOptionsPage(tr("Subtitles"));
    auto* postTab = createOptionsPage(tr("Postprocess"));
    auto* advancedTab = createOptionsPage(tr("Advanced"));
    optionsBoxLayout->addWidget(optionTabs);
    leftLayout->addWidget(optionsBox);

    auto* generalLayout = new QFormLayout(generalTab);
    m_noPlaylistCheck = new QCheckBox(tr("Single video only"), generalTab);
    m_ignoreErrorsCheck = new QCheckBox(tr("Ignore errors"), generalTab);
    m_noWarningsCheck = new QCheckBox(tr("No warnings"), generalTab);
    m_preferFreeFormatsCheck = new QCheckBox(tr("Prefer free formats"), generalTab);
    m_noCheckCertificatesCheck = new QCheckBox(tr("Do not check certificates"), generalTab);
    m_geoBypassCheck = new QCheckBox(tr("Geo bypass"), generalTab);
    m_liveFromStartCheck = new QCheckBox(tr("Live from start"), generalTab);
    m_writeInfoJsonCheck = new QCheckBox(tr("Write info json"), generalTab);
    m_forceOverwriteCheck = new QCheckBox(tr("Force overwrite"), generalTab);
    m_noMtimeCheck = new QCheckBox(tr("Do not use mtime"), generalTab);
    m_matchTitleEdit = new QLineEdit(generalTab);
    m_matchTitleEdit->setPlaceholderText(tr("Regex title filter"));
    generalLayout->addRow(m_noPlaylistCheck);
    generalLayout->addRow(m_ignoreErrorsCheck);
    generalLayout->addRow(m_noWarningsCheck);
    generalLayout->addRow(m_preferFreeFormatsCheck);
    generalLayout->addRow(m_noCheckCertificatesCheck);
    generalLayout->addRow(m_geoBypassCheck);
    generalLayout->addRow(m_liveFromStartCheck);
    generalLayout->addRow(m_writeInfoJsonCheck);
    generalLayout->addRow(m_forceOverwriteCheck);
    generalLayout->addRow(m_noMtimeCheck);
    generalLayout->addRow(tr("Match title:"), m_matchTitleEdit);

    auto* vaLayout = new QFormLayout(vaTab);
    m_audioFormatCombo = new QComboBox(vaTab);
    m_audioFormatCombo->setEditable(true);
    m_audioFormatCombo->addItems({"none", "mp3", "m4a", "opus", "wav", "flac"});
    m_audioQualityCombo = new QComboBox(vaTab);
    m_audioQualityCombo->setEditable(true);
    m_audioQualityCombo->addItems({"default", "0", "3", "5", "7", "9"});
    m_remuxVideoCombo = new QComboBox(vaTab);
    m_remuxVideoCombo->setEditable(true);
    m_remuxVideoCombo->addItems({"none", "mp4", "mkv", "webm", "mov"});
    m_recodeVideoCombo = new QComboBox(vaTab);
    m_recodeVideoCombo->setEditable(true);
    m_recodeVideoCombo->addItems({"none", "mp4", "mkv", "webm", "flv", "avi"});
    m_formatSortEdit = new QLineEdit(vaTab);
    m_formatSortEdit->setPlaceholderText("res,fps,hdr:12,vcodec");
    vaLayout->addRow(tr("Extract audio format:"), m_audioFormatCombo);
    vaLayout->addRow(tr("Audio quality:"), m_audioQualityCombo);
    vaLayout->addRow(tr("Remux video:"), m_remuxVideoCombo);
    vaLayout->addRow(tr("Recode video:"), m_recodeVideoCombo);
    vaLayout->addRow(tr("Format sort:"), m_formatSortEdit);

    auto* networkLayout = new QFormLayout(networkTab);
    m_rateLimitCombo = new QComboBox(networkTab);
    m_rateLimitCombo->setEditable(true);
    m_rateLimitCombo->addItems({"none", "1M", "5M", "10M", "20M"});
    m_retriesSpin = new QSpinBox(networkTab);
    m_retriesSpin->setRange(-1, 100);
    m_retriesSpin->setSpecialValueText(tr("default"));
    m_retriesSpin->setValue(-1);
    m_fragmentRetriesSpin = new QSpinBox(networkTab);
    m_fragmentRetriesSpin->setRange(-1, 100);
    m_fragmentRetriesSpin->setSpecialValueText(tr("default"));
    m_fragmentRetriesSpin->setValue(-1);
    m_concurrentFragmentsSpin = new QSpinBox(networkTab);
    m_concurrentFragmentsSpin->setRange(1, 16);
    m_concurrentFragmentsSpin->setValue(1);
    m_socketTimeoutSpin = new QSpinBox(networkTab);
    m_socketTimeoutSpin->setRange(0, 600);
    m_socketTimeoutSpin->setValue(0);
    m_retryOnRateLimitCheck = new QCheckBox(tr("Pause and retry on rate limit"), networkTab);
    m_retryOnRateLimitDelaySpin = new QSpinBox(networkTab);
    m_retryOnRateLimitDelaySpin->setRange(10, 86400);
    m_retryOnRateLimitDelaySpin->setValue(300);
    m_proxyEdit = new QLineEdit(networkTab);
    m_proxyEdit->setPlaceholderText("http://127.0.0.1:8080");
    m_cookiesFileEdit = new QLineEdit(networkTab);
    auto* cookiesBrowseBtn = new QPushButton(tr("Browse"), networkTab);
    auto* cookiesRow = new QHBoxLayout();
    cookiesRow->addWidget(m_cookiesFileEdit, 1);
    cookiesRow->addWidget(cookiesBrowseBtn);
    m_cookiesFromBrowserCombo = new QComboBox(networkTab);
    m_cookiesFromBrowserCombo->addItems({"none", "chrome", "edge", "firefox", "brave", "chromium", "opera", "vivaldi", "safari"});
    m_cookiesFromBrowserProfileEdit = new QLineEdit(networkTab);
    m_cookiesFromBrowserProfileEdit->setPlaceholderText(tr("Profile (optional)"));
    m_sleepRequestsEdit = new QLineEdit(networkTab);
    m_sleepRequestsEdit->setPlaceholderText("0");
    m_sleepIntervalEdit = new QLineEdit(networkTab);
    m_sleepIntervalEdit->setPlaceholderText("0");
    m_maxSleepIntervalEdit = new QLineEdit(networkTab);
    m_maxSleepIntervalEdit->setPlaceholderText("0");
    m_skipUnavailableFragmentsCheck = new QCheckBox(tr("Skip unavailable fragments"), networkTab);
    m_abortOnUnavailableFragmentCheck = new QCheckBox(tr("Abort on unavailable fragment"), networkTab);
    m_userAgentEdit = new QLineEdit(networkTab);
    m_userAgentEdit->setPlaceholderText("Mozilla/5.0 ...");
    networkLayout->addRow(tr("Rate limit:"), m_rateLimitCombo);
    networkLayout->addRow(tr("Retries:"), m_retriesSpin);
    networkLayout->addRow(tr("Fragment retries:"), m_fragmentRetriesSpin);
    networkLayout->addRow(tr("Concurrent fragments:"), m_concurrentFragmentsSpin);
    networkLayout->addRow(tr("Socket timeout (sec):"), m_socketTimeoutSpin);
    networkLayout->addRow(m_retryOnRateLimitCheck);
    networkLayout->addRow(tr("Retry delay (sec):"), m_retryOnRateLimitDelaySpin);
    networkLayout->addRow(tr("Proxy:"), m_proxyEdit);
    networkLayout->addRow(tr("Cookies file:"), cookiesRow);
    networkLayout->addRow(tr("Cookies from browser:"), m_cookiesFromBrowserCombo);
    networkLayout->addRow(tr("Browser profile:"), m_cookiesFromBrowserProfileEdit);
    networkLayout->addRow(tr("Sleep requests (sec):"), m_sleepRequestsEdit);
    networkLayout->addRow(tr("Sleep interval (sec):"), m_sleepIntervalEdit);
    networkLayout->addRow(tr("Max sleep interval (sec):"), m_maxSleepIntervalEdit);
    networkLayout->addRow(m_skipUnavailableFragmentsCheck);
    networkLayout->addRow(m_abortOnUnavailableFragmentCheck);
    networkLayout->addRow(tr("User-Agent:"), m_userAgentEdit);

    auto* subtitlesLayout = new QFormLayout(subtitlesTab);
    m_writeSubsCheck = new QCheckBox(tr("Write subtitles"), subtitlesTab);
    m_writeAutoSubsCheck = new QCheckBox(tr("Write auto subtitles"), subtitlesTab);
    m_embedSubsCheck = new QCheckBox(tr("Embed subtitles"), subtitlesTab);
    m_subLangCombo = new QComboBox(subtitlesTab);
    m_subLangCombo->setEditable(true);
    m_subLangCombo->addItems({"all", "en", "ja", "en,ja"});
    m_subFormatCombo = new QComboBox(subtitlesTab);
    m_subFormatCombo->setEditable(true);
    m_subFormatCombo->addItems({"default", "srt", "vtt", "ass"});
    m_convertSubsCombo = new QComboBox(subtitlesTab);
    m_convertSubsCombo->setEditable(true);
    m_convertSubsCombo->addItems({"none", "srt", "vtt", "ass"});
    subtitlesLayout->addRow(m_writeSubsCheck);
    subtitlesLayout->addRow(m_writeAutoSubsCheck);
    subtitlesLayout->addRow(m_embedSubsCheck);
    subtitlesLayout->addRow(tr("Subtitle languages:"), m_subLangCombo);
    subtitlesLayout->addRow(tr("Subtitle format:"), m_subFormatCombo);
    subtitlesLayout->addRow(tr("Convert subtitles:"), m_convertSubsCombo);

    auto* postLayout = new QFormLayout(postTab);
    m_writeThumbnailCheck = new QCheckBox(tr("Write thumbnail"), postTab);
    m_embedThumbnailCheck = new QCheckBox(tr("Embed thumbnail"), postTab);
    m_embedMetadataCheck = new QCheckBox(tr("Embed metadata"), postTab);
    m_xattrsCheck = new QCheckBox(tr("Write xattrs"), postTab);
    m_sponsorBlockCombo = new QComboBox(postTab);
    m_sponsorBlockCombo->setEditable(true);
    m_sponsorBlockCombo->addItems({"none", "mark all", "remove all"});
    m_convertThumbnailsCombo = new QComboBox(postTab);
    m_convertThumbnailsCombo->setEditable(true);
    m_convertThumbnailsCombo->addItems({"none", "jpg", "png", "webp"});
    m_embedChaptersCheck = new QCheckBox(tr("Embed chapters"), postTab);
    m_removeChaptersEdit = new QLineEdit(postTab);
    m_removeChaptersEdit->setPlaceholderText("*10:15-inf intro");
    postLayout->addRow(m_writeThumbnailCheck);
    postLayout->addRow(m_embedThumbnailCheck);
    postLayout->addRow(m_embedMetadataCheck);
    postLayout->addRow(m_xattrsCheck);
    postLayout->addRow(m_embedChaptersCheck);
    postLayout->addRow(tr("Convert thumbnails:"), m_convertThumbnailsCombo);
    postLayout->addRow(tr("Remove chapters pattern:"), m_removeChaptersEdit);
    postLayout->addRow(tr("SponsorBlock:"), m_sponsorBlockCombo);

    auto* advancedLayout = new QVBoxLayout(advancedTab);
    auto* advancedForm = new QFormLayout();
    m_outputTemplateEdit = new QLineEdit(advancedTab);
    m_outputTemplateEdit->setPlaceholderText("%(title)s.%(ext)s");
    auto* outputTemplateBuilderButton = new QPushButton(tr("Builder"), advancedTab);
    auto* outputTemplateRow = new QHBoxLayout();
    outputTemplateRow->addWidget(m_outputTemplateEdit, 1);
    outputTemplateRow->addWidget(outputTemplateBuilderButton);
    m_downloadArchiveEdit = new QLineEdit(advancedTab);
    auto* archiveBrowseBtn = new QPushButton(tr("Browse"), advancedTab);
    auto* archiveRow = new QHBoxLayout();
    archiveRow->addWidget(m_downloadArchiveEdit, 1);
    archiveRow->addWidget(archiveBrowseBtn);
    m_playlistStartSpin = new QSpinBox(advancedTab);
    m_playlistStartSpin->setRange(0, 999999);
    m_playlistStartSpin->setSpecialValueText(tr("none"));
    m_playlistEndSpin = new QSpinBox(advancedTab);
    m_playlistEndSpin->setRange(0, 999999);
    m_playlistEndSpin->setSpecialValueText(tr("none"));
    m_playlistItemsEdit = new QLineEdit(advancedTab);
    m_playlistItemsEdit->setPlaceholderText("1,3,5-10");
    m_maxDownloadsSpin = new QSpinBox(advancedTab);
    m_maxDownloadsSpin->setRange(0, 999999);
    m_maxDownloadsSpin->setSpecialValueText(tr("none"));
    advancedForm->addRow(tr("Output template:"), outputTemplateRow);
    advancedForm->addRow(tr("Download archive:"), archiveRow);
    advancedForm->addRow(tr("Playlist start:"), m_playlistStartSpin);
    advancedForm->addRow(tr("Playlist end:"), m_playlistEndSpin);
    advancedForm->addRow(tr("Playlist items:"), m_playlistItemsEdit);
    advancedForm->addRow(tr("Max downloads:"), m_maxDownloadsSpin);
    advancedLayout->addLayout(advancedForm);
    auto* catalogControls = new QHBoxLayout();
    m_catalogArgCombo = new QComboBox(advancedTab);
    m_catalogArgCombo->setEditable(true);
    m_catalogArgCombo->setInsertPolicy(QComboBox::NoInsert);
    auto addCatalogItem = [this](const QString& name, const QString& arg, bool requiresValue) {
        m_catalogArgCombo->addItem(name, arg);
        const int idx = m_catalogArgCombo->count() - 1;
        m_catalogArgCombo->setItemData(idx, requiresValue, Qt::UserRole + 1);
    };
    addCatalogItem("--download-archive <file>", "--download-archive", true);
    addCatalogItem("--cookies <file>", "--cookies", true);
    addCatalogItem("--cookies-from-browser <browser>", "--cookies-from-browser", true);
    addCatalogItem("--proxy <url>", "--proxy", true);
    addCatalogItem("--sponsorblock-mark all", "--sponsorblock-mark", true);
    addCatalogItem("--write-comments", "--write-comments", false);
    addCatalogItem("--write-description", "--write-description", false);
    addCatalogItem("--restrict-filenames", "--restrict-filenames", false);
    addCatalogItem("--trim-filenames <len>", "--trim-filenames", true);
    m_catalogValueEdit = new QLineEdit(advancedTab);
    m_catalogValueEdit->setPlaceholderText(tr("Optional value"));
    m_addCatalogArgButton = new QPushButton(tr("Add"), advancedTab);
    m_removeCatalogArgButton = new QPushButton(tr("Remove Selected"), advancedTab);
    catalogControls->addWidget(m_catalogArgCombo, 2);
    catalogControls->addWidget(m_catalogValueEdit, 2);
    catalogControls->addWidget(m_addCatalogArgButton);
    catalogControls->addWidget(m_removeCatalogArgButton);
    advancedLayout->addLayout(catalogControls);
    m_catalogArgsTable = new QTableWidget(advancedTab);
    m_catalogArgsTable->setColumnCount(2);
    m_catalogArgsTable->setHorizontalHeaderLabels({tr("Argument"), tr("Value")});
    m_catalogArgsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_catalogArgsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_catalogArgsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_catalogArgsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_catalogArgsTable->setMinimumHeight(220);
    m_catalogArgsTable->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    advancedLayout->addWidget(m_catalogArgsTable, 1);

    auto* controls = new QHBoxLayout();
    m_startButton = new QPushButton(tr("Add Task"), leftPane);
    m_stopSelectedButton = new QPushButton(tr("Stop Selected"), leftPane);
    m_stopAllButton = new QPushButton(tr("Stop All"), leftPane);
    m_importArgsButton = new QPushButton(tr("Import to GUI"), leftPane);
    controls->addWidget(m_startButton);
    controls->addWidget(m_stopSelectedButton);
    controls->addWidget(m_stopAllButton);
    controls->addStretch(1);
    leftLayout->addLayout(controls);
    leftLayout->addStretch(1);

    auto* taskBox = new QGroupBox(tr("Task List"), rightPane);
    auto* taskLayout = new QVBoxLayout(taskBox);
    m_taskTable = new QTableWidget(rightPane);
    m_taskTable->setColumnCount(6);
    m_taskTable->setHorizontalHeaderLabels({
        tr("Task ID"), tr("Title"), tr("Status"), tr("Format"), tr("Output"), tr("Source")
    });
    m_taskTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_taskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_taskTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_taskTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    taskLayout->addWidget(m_taskTable);
    rightLayout->addWidget(taskBox, 3);

    auto* logBox = new QGroupBox(tr("Log Output"), rightPane);
    auto* logLayout = new QVBoxLayout(logBox);
    m_logEdit = new QPlainTextEdit(rightPane);
    m_logEdit->setReadOnly(true);
    m_logEdit->setMaximumBlockCount(2000);
    logLayout->addWidget(m_logEdit);
    rightLayout->addWidget(logBox, 2);

    dlSplitter->addWidget(leftPane);
    dlSplitter->addWidget(rightPane);
    dlSplitter->setStretchFactor(0, 4);
    dlSplitter->setStretchFactor(1, 5);
    dlLayout->addWidget(dlSplitter, 1);

    auto* previewBox = new QGroupBox(tr("Resolved Arguments"), downloadTab);
    auto* previewLayout = new QVBoxLayout(previewBox);
    auto* previewRow = new QHBoxLayout();
    m_argsPreviewEdit = new QLineEdit(downloadTab);
    m_argsPreviewEdit->setReadOnly(true);
    m_importArgsButton->setParent(previewBox);
    m_importArgsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_importArgsButton->setFixedWidth(m_importArgsButton->sizeHint().width() + 12);
    previewRow->addWidget(m_argsPreviewEdit, 1);
    previewRow->addWidget(m_importArgsButton);
    previewLayout->addLayout(previewRow);
    dlLayout->addWidget(previewBox, 0);

    auto* monLayout = new QVBoxLayout(monitorTab);
    auto* monBox = new QGroupBox(tr("YouTube Monitoring (RSSHub)"), monitorTab);
    auto* monForm = new QFormLayout(monBox);
    m_channelIdEdit = new QLineEdit(monitorTab);
    m_channelIdEdit->setPlaceholderText(tr("Channel ID / URL / @handle"));
    m_channelIdEdit->setClearButtonEnabled(true);
    m_channelIdEdit->setToolTip(tr("Monitoring target channel. Examples: UC..., https://www.youtube.com/channel/..., https://www.youtube.com/@..., @handle"));
    m_channelOutputDirEdit = new QLineEdit(QDir::homePath() + "/Downloads", monitorTab);
    auto* channelOutputBrowseBtn = new QPushButton(tr("Browse"), monitorTab);
    auto* channelOutputRow = new QHBoxLayout();
    channelOutputRow->addWidget(m_channelOutputDirEdit, 1);
    channelOutputRow->addWidget(channelOutputBrowseBtn);
    m_channelPresetCombo = new QComboBox(monitorTab);
    m_channelPresetCombo->setEditable(false);
    m_channelSaveShortsCheck = new QCheckBox(tr("Save shorts"), monitorTab);
    m_channelSaveShortsCheck->setChecked(true);
    m_channelSaveLiveCheck = new QCheckBox(tr("Save live"), monitorTab);
    m_channelSaveLiveCheck->setChecked(true);
    m_pollingSecSpin = new QSpinBox(monitorTab);
    m_pollingSecSpin->setRange(5, 3600);
    m_pollingSecSpin->setValue(60);
    monForm->addRow(tr("Monitor target:"), m_channelIdEdit);
    monForm->addRow(tr("Save to:"), channelOutputRow);
    monForm->addRow(tr("Preset:"), m_channelPresetCombo);
    monForm->addRow(m_channelSaveShortsCheck);
    monForm->addRow(m_channelSaveLiveCheck);
    monForm->addRow(tr("Polling (sec):"), m_pollingSecSpin);

    auto* monitorBulkFilters = new QHBoxLayout();
    m_monitorSaveShortsAllCheck = new QCheckBox(tr("Save shorts (all)"), monitorTab);
    m_monitorSaveShortsAllCheck->setChecked(true);
    m_monitorSaveLiveAllCheck = new QCheckBox(tr("Save live (all)"), monitorTab);
    m_monitorSaveLiveAllCheck->setChecked(true);
    m_applyMonitorFiltersButton = new QPushButton(tr("Apply to all channels"), monitorTab);
    monitorBulkFilters->addWidget(m_monitorSaveShortsAllCheck);
    monitorBulkFilters->addWidget(m_monitorSaveLiveAllCheck);
    monitorBulkFilters->addWidget(m_applyMonitorFiltersButton);
    monitorBulkFilters->addStretch(1);

    auto* monBtns = new QHBoxLayout();
    auto* addChBtn = new QPushButton(tr("Add Channel"), monitorTab);
    auto* removeChBtn = new QPushButton(tr("Remove Selected"), monitorTab);
    m_importSourceChannelIdEdit = new QLineEdit(monitorTab);
    m_importSourceChannelIdEdit->setPlaceholderText(tr("Source channel ID / URL / @handle"));
    m_importSourceChannelIdEdit->setClearButtonEnabled(true);
    m_importSourceChannelIdEdit->setToolTip(
        tr("Channel to import subscriptions FROM. Examples: UC..., https://www.youtube.com/channel/..., @handle"));
    m_importSubscriptionsButton = new QPushButton(tr("Import Subscriptions"), monitorTab);
    m_monitorToggleButton = new QPushButton(tr("Start Monitor"), monitorTab);
    monBtns->addWidget(addChBtn);
    monBtns->addWidget(removeChBtn);
    monBtns->addWidget(new QLabel(tr("Import from:"), monitorTab));
    monBtns->addWidget(m_importSourceChannelIdEdit, 1);
    monBtns->addWidget(m_importSubscriptionsButton);
    monBtns->addWidget(m_monitorToggleButton);
    monBtns->addStretch(1);

    auto* monitorSearchRow = new QHBoxLayout();
    monitorSearchRow->addWidget(new QLabel(tr("Search:"), monitorTab));
    m_channelSearchEdit = new QLineEdit(monitorTab);
    m_channelSearchEdit->setPlaceholderText(tr("Filter by channel name or ID"));
    m_channelSearchEdit->setClearButtonEnabled(true);
    monitorSearchRow->addWidget(m_channelSearchEdit, 1);

    m_channelTable = new QTableWidget(monitorTab);
    m_channelTable->setColumnCount(6);
    m_channelTable->setHorizontalHeaderLabels({
        tr("Channel ID"), tr("Channel Name"), tr("Preset"), tr("Output"), tr("Shorts"), tr("Live")
    });
    m_channelTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_channelTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_channelTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_channelTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    monLayout->addWidget(monBox);
    monLayout->addLayout(monitorBulkFilters);
    monLayout->addLayout(monBtns);
    monLayout->addLayout(monitorSearchRow);
    monLayout->addWidget(m_channelTable, 1);

    auto* settingsLayout = new QVBoxLayout(settingsTab);
    auto* settingsBox = new QGroupBox(tr("Application Settings"), settingsTab);
    auto* settingsForm = new QFormLayout(settingsBox);

    m_ytDlpPathEdit = new QLineEdit("yt-dlp", settingsTab);
    auto* ytDlpBrowseButton = new QPushButton(tr("Browse"), settingsTab);
    auto* ytDlpPathRow = new QHBoxLayout();
    ytDlpPathRow->addWidget(m_ytDlpPathEdit, 1);
    ytDlpPathRow->addWidget(ytDlpBrowseButton);
    settingsForm->addRow(tr("yt-dlp path:"), ytDlpPathRow);

    m_rssHubBaseUrlEdit = new QLineEdit("https://rsshub.app", settingsTab);
    m_rssHubBaseUrlEdit->setPlaceholderText("https://rsshub.app");
    settingsForm->addRow(tr("RSSHub base URL:"), m_rssHubBaseUrlEdit);

    m_apiKeyEdit = new QLineEdit(settingsTab);
    m_apiKeyEdit->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    settingsForm->addRow(tr("YouTube API key (optional):"), m_apiKeyEdit);

    m_languageCombo = new QComboBox(settingsTab);
    m_languageCombo->addItem(tr("English"), "en");
    m_languageCombo->addItem(tr("Japanese"), "ja");
    m_applyLanguageButton = new QPushButton(tr("Apply Language"), settingsTab);
    auto* langRow = new QHBoxLayout();
    langRow->addWidget(m_languageCombo, 1);
    langRow->addWidget(m_applyLanguageButton);
    settingsForm->addRow(tr("Language:"), langRow);

    m_checkUpdateButton = new QPushButton(tr("Check yt-dlp Update"), settingsTab);
    settingsForm->addRow(tr("yt-dlp update:"), m_checkUpdateButton);

    settingsLayout->addWidget(settingsBox);
    settingsLayout->addStretch(1);

    connect(ytDlpBrowseButton, &QPushButton::clicked, this, &MainWindow::browseYtDlpPath);
    connect(browseBtn, &QPushButton::clicked, this, &MainWindow::browseOutputDir);
    connect(channelOutputBrowseBtn, &QPushButton::clicked, this, &MainWindow::browseChannelOutputDir);
    connect(addChBtn, &QPushButton::clicked, this, &MainWindow::addChannel);
    connect(removeChBtn, &QPushButton::clicked, this, &MainWindow::removeSelectedChannel);
    connect(m_importSubscriptionsButton, &QPushButton::clicked, this, &MainWindow::importSubscriptionsFromChannel);
    connect(m_applyMonitorFiltersButton, &QPushButton::clicked, this, &MainWindow::applyMonitorFiltersToAllChannels);
    connect(cookiesBrowseBtn, &QPushButton::clicked, this, &MainWindow::browseCookiesFile);
    connect(archiveBrowseBtn, &QPushButton::clicked, this, &MainWindow::browseDownloadArchiveFile);
    connect(outputTemplateBuilderButton, &QPushButton::clicked, this, &MainWindow::openOutputTemplateBuilder);
    connect(m_savePresetButton, &QPushButton::clicked, this, &MainWindow::saveDownloadPreset);
    connect(m_applyPresetButton, &QPushButton::clicked, this, &MainWindow::applySelectedPreset);
    connect(m_deletePresetButton, &QPushButton::clicked, this, &MainWindow::deleteSelectedPreset);
    connect(m_exportPresetButton, &QPushButton::clicked, this, &MainWindow::exportSelectedPreset);
    connect(m_importPresetButton, &QPushButton::clicked, this, &MainWindow::importPresetFromFile);

    statusBar()->showMessage(tr("Ready"));
}

void MainWindow::setupConnections() {
    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::addTask);
    connect(m_urlEdit, &QLineEdit::returnPressed, this, &MainWindow::addTask);
    connect(m_stopSelectedButton, &QPushButton::clicked, this, &MainWindow::stopSelectedTask);
    connect(m_stopAllButton, &QPushButton::clicked, this, &MainWindow::stopAllTasks);
    connect(m_parallelSpin, qOverload<int>(&QSpinBox::valueChanged), [this](int value) {
        m_taskManager.setMaxParallel(value);
        saveSettings();
    });
    connect(m_monitorToggleButton, &QPushButton::clicked, this, &MainWindow::toggleMonitor);
    connect(m_channelTable, &QTableWidget::itemChanged, this, &MainWindow::onChannelTableItemChanged);
    connect(m_channelSearchEdit, &QLineEdit::textChanged, this, &MainWindow::applyChannelTableFilter);
    connect(m_channelPresetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        saveSettings();
    });
    connect(m_languageCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::onLanguageChanged);
    connect(m_applyLanguageButton, &QPushButton::clicked, this, &MainWindow::applyLanguage);
    connect(m_checkUpdateButton, &QPushButton::clicked, this, &MainWindow::checkYtDlpUpdate);
    connect(m_addCatalogArgButton, &QPushButton::clicked, this, &MainWindow::addCatalogArg);
    connect(m_removeCatalogArgButton, &QPushButton::clicked, this, &MainWindow::removeSelectedCatalogArg);
    connect(m_importArgsButton, &QPushButton::clicked, this, &MainWindow::importArgsToGui);
    connect(m_presetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        const bool has = (m_presetCombo->currentIndex() >= 0);
        m_applyPresetButton->setEnabled(has);
        m_deletePresetButton->setEnabled(has);
        m_exportPresetButton->setEnabled(has);
        QSettings s("Qtdlp", "Qtdlp");
        s.setValue("dl/selectedPreset", has ? m_presetCombo->currentText() : QString());
        if (has) {
            applySelectedPreset();
        }
    });

    connect(m_urlEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_ytDlpPathEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_outputDirEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_rssHubBaseUrlEdit, &QLineEdit::textChanged, this, [this](const QString&) { saveSettings(); });
    connect(m_channelOutputDirEdit, &QLineEdit::textChanged, this, [this](const QString&) { saveSettings(); });
    connect(m_formatCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_formatCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_formatCombo, &QComboBox::currentTextChanged, this, [this](const QString&) { saveSettings(); });
    if (m_formatCombo->lineEdit()) {
        connect(m_formatCombo->lineEdit(), &QLineEdit::editingFinished, this, &MainWindow::saveSettings);
    }
    connect(m_writeThumbnailCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_embedMetadataCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_writeSubsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_writeAutoSubsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_embedSubsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_noPlaylistCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_ignoreErrorsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_noWarningsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_preferFreeFormatsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_noCheckCertificatesCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_geoBypassCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_liveFromStartCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_writeInfoJsonCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_forceOverwriteCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_noMtimeCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_embedThumbnailCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_xattrsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_embedChaptersCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_subLangCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_subLangCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_subFormatCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_subFormatCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_convertSubsCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_convertSubsCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_audioFormatCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_audioFormatCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_audioQualityCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_audioQualityCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_remuxVideoCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_remuxVideoCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_recodeVideoCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_recodeVideoCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_convertThumbnailsCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_convertThumbnailsCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_sponsorBlockCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_sponsorBlockCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_rateLimitCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_rateLimitCombo, &QComboBox::currentTextChanged, this, &MainWindow::updateArgsPreview);
    connect(m_retriesSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_fragmentRetriesSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_playlistStartSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_playlistEndSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_maxDownloadsSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_concurrentFragmentsSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_socketTimeoutSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateArgsPreview);
    connect(m_retryOnRateLimitCheck, &QCheckBox::toggled, this, &MainWindow::saveSettings);
    connect(m_retryOnRateLimitDelaySpin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::saveSettings);
    connect(m_proxyEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_cookiesFileEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_cookiesFromBrowserCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::updateArgsPreview);
    connect(m_cookiesFromBrowserProfileEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_sleepRequestsEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_sleepIntervalEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_maxSleepIntervalEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_skipUnavailableFragmentsCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_abortOnUnavailableFragmentCheck, &QCheckBox::toggled, this, &MainWindow::updateArgsPreview);
    connect(m_userAgentEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_matchTitleEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_removeChaptersEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_outputTemplateEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_downloadArchiveEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_playlistItemsEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_formatSortEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);
    connect(m_catalogValueEdit, &QLineEdit::textChanged, this, &MainWindow::updateArgsPreview);

    connect(&m_taskManager, &TaskManager::taskQueued, this, &MainWindow::onTaskQueued);
    connect(&m_taskManager, &TaskManager::taskStarted, this, &MainWindow::onTaskStarted);
    connect(&m_taskManager, &TaskManager::taskOutput, this, &MainWindow::onTaskOutput);
    connect(&m_taskManager, &TaskManager::taskFinished, this, &MainWindow::onTaskFinished);
    connect(&m_taskManager, &TaskManager::runningCountChanged, this, &MainWindow::onRunningCountChanged);

    connect(&m_monitor, &ChannelMonitor::logLine, this, &MainWindow::appendLog);
    connect(&m_monitor, &ChannelMonitor::newVideoDetected, this, &MainWindow::onNewVideoDetected);
}

void MainWindow::applyStyle() {
    qApp->setStyleSheet(
        "QWidget { background:#0e1118; color:#e6e8ec; font-family:'Segoe UI'; font-size:13px; }"
        "QGroupBox { border:1px solid #2b3240; border-radius:10px; margin-top:10px; padding:8px; }"
        "QGroupBox::title { subcontrol-origin: margin; left:10px; padding:0 4px; color:#8cb4ff; }"
        "QLineEdit,QPlainTextEdit,QComboBox,QSpinBox,QTableWidget {"
        " background:#151b24; border:1px solid #2b3240; border-radius:8px; padding:6px; }"
        "QPushButton { background:#1f6feb; border:none; border-radius:8px; padding:8px 14px; color:white; }"
        "QPushButton:hover { background:#2f7cf6; }"
        "QPushButton:pressed { background:#175ec7; }"
        "QHeaderView::section { background:#161d27; color:#b7c4da; border:none; padding:8px; }"
        "QTabWidget::pane { border:1px solid #2b3240; border-radius:10px; top:-1px; }"
        "QTabBar::tab { background:#151b24; padding:8px 14px; margin-right:4px; border-top-left-radius:6px; border-top-right-radius:6px; }"
        "QTabBar::tab:selected { background:#1f2633; color:#8cb4ff; }"
    );
}

void MainWindow::loadSettings() {
    m_loadingSettings = true;
    QSettings s("Qtdlp", "Qtdlp");
    m_ytDlpPathEdit->setText(s.value("ytDlpPath", "yt-dlp").toString());
    m_outputDirEdit->setText(s.value("outputDir", QDir::homePath() + "/Downloads").toString());
    m_formatCombo->setCurrentText(normalizedFormatText(s.value("dl/format", kDefaultVideoFormat).toString()));
    m_parallelSpin->setValue(s.value("maxParallel", 3).toInt());
    m_rssHubBaseUrlEdit->setText(s.value("monitor/rssHubBaseUrl", "https://rsshub.app").toString());
    m_apiKeyEdit->setText(s.value("apiKey").toString());
    m_pollingSecSpin->setValue(s.value("pollingSec", 60).toInt());
    m_channelOutputDirEdit->setText(s.value("monitor/outputDir", QDir::homePath() + "/Downloads").toString());
    const QString lang = s.value("lang", "en").toString();
    m_languageCombo->setCurrentIndex(lang == "ja" ? 1 : 0);
    m_writeThumbnailCheck->setChecked(s.value("dl/writeThumbnail", false).toBool());
    m_embedMetadataCheck->setChecked(s.value("dl/embedMetadata", false).toBool());
    m_writeSubsCheck->setChecked(s.value("dl/writeSubs", false).toBool());
    m_writeAutoSubsCheck->setChecked(s.value("dl/writeAutoSubs", false).toBool());
    m_embedSubsCheck->setChecked(s.value("dl/embedSubs", false).toBool());
    m_noPlaylistCheck->setChecked(s.value("dl/noPlaylist", false).toBool());
    m_ignoreErrorsCheck->setChecked(s.value("dl/ignoreErrors", false).toBool());
    m_noWarningsCheck->setChecked(s.value("dl/noWarnings", false).toBool());
    m_preferFreeFormatsCheck->setChecked(s.value("dl/preferFreeFormats", false).toBool());
    m_noCheckCertificatesCheck->setChecked(s.value("dl/noCheckCertificates", false).toBool());
    m_geoBypassCheck->setChecked(s.value("dl/geoBypass", false).toBool());
    m_liveFromStartCheck->setChecked(s.value("dl/liveFromStart", false).toBool());
    m_writeInfoJsonCheck->setChecked(s.value("dl/writeInfoJson", false).toBool());
    m_forceOverwriteCheck->setChecked(s.value("dl/forceOverwrite", false).toBool());
    m_noMtimeCheck->setChecked(s.value("dl/noMtime", false).toBool());
    m_embedThumbnailCheck->setChecked(s.value("dl/embedThumbnail", false).toBool());
    m_xattrsCheck->setChecked(s.value("dl/xattrs", false).toBool());
    m_embedChaptersCheck->setChecked(s.value("dl/embedChapters", false).toBool());
    m_subLangCombo->setCurrentText(s.value("dl/subLang", "all").toString());
    m_subFormatCombo->setCurrentText(s.value("dl/subFormat", "default").toString());
    m_convertSubsCombo->setCurrentText(s.value("dl/convertSubs", "none").toString());
    m_audioFormatCombo->setCurrentText(s.value("dl/audioFormat", "none").toString());
    m_audioQualityCombo->setCurrentText(s.value("dl/audioQuality", "default").toString());
    m_remuxVideoCombo->setCurrentText(s.value("dl/remuxVideo", "none").toString());
    m_recodeVideoCombo->setCurrentText(s.value("dl/recodeVideo", "none").toString());
    m_convertThumbnailsCombo->setCurrentText(s.value("dl/convertThumbnails", "none").toString());
    m_sponsorBlockCombo->setCurrentText(s.value("dl/sponsorBlock", "none").toString());
    m_rateLimitCombo->setCurrentText(s.value("dl/rateLimit", "none").toString());
    m_retriesSpin->setValue(s.value("dl/retries", -1).toInt());
    m_fragmentRetriesSpin->setValue(s.value("dl/fragmentRetries", -1).toInt());
    m_concurrentFragmentsSpin->setValue(s.value("dl/concurrentFragments", 1).toInt());
    m_socketTimeoutSpin->setValue(s.value("dl/socketTimeout", 0).toInt());
    m_retryOnRateLimitCheck->setChecked(s.value("dl/retryOnRateLimit", false).toBool());
    m_retryOnRateLimitDelaySpin->setValue(s.value("dl/retryOnRateLimitDelaySec", 300).toInt());
    m_proxyEdit->setText(s.value("dl/proxy").toString());
    m_cookiesFileEdit->setText(s.value("dl/cookiesFile").toString());
    m_cookiesFromBrowserCombo->setCurrentText(s.value("dl/cookiesFromBrowser", "none").toString());
    m_cookiesFromBrowserProfileEdit->setText(s.value("dl/cookiesFromBrowserProfile").toString());
    m_sleepRequestsEdit->setText(s.value("dl/sleepRequests").toString());
    m_sleepIntervalEdit->setText(s.value("dl/sleepInterval").toString());
    m_maxSleepIntervalEdit->setText(s.value("dl/maxSleepInterval").toString());
    m_skipUnavailableFragmentsCheck->setChecked(s.value("dl/skipUnavailableFragments", false).toBool());
    m_abortOnUnavailableFragmentCheck->setChecked(s.value("dl/abortOnUnavailableFragment", false).toBool());
    m_userAgentEdit->setText(s.value("dl/userAgent").toString());
    m_matchTitleEdit->setText(s.value("dl/matchTitle").toString());
    m_removeChaptersEdit->setText(s.value("dl/removeChapters").toString());
    m_outputTemplateEdit->setText(s.value("dl/outputTemplate").toString());
    m_downloadArchiveEdit->setText(s.value("dl/downloadArchive").toString());
    m_playlistStartSpin->setValue(s.value("dl/playlistStart", 0).toInt());
    m_playlistEndSpin->setValue(s.value("dl/playlistEnd", 0).toInt());
    m_playlistItemsEdit->setText(s.value("dl/playlistItems").toString());
    m_maxDownloadsSpin->setValue(s.value("dl/maxDownloads", 0).toInt());
    m_formatSortEdit->setText(s.value("dl/formatSort").toString());

    const QByteArray channelRaw = s.value("channels").toByteArray();
    const QJsonDocument channelDoc = QJsonDocument::fromJson(channelRaw);
    m_updatingChannelTable = true;
    bool allShorts = true;
    bool allLive = true;
    QStringList channelIdsForNameResolve;
    for (const QJsonValue& value : channelDoc.array()) {
        const QJsonObject o = value.toObject();
        ChannelSubscription sub;
        sub.channelId = o.value("channelId").toString();
        sub.channelName = o.value("channelName").toString();
        sub.outputPath = o.value("outputPath").toString();
        sub.presetName = o.value("preset").toString();
        sub.format = normalizedFormatText(o.value("format").toString());
        sub.saveShorts = o.value("saveShorts").toBool(true);
        sub.saveLive = o.value("saveLive").toBool(true);
        const QJsonArray args = o.value("extraArgs").toArray();
        for (const QJsonValue& a : args) {
            sub.extraArgs << a.toString();
        }
        if (sub.channelId.isEmpty()) {
            continue;
        }
        const bool needsNameResolve = sub.channelName.trimmed().isEmpty() || sub.channelName.trimmed() == sub.channelId;
        if (needsNameResolve) {
            sub.channelName = sub.channelId;
            channelIdsForNameResolve << sub.channelId;
        }
        allShorts = allShorts && sub.saveShorts;
        allLive = allLive && sub.saveLive;
        m_channelsById.insert(sub.channelId, sub);
        m_monitor.addChannel(sub);
        const int row = m_channelTable->rowCount();
        m_channelTable->insertRow(row);
        m_channelTable->setItem(row, 0, new QTableWidgetItem(sub.channelId));
        m_channelTable->setItem(row, 1, new QTableWidgetItem(sub.channelName));
        m_channelTable->setItem(row, 2, new QTableWidgetItem(sub.presetName));
        m_channelTable->setItem(row, 3, new QTableWidgetItem(sub.outputPath));
        auto* shortsItem = new QTableWidgetItem();
        shortsItem->setFlags(shortsItem->flags() | Qt::ItemIsUserCheckable);
        shortsItem->setCheckState(sub.saveShorts ? Qt::Checked : Qt::Unchecked);
        m_channelTable->setItem(row, 4, shortsItem);
        auto* liveItem = new QTableWidgetItem();
        liveItem->setFlags(liveItem->flags() | Qt::ItemIsUserCheckable);
        liveItem->setCheckState(sub.saveLive ? Qt::Checked : Qt::Unchecked);
        m_channelTable->setItem(row, 5, liveItem);
    }
    bool channelNamesUpdated = false;
    if (!channelIdsForNameResolve.isEmpty()) {
        const QHash<QString, QString> names = fetchChannelNamesByIds(channelIdsForNameResolve);
        if (!names.isEmpty()) {
            for (auto it = m_channelsById.begin(); it != m_channelsById.end(); ++it) {
                const QString resolved = names.value(it.key()).trimmed();
                if (!resolved.isEmpty() && it->channelName != resolved) {
                    it->channelName = resolved;
                    channelNamesUpdated = true;
                }
            }
            for (int row = 0; row < m_channelTable->rowCount(); ++row) {
                const QString channelId = m_channelTable->item(row, 0) ? m_channelTable->item(row, 0)->text().trimmed() : QString();
                const QString resolved = names.value(channelId).trimmed();
                if (!resolved.isEmpty() && m_channelTable->item(row, 1)) {
                    m_channelTable->item(row, 1)->setText(resolved);
                }
            }
        }
    }
    m_updatingChannelTable = false;
    if (!channelDoc.array().isEmpty()) {
        m_monitorSaveShortsAllCheck->setChecked(allShorts);
        m_monitorSaveLiveAllCheck->setChecked(allLive);
        m_channelSaveShortsCheck->setChecked(allShorts);
        m_channelSaveLiveCheck->setChecked(allLive);
    }

    const QByteArray catalogRaw = s.value("dl/catalogArgs").toByteArray();
    const QJsonDocument catalogDoc = QJsonDocument::fromJson(catalogRaw);
    for (const QJsonValue& value : catalogDoc.array()) {
        const QJsonObject obj = value.toObject();
        const QString arg = obj.value("arg").toString();
        const QString val = obj.value("value").toString();
        if (arg.isEmpty()) {
            continue;
        }
        if ((arg == "--cookies" || arg == "--cookiefile") && m_cookiesFileEdit->text().trimmed().isEmpty()) {
            m_cookiesFileEdit->setText(val);
            continue;
        }
        if (arg == "--cookies-from-browser" && m_cookiesFromBrowserCombo->currentText() == "none") {
            const QStringList parts = val.split(':');
            if (!parts.isEmpty() && !parts.first().isEmpty()) {
                m_cookiesFromBrowserCombo->setCurrentText(parts.first());
            }
            if (parts.size() > 1) {
                m_cookiesFromBrowserProfileEdit->setText(parts.mid(1).join(":"));
            }
            continue;
        }
        if (arg == "--download-archive" && m_downloadArchiveEdit->text().trimmed().isEmpty()) {
            m_downloadArchiveEdit->setText(val);
            continue;
        }
        const int row = m_catalogArgsTable->rowCount();
        m_catalogArgsTable->insertRow(row);
        m_catalogArgsTable->setItem(row, 0, new QTableWidgetItem(arg));
        m_catalogArgsTable->setItem(row, 1, new QTableWidgetItem(val));
    }

    m_taskManager.setYtDlpPath(m_ytDlpPathEdit->text());
    m_taskManager.setMaxParallel(m_parallelSpin->value());
    reloadPresetList();
    const QString selectedMonitorPresetName = s.value("monitor/selectedPreset").toString().trimmed();
    if (!selectedMonitorPresetName.isEmpty() && m_channelPresetCombo) {
        const int idx = m_channelPresetCombo->findText(selectedMonitorPresetName);
        if (idx >= 0) {
            m_channelPresetCombo->setCurrentIndex(idx);
        }
    }
    const QString selectedPresetName = s.value("dl/selectedPreset").toString().trimmed();
    if (!selectedPresetName.isEmpty()) {
        const QJsonObject preset = findDownloadPreset(selectedPresetName);
        if (!preset.isEmpty()) {
            applyDownloadPreset(preset);
        }
    }
    updateArgsPreview();
    applyChannelTableFilter();
    m_loadingSettings = false;
    if (channelNamesUpdated) {
        saveSettings();
    }
}

void MainWindow::saveSettings() {
    if (m_loadingSettings) {
        return;
    }
    QSettings s("Qtdlp", "Qtdlp");
    s.setValue("ytDlpPath", m_ytDlpPathEdit->text().trimmed());
    s.setValue("outputDir", m_outputDirEdit->text().trimmed());
    s.setValue("dl/format", selectedFormatText());
    s.setValue("maxParallel", m_parallelSpin->value());
    s.setValue("monitor/rssHubBaseUrl", m_rssHubBaseUrlEdit->text().trimmed());
    s.setValue("apiKey", m_apiKeyEdit->text().trimmed());
    s.setValue("pollingSec", m_pollingSecSpin->value());
    s.setValue("monitor/outputDir", m_channelOutputDirEdit->text().trimmed());
    s.setValue("monitor/selectedPreset", m_channelPresetCombo ? m_channelPresetCombo->currentText().trimmed() : QString());
    s.setValue("lang", m_languageCombo->currentData().toString());
    s.setValue("dl/writeThumbnail", m_writeThumbnailCheck->isChecked());
    s.setValue("dl/embedMetadata", m_embedMetadataCheck->isChecked());
    s.setValue("dl/writeSubs", m_writeSubsCheck->isChecked());
    s.setValue("dl/writeAutoSubs", m_writeAutoSubsCheck->isChecked());
    s.setValue("dl/embedSubs", m_embedSubsCheck->isChecked());
    s.setValue("dl/noPlaylist", m_noPlaylistCheck->isChecked());
    s.setValue("dl/ignoreErrors", m_ignoreErrorsCheck->isChecked());
    s.setValue("dl/noWarnings", m_noWarningsCheck->isChecked());
    s.setValue("dl/preferFreeFormats", m_preferFreeFormatsCheck->isChecked());
    s.setValue("dl/noCheckCertificates", m_noCheckCertificatesCheck->isChecked());
    s.setValue("dl/geoBypass", m_geoBypassCheck->isChecked());
    s.setValue("dl/liveFromStart", m_liveFromStartCheck->isChecked());
    s.setValue("dl/writeInfoJson", m_writeInfoJsonCheck->isChecked());
    s.setValue("dl/forceOverwrite", m_forceOverwriteCheck->isChecked());
    s.setValue("dl/noMtime", m_noMtimeCheck->isChecked());
    s.setValue("dl/embedThumbnail", m_embedThumbnailCheck->isChecked());
    s.setValue("dl/xattrs", m_xattrsCheck->isChecked());
    s.setValue("dl/embedChapters", m_embedChaptersCheck->isChecked());
    s.setValue("dl/subLang", m_subLangCombo->currentText().trimmed());
    s.setValue("dl/subFormat", m_subFormatCombo->currentText());
    s.setValue("dl/convertSubs", m_convertSubsCombo->currentText());
    s.setValue("dl/audioFormat", m_audioFormatCombo->currentText());
    s.setValue("dl/audioQuality", m_audioQualityCombo->currentText());
    s.setValue("dl/remuxVideo", m_remuxVideoCombo->currentText());
    s.setValue("dl/recodeVideo", m_recodeVideoCombo->currentText());
    s.setValue("dl/convertThumbnails", m_convertThumbnailsCombo->currentText());
    s.setValue("dl/sponsorBlock", m_sponsorBlockCombo->currentText());
    s.setValue("dl/rateLimit", m_rateLimitCombo->currentText());
    s.setValue("dl/retries", m_retriesSpin->value());
    s.setValue("dl/fragmentRetries", m_fragmentRetriesSpin->value());
    s.setValue("dl/concurrentFragments", m_concurrentFragmentsSpin->value());
    s.setValue("dl/socketTimeout", m_socketTimeoutSpin->value());
    s.setValue("dl/retryOnRateLimit", m_retryOnRateLimitCheck->isChecked());
    s.setValue("dl/retryOnRateLimitDelaySec", m_retryOnRateLimitDelaySpin->value());
    s.setValue("dl/proxy", m_proxyEdit->text().trimmed());
    s.setValue("dl/cookiesFile", m_cookiesFileEdit->text().trimmed());
    s.setValue("dl/cookiesFromBrowser", m_cookiesFromBrowserCombo->currentText());
    s.setValue("dl/cookiesFromBrowserProfile", m_cookiesFromBrowserProfileEdit->text().trimmed());
    s.setValue("dl/sleepRequests", m_sleepRequestsEdit->text().trimmed());
    s.setValue("dl/sleepInterval", m_sleepIntervalEdit->text().trimmed());
    s.setValue("dl/maxSleepInterval", m_maxSleepIntervalEdit->text().trimmed());
    s.setValue("dl/skipUnavailableFragments", m_skipUnavailableFragmentsCheck->isChecked());
    s.setValue("dl/abortOnUnavailableFragment", m_abortOnUnavailableFragmentCheck->isChecked());
    s.setValue("dl/userAgent", m_userAgentEdit->text().trimmed());
    s.setValue("dl/matchTitle", m_matchTitleEdit->text().trimmed());
    s.setValue("dl/removeChapters", m_removeChaptersEdit->text().trimmed());
    s.setValue("dl/outputTemplate", m_outputTemplateEdit->text().trimmed());
    s.setValue("dl/downloadArchive", m_downloadArchiveEdit->text().trimmed());
    s.setValue("dl/playlistStart", m_playlistStartSpin->value());
    s.setValue("dl/playlistEnd", m_playlistEndSpin->value());
    s.setValue("dl/playlistItems", m_playlistItemsEdit->text().trimmed());
    s.setValue("dl/maxDownloads", m_maxDownloadsSpin->value());
    s.setValue("dl/formatSort", m_formatSortEdit->text().trimmed());

    QJsonArray channelArr;
    for (const ChannelSubscription& sub : m_channelsById) {
        QJsonObject o;
        o.insert("channelId", sub.channelId);
        o.insert("channelName", sub.channelName);
        o.insert("outputPath", sub.outputPath);
        o.insert("preset", sub.presetName);
        o.insert("format", sub.format);
        o.insert("saveShorts", sub.saveShorts);
        o.insert("saveLive", sub.saveLive);
        QJsonArray args;
        for (const QString& a : sub.extraArgs) {
            args.append(a);
        }
        o.insert("extraArgs", args);
        channelArr.append(o);
    }
    s.setValue("channels", QJsonDocument(channelArr).toJson(QJsonDocument::Compact));

    QJsonArray catalogArr;
    for (int row = 0; row < m_catalogArgsTable->rowCount(); ++row) {
        const auto* argItem = m_catalogArgsTable->item(row, 0);
        const auto* valItem = m_catalogArgsTable->item(row, 1);
        if (!argItem) {
            continue;
        }
        QJsonObject obj;
        obj.insert("arg", argItem->text());
        obj.insert("value", valItem ? valItem->text() : QString());
        catalogArr.append(obj);
    }
    s.setValue("dl/catalogArgs", QJsonDocument(catalogArr).toJson(QJsonDocument::Compact));
    s.sync();
}

void MainWindow::reloadPresetList() {
    QSettings s("Qtdlp", "Qtdlp");
    const QByteArray raw = s.value("dl/presets").toByteArray();
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    const QJsonObject presets = doc.isObject() ? doc.object() : QJsonObject();

    const QSignalBlocker blocker(m_presetCombo);
    m_presetCombo->clear();
    QStringList names = presets.keys();
    names.sort(Qt::CaseInsensitive);
    m_presetCombo->addItems(names);

    const QString selected = s.value("dl/selectedPreset").toString();
    if (!selected.isEmpty()) {
        const int idx = m_presetCombo->findText(selected);
        if (idx >= 0) {
            m_presetCombo->setCurrentIndex(idx);
        }
    }
    const bool has = (m_presetCombo->currentIndex() >= 0);
    m_applyPresetButton->setEnabled(has);
    m_deletePresetButton->setEnabled(has);
    m_exportPresetButton->setEnabled(has);

    if (m_channelPresetCombo) {
        const QString previous = m_channelPresetCombo->currentText();
        const QSignalBlocker blocker2(m_channelPresetCombo);
        m_channelPresetCombo->clear();
        m_channelPresetCombo->addItems(names);
        if (!previous.isEmpty()) {
            const int idx = m_channelPresetCombo->findText(previous);
            if (idx >= 0) {
                m_channelPresetCombo->setCurrentIndex(idx);
            }
        }
        if (m_channelPresetCombo->currentIndex() < 0 && !selected.isEmpty()) {
            const int idx = m_channelPresetCombo->findText(selected);
            if (idx >= 0) {
                m_channelPresetCombo->setCurrentIndex(idx);
            }
        }
        if (m_channelPresetCombo->currentIndex() < 0 && m_channelPresetCombo->count() > 0) {
            m_channelPresetCombo->setCurrentIndex(0);
        }
    }
}

QJsonObject MainWindow::buildDownloadPreset() const {
    QJsonObject o;
    o.insert("format", normalizedFormatText(selectedFormatText()));
    o.insert("writeThumbnail", m_writeThumbnailCheck->isChecked());
    o.insert("embedMetadata", m_embedMetadataCheck->isChecked());
    o.insert("writeSubs", m_writeSubsCheck->isChecked());
    o.insert("writeAutoSubs", m_writeAutoSubsCheck->isChecked());
    o.insert("embedSubs", m_embedSubsCheck->isChecked());
    o.insert("noPlaylist", m_noPlaylistCheck->isChecked());
    o.insert("ignoreErrors", m_ignoreErrorsCheck->isChecked());
    o.insert("noWarnings", m_noWarningsCheck->isChecked());
    o.insert("preferFreeFormats", m_preferFreeFormatsCheck->isChecked());
    o.insert("noCheckCertificates", m_noCheckCertificatesCheck->isChecked());
    o.insert("geoBypass", m_geoBypassCheck->isChecked());
    o.insert("liveFromStart", m_liveFromStartCheck->isChecked());
    o.insert("writeInfoJson", m_writeInfoJsonCheck->isChecked());
    o.insert("forceOverwrite", m_forceOverwriteCheck->isChecked());
    o.insert("noMtime", m_noMtimeCheck->isChecked());
    o.insert("embedThumbnail", m_embedThumbnailCheck->isChecked());
    o.insert("xattrs", m_xattrsCheck->isChecked());
    o.insert("embedChapters", m_embedChaptersCheck->isChecked());
    o.insert("subLang", m_subLangCombo->currentText());
    o.insert("subFormat", m_subFormatCombo->currentText());
    o.insert("convertSubs", m_convertSubsCombo->currentText());
    o.insert("audioFormat", m_audioFormatCombo->currentText());
    o.insert("audioQuality", m_audioQualityCombo->currentText());
    o.insert("remuxVideo", m_remuxVideoCombo->currentText());
    o.insert("recodeVideo", m_recodeVideoCombo->currentText());
    o.insert("convertThumbnails", m_convertThumbnailsCombo->currentText());
    o.insert("sponsorBlock", m_sponsorBlockCombo->currentText());
    o.insert("rateLimit", m_rateLimitCombo->currentText());
    o.insert("retries", m_retriesSpin->value());
    o.insert("fragmentRetries", m_fragmentRetriesSpin->value());
    o.insert("concurrentFragments", m_concurrentFragmentsSpin->value());
    o.insert("socketTimeout", m_socketTimeoutSpin->value());
    o.insert("retryOnRateLimit", m_retryOnRateLimitCheck->isChecked());
    o.insert("retryOnRateLimitDelaySec", m_retryOnRateLimitDelaySpin->value());
    o.insert("proxy", m_proxyEdit->text().trimmed());
    o.insert("cookiesFile", m_cookiesFileEdit->text().trimmed());
    o.insert("cookiesFromBrowser", m_cookiesFromBrowserCombo->currentText());
    o.insert("cookiesFromBrowserProfile", m_cookiesFromBrowserProfileEdit->text().trimmed());
    o.insert("sleepRequests", m_sleepRequestsEdit->text().trimmed());
    o.insert("sleepInterval", m_sleepIntervalEdit->text().trimmed());
    o.insert("maxSleepInterval", m_maxSleepIntervalEdit->text().trimmed());
    o.insert("skipUnavailableFragments", m_skipUnavailableFragmentsCheck->isChecked());
    o.insert("abortOnUnavailableFragment", m_abortOnUnavailableFragmentCheck->isChecked());
    o.insert("userAgent", m_userAgentEdit->text().trimmed());
    o.insert("matchTitle", m_matchTitleEdit->text().trimmed());
    o.insert("removeChapters", m_removeChaptersEdit->text().trimmed());
    o.insert("outputTemplate", m_outputTemplateEdit->text().trimmed());
    o.insert("downloadArchive", m_downloadArchiveEdit->text().trimmed());
    o.insert("playlistStart", m_playlistStartSpin->value());
    o.insert("playlistEnd", m_playlistEndSpin->value());
    o.insert("playlistItems", m_playlistItemsEdit->text().trimmed());
    o.insert("maxDownloads", m_maxDownloadsSpin->value());
    o.insert("formatSort", m_formatSortEdit->text().trimmed());

    QJsonArray catalogArr;
    for (int row = 0; row < m_catalogArgsTable->rowCount(); ++row) {
        const auto* argItem = m_catalogArgsTable->item(row, 0);
        const auto* valItem = m_catalogArgsTable->item(row, 1);
        if (!argItem) {
            continue;
        }
        QJsonObject item;
        item.insert("arg", argItem->text());
        item.insert("value", valItem ? valItem->text() : QString());
        catalogArr.append(item);
    }
    o.insert("catalogArgs", catalogArr);
    return o;
}

void MainWindow::applyDownloadPreset(const QJsonObject& p) {
    auto str = [&p](const char* k, const QString& def = QString()) {
        return p.value(k).toString(def);
    };
    auto b = [&p](const char* k, bool def = false) {
        return p.value(k).isUndefined() ? def : p.value(k).toBool(def);
    };
    auto i = [&p](const char* k, int def = 0) {
        return p.value(k).isUndefined() ? def : p.value(k).toInt(def);
    };

    m_formatCombo->setCurrentText(normalizedFormatText(str("format", kDefaultVideoFormat)));
    m_writeThumbnailCheck->setChecked(b("writeThumbnail"));
    m_embedMetadataCheck->setChecked(b("embedMetadata"));
    m_writeSubsCheck->setChecked(b("writeSubs"));
    m_writeAutoSubsCheck->setChecked(b("writeAutoSubs"));
    m_embedSubsCheck->setChecked(b("embedSubs"));
    m_noPlaylistCheck->setChecked(b("noPlaylist"));
    m_ignoreErrorsCheck->setChecked(b("ignoreErrors"));
    m_noWarningsCheck->setChecked(b("noWarnings"));
    m_preferFreeFormatsCheck->setChecked(b("preferFreeFormats"));
    m_noCheckCertificatesCheck->setChecked(b("noCheckCertificates"));
    m_geoBypassCheck->setChecked(b("geoBypass"));
    m_liveFromStartCheck->setChecked(b("liveFromStart"));
    m_writeInfoJsonCheck->setChecked(b("writeInfoJson"));
    m_forceOverwriteCheck->setChecked(b("forceOverwrite"));
    m_noMtimeCheck->setChecked(b("noMtime"));
    m_embedThumbnailCheck->setChecked(b("embedThumbnail"));
    m_xattrsCheck->setChecked(b("xattrs"));
    m_embedChaptersCheck->setChecked(b("embedChapters"));
    m_subLangCombo->setCurrentText(str("subLang", "all"));
    m_subFormatCombo->setCurrentText(str("subFormat", "default"));
    m_convertSubsCombo->setCurrentText(str("convertSubs", "none"));
    m_audioFormatCombo->setCurrentText(str("audioFormat", "none"));
    m_audioQualityCombo->setCurrentText(str("audioQuality", "default"));
    m_remuxVideoCombo->setCurrentText(str("remuxVideo", "none"));
    m_recodeVideoCombo->setCurrentText(str("recodeVideo", "none"));
    m_convertThumbnailsCombo->setCurrentText(str("convertThumbnails", "none"));
    m_sponsorBlockCombo->setCurrentText(str("sponsorBlock", "none"));
    m_rateLimitCombo->setCurrentText(str("rateLimit", "none"));
    m_retriesSpin->setValue(i("retries", -1));
    m_fragmentRetriesSpin->setValue(i("fragmentRetries", -1));
    m_concurrentFragmentsSpin->setValue(i("concurrentFragments", 1));
    m_socketTimeoutSpin->setValue(i("socketTimeout", 0));
    m_retryOnRateLimitCheck->setChecked(b("retryOnRateLimit"));
    m_retryOnRateLimitDelaySpin->setValue(i("retryOnRateLimitDelaySec", 300));
    m_proxyEdit->setText(str("proxy"));
    m_cookiesFileEdit->setText(str("cookiesFile"));
    m_cookiesFromBrowserCombo->setCurrentText(str("cookiesFromBrowser", "none"));
    m_cookiesFromBrowserProfileEdit->setText(str("cookiesFromBrowserProfile"));
    m_sleepRequestsEdit->setText(str("sleepRequests"));
    m_sleepIntervalEdit->setText(str("sleepInterval"));
    m_maxSleepIntervalEdit->setText(str("maxSleepInterval"));
    m_skipUnavailableFragmentsCheck->setChecked(b("skipUnavailableFragments"));
    m_abortOnUnavailableFragmentCheck->setChecked(b("abortOnUnavailableFragment"));
    m_userAgentEdit->setText(str("userAgent"));
    m_matchTitleEdit->setText(str("matchTitle"));
    m_removeChaptersEdit->setText(str("removeChapters"));
    m_outputTemplateEdit->setText(str("outputTemplate"));
    m_downloadArchiveEdit->setText(str("downloadArchive"));
    m_playlistStartSpin->setValue(i("playlistStart", 0));
    m_playlistEndSpin->setValue(i("playlistEnd", 0));
    m_playlistItemsEdit->setText(str("playlistItems"));
    m_maxDownloadsSpin->setValue(i("maxDownloads", 0));
    m_formatSortEdit->setText(str("formatSort"));

    const QSignalBlocker blocker(m_catalogArgsTable);
    m_catalogArgsTable->setRowCount(0);
    for (const QJsonValue& v : p.value("catalogArgs").toArray()) {
        const QJsonObject obj = v.toObject();
        const QString arg = obj.value("arg").toString();
        if (arg.isEmpty()) {
            continue;
        }
        const int row = m_catalogArgsTable->rowCount();
        m_catalogArgsTable->insertRow(row);
        m_catalogArgsTable->setItem(row, 0, new QTableWidgetItem(arg));
        m_catalogArgsTable->setItem(row, 1, new QTableWidgetItem(obj.value("value").toString()));
    }
    updateArgsPreview();
}

QJsonObject MainWindow::findDownloadPreset(const QString& presetName) const {
    if (presetName.trimmed().isEmpty()) {
        return {};
    }
    QSettings s("Qtdlp", "Qtdlp");
    const QJsonDocument existing = QJsonDocument::fromJson(s.value("dl/presets").toByteArray());
    const QJsonObject presets = existing.isObject() ? existing.object() : QJsonObject();
    const QJsonValue value = presets.value(presetName.trimmed());
    return value.isObject() ? value.toObject() : QJsonObject();
}

QStringList MainWindow::collectDownloadArgsFromPreset(const QJsonObject& p) const {
    auto str = [&p](const char* k, const QString& def = QString()) {
        return p.value(k).toString(def).trimmed();
    };
    auto b = [&p](const char* k, bool def = false) {
        return p.value(k).isUndefined() ? def : p.value(k).toBool(def);
    };
    auto i = [&p](const char* k, int def = 0) {
        return p.value(k).isUndefined() ? def : p.value(k).toInt(def);
    };

    QStringList args;
    const bool subtitleRequested = b("writeSubs") || b("writeAutoSubs") || b("embedSubs");
    if (b("writeInfoJson")) args << "--write-info-json";
    if (b("writeThumbnail")) args << "--write-thumbnail";
    if (b("embedThumbnail")) args << "--embed-thumbnail";
    if (b("embedMetadata")) args << "--embed-metadata";
    if (b("xattrs")) args << "--xattrs";
    if (b("writeSubs")) args << "--write-subs";
    if (b("writeAutoSubs")) args << "--write-auto-subs";
    if (b("embedSubs")) args << "--embed-subs";
    if (b("noPlaylist")) args << "--no-playlist";
    if (b("ignoreErrors")) args << "--ignore-errors";
    if (b("noWarnings")) args << "--no-warnings";
    if (b("preferFreeFormats")) args << "--prefer-free-formats";
    if (b("noCheckCertificates")) args << "--no-check-certificates";
    if (b("geoBypass")) args << "--geo-bypass";
    if (b("liveFromStart")) args << "--live-from-start";
    if (b("forceOverwrite")) args << "--force-overwrites";
    if (b("noMtime")) args << "--no-mtime";

    const QString matchTitle = str("matchTitle");
    if (!matchTitle.isEmpty()) args << "--match-title" << matchTitle;
    const QString subLang = str("subLang");
    if (subtitleRequested && !subLang.isEmpty() && subLang != "none") args << "--sub-langs" << subLang;
    const QString subFormat = str("subFormat", "default");
    if (subtitleRequested && subFormat != "default") args << "--sub-format" << subFormat;
    const QString subConvert = effectiveSubtitleConversion(b("embedSubs"), subLang, str("convertSubs", "none"));
    if (subtitleRequested && !subConvert.isEmpty() && subConvert != "none") args << "--convert-subs" << subConvert;

    const QString audioFormat = str("audioFormat", "none");
    if (audioFormat != "none") args << "-x" << "--audio-format" << audioFormat;
    const QString audioQuality = str("audioQuality", "default");
    if (audioQuality != "default") args << "--audio-quality" << audioQuality;
    const QString remux = str("remuxVideo", "none");
    if (remux != "none") args << "--remux-video" << remux;
    const QString recode = str("recodeVideo", "none");
    if (recode != "none") args << "--recode-video" << recode;
    const QString formatSort = str("formatSort");
    if (!formatSort.isEmpty()) args << "-S" << formatSort;

    const QString rate = str("rateLimit", "none");
    if (rate != "none") args << "-r" << rate;
    if (i("retries", -1) >= 0) args << "--retries" << QString::number(i("retries", -1));
    if (i("fragmentRetries", -1) >= 0) args << "--fragment-retries" << QString::number(i("fragmentRetries", -1));
    if (i("concurrentFragments", 1) > 1) args << "--concurrent-fragments" << QString::number(i("concurrentFragments", 1));
    if (i("socketTimeout", 0) > 0) args << "--socket-timeout" << QString::number(i("socketTimeout", 0));

    const QString proxy = str("proxy");
    if (!proxy.isEmpty()) args << "--proxy" << proxy;
    const QString cookiesFile = str("cookiesFile");
    if (!cookiesFile.isEmpty()) args << "--cookies" << cookiesFile;
    const QString cookiesBrowser = str("cookiesFromBrowser", "none");
    if (!cookiesBrowser.isEmpty() && cookiesBrowser != "none") {
        const QString profile = str("cookiesFromBrowserProfile");
        args << "--cookies-from-browser" << (profile.isEmpty() ? cookiesBrowser : QString("%1:%2").arg(cookiesBrowser, profile));
    }
    const QString sleepRequests = str("sleepRequests");
    if (!sleepRequests.isEmpty()) args << "--sleep-requests" << sleepRequests;
    const QString sleepInterval = str("sleepInterval");
    if (!sleepInterval.isEmpty()) args << "--sleep-interval" << sleepInterval;
    const QString maxSleepInterval = str("maxSleepInterval");
    if (!maxSleepInterval.isEmpty()) args << "--max-sleep-interval" << maxSleepInterval;
    if (b("skipUnavailableFragments")) args << "--skip-unavailable-fragments";
    if (b("abortOnUnavailableFragment")) args << "--abort-on-unavailable-fragment";

    const QString userAgent = str("userAgent");
    if (!userAgent.isEmpty()) args << "--user-agent" << userAgent;

    const QString sponsor = str("sponsorBlock", "none");
    if (sponsor == "mark all") {
        args << "--sponsorblock-mark" << "all";
    } else if (sponsor == "remove all") {
        args << "--sponsorblock-remove" << "all";
    }

    const QString convertThumb = str("convertThumbnails", "none");
    if (convertThumb != "none") args << "--convert-thumbnails" << convertThumb;
    if (b("embedChapters")) args << "--embed-chapters";
    const QString removeChapters = str("removeChapters");
    if (!removeChapters.isEmpty()) args << "--remove-chapters" << removeChapters;
    const QString outputTemplate = str("outputTemplate");
    if (!outputTemplate.isEmpty()) args << "-o" << outputTemplate;
    const QString downloadArchive = str("downloadArchive");
    if (!downloadArchive.isEmpty()) args << "--download-archive" << downloadArchive;
    if (i("playlistStart", 0) > 0) args << "--playlist-start" << QString::number(i("playlistStart", 0));
    if (i("playlistEnd", 0) > 0) args << "--playlist-end" << QString::number(i("playlistEnd", 0));
    const QString playlistItems = str("playlistItems");
    if (!playlistItems.isEmpty()) args << "--playlist-items" << playlistItems;
    if (i("maxDownloads", 0) > 0) args << "--max-downloads" << QString::number(i("maxDownloads", 0));

    for (const QJsonValue& value : p.value("catalogArgs").toArray()) {
        const QJsonObject obj = value.toObject();
        const QString arg = obj.value("arg").toString().trimmed();
        const QString val = obj.value("value").toString().trimmed();
        if (arg.isEmpty()) {
            continue;
        }
        args << arg;
        if (!val.isEmpty()) {
            args << val;
        }
    }

    return args;
}

void MainWindow::saveDownloadPreset() {
    bool ok = false;
    const QString name = QInputDialog::getText(
        this,
        tr("Save Preset"),
        tr("Preset name:"),
        QLineEdit::Normal,
        m_presetCombo->currentText(),
        &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    QSettings s("Qtdlp", "Qtdlp");
    const QJsonDocument existing = QJsonDocument::fromJson(s.value("dl/presets").toByteArray());
    QJsonObject presets = existing.isObject() ? existing.object() : QJsonObject();
    presets.insert(name, buildDownloadPreset());
    s.setValue("dl/presets", QJsonDocument(presets).toJson(QJsonDocument::Compact));
    s.setValue("dl/selectedPreset", name);
    s.sync();
    reloadPresetList();
    const int idx = m_presetCombo->findText(name);
    if (idx >= 0) {
        m_presetCombo->setCurrentIndex(idx);
    }
    appendLog(tr("Preset saved: %1").arg(name));
}

void MainWindow::applySelectedPreset() {
    if (m_presetCombo->currentIndex() < 0) {
        return;
    }
    const QString name = m_presetCombo->currentText();
    QSettings s("Qtdlp", "Qtdlp");
    const QJsonDocument existing = QJsonDocument::fromJson(s.value("dl/presets").toByteArray());
    const QJsonObject presets = existing.isObject() ? existing.object() : QJsonObject();
    if (!presets.contains(name) || !presets.value(name).isObject()) {
        return;
    }
    applyDownloadPreset(presets.value(name).toObject());
    s.setValue("dl/selectedPreset", name);
    s.sync();
    saveSettings();
    appendLog(tr("Preset applied: %1").arg(name));
}

void MainWindow::deleteSelectedPreset() {
    if (m_presetCombo->currentIndex() < 0) {
        return;
    }
    const QString name = m_presetCombo->currentText();
    QSettings s("Qtdlp", "Qtdlp");
    const QJsonDocument existing = QJsonDocument::fromJson(s.value("dl/presets").toByteArray());
    QJsonObject presets = existing.isObject() ? existing.object() : QJsonObject();
    if (!presets.contains(name)) {
        return;
    }
    presets.remove(name);
    s.setValue("dl/presets", QJsonDocument(presets).toJson(QJsonDocument::Compact));
    if (s.value("dl/selectedPreset").toString() == name) {
        s.setValue("dl/selectedPreset", QString());
    }
    s.sync();
    reloadPresetList();
    appendLog(tr("Preset deleted: %1").arg(name));
}

void MainWindow::exportSelectedPreset() {
    if (m_presetCombo->currentIndex() < 0) {
        return;
    }
    const QString name = m_presetCombo->currentText();
    QSettings s("Qtdlp", "Qtdlp");
    const QJsonDocument existing = QJsonDocument::fromJson(s.value("dl/presets").toByteArray());
    const QJsonObject presets = existing.isObject() ? existing.object() : QJsonObject();
    if (!presets.contains(name) || !presets.value(name).isObject()) {
        return;
    }

    const QString suggested = QString("%1.json").arg(name);
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Export Preset"),
        suggested,
        tr("JSON Files (*.json)"));
    if (path.isEmpty()) {
        return;
    }

    QJsonObject root;
    root.insert("name", name);
    root.insert("preset", presets.value(name).toObject());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        appendLog(tr("Failed to export preset: %1").arg(path));
        return;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    f.close();
    appendLog(tr("Preset exported: %1").arg(path));
}

void MainWindow::importPresetFromFile() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        tr("Import Preset"),
        QString(),
        tr("JSON Files (*.json)"));
    if (path.isEmpty()) {
        return;
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        appendLog(tr("Failed to import preset: %1").arg(path));
        return;
    }
    const QByteArray raw = f.readAll();
    f.close();

    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject()) {
        appendLog(tr("Invalid preset file: %1").arg(path));
        return;
    }
    const QJsonObject root = doc.object();
    QJsonObject preset;
    QString name = root.value("name").toString().trimmed();
    if (root.value("preset").isObject()) {
        preset = root.value("preset").toObject();
    } else {
        preset = root;
    }
    if (name.isEmpty()) {
        name = QFileInfo(path).completeBaseName().trimmed();
    }
    if (name.isEmpty() || preset.isEmpty()) {
        appendLog(tr("Invalid preset file: %1").arg(path));
        return;
    }

    QSettings s("Qtdlp", "Qtdlp");
    const QJsonDocument existing = QJsonDocument::fromJson(s.value("dl/presets").toByteArray());
    QJsonObject presets = existing.isObject() ? existing.object() : QJsonObject();
    presets.insert(name, preset);
    s.setValue("dl/presets", QJsonDocument(presets).toJson(QJsonDocument::Compact));
    s.setValue("dl/selectedPreset", name);
    s.sync();
    reloadPresetList();
    const int idx = m_presetCombo->findText(name);
    if (idx >= 0) {
        m_presetCombo->setCurrentIndex(idx);
    }
    appendLog(tr("Preset imported: %1").arg(name));
}

QStringList MainWindow::parseExtraArgs(const QString& text) const {
    return QProcess::splitCommand(text);
}

QStringList MainWindow::collectDownloadArgs() const {
    QStringList args;
    const bool subtitleRequested =
        m_writeSubsCheck->isChecked() || m_writeAutoSubsCheck->isChecked() || m_embedSubsCheck->isChecked();
    if (m_writeInfoJsonCheck->isChecked()) {
        args << "--write-info-json";
    }
    if (m_writeThumbnailCheck->isChecked()) {
        args << "--write-thumbnail";
    }
    if (m_embedThumbnailCheck->isChecked()) {
        args << "--embed-thumbnail";
    }
    if (m_embedMetadataCheck->isChecked()) {
        args << "--embed-metadata";
    }
    if (m_xattrsCheck->isChecked()) {
        args << "--xattrs";
    }
    if (m_writeSubsCheck->isChecked()) {
        args << "--write-subs";
    }
    if (m_writeAutoSubsCheck->isChecked()) {
        args << "--write-auto-subs";
    }
    if (m_embedSubsCheck->isChecked()) {
        args << "--embed-subs";
    }
    if (m_noPlaylistCheck->isChecked()) {
        args << "--no-playlist";
    }
    if (m_ignoreErrorsCheck->isChecked()) {
        args << "--ignore-errors";
    }
    if (m_noWarningsCheck->isChecked()) {
        args << "--no-warnings";
    }
    if (m_preferFreeFormatsCheck->isChecked()) {
        args << "--prefer-free-formats";
    }
    if (m_noCheckCertificatesCheck->isChecked()) {
        args << "--no-check-certificates";
    }
    if (m_geoBypassCheck->isChecked()) {
        args << "--geo-bypass";
    }
    if (m_liveFromStartCheck->isChecked()) {
        args << "--live-from-start";
    }
    if (m_forceOverwriteCheck->isChecked()) {
        args << "--force-overwrites";
    }
    if (m_noMtimeCheck->isChecked()) {
        args << "--no-mtime";
    }

    const QString matchTitle = m_matchTitleEdit->text().trimmed();
    if (!matchTitle.isEmpty()) {
        args << "--match-title" << matchTitle;
    }

    const QString subLang = m_subLangCombo->currentText().trimmed();
    if (subtitleRequested && !subLang.isEmpty() && subLang != "none") {
        args << "--sub-langs" << subLang;
    }

    const QString subFormat = m_subFormatCombo->currentText();
    if (subtitleRequested && subFormat != "default") {
        args << "--sub-format" << subFormat;
    }

    const QString subConvert =
        effectiveSubtitleConversion(m_embedSubsCheck->isChecked(), subLang, m_convertSubsCombo->currentText());
    if (subtitleRequested && !subConvert.isEmpty() && subConvert != "none") {
        args << "--convert-subs" << subConvert;
    }

    const QString audioFormat = m_audioFormatCombo->currentText();
    if (audioFormat != "none") {
        args << "-x" << "--audio-format" << audioFormat;
    }

    const QString audioQuality = m_audioQualityCombo->currentText();
    if (audioQuality != "default") {
        args << "--audio-quality" << audioQuality;
    }

    const QString remux = m_remuxVideoCombo->currentText();
    if (remux != "none") {
        args << "--remux-video" << remux;
    }
    const QString recode = m_recodeVideoCombo->currentText();
    if (recode != "none") {
        args << "--recode-video" << recode;
    }
    const QString formatSort = m_formatSortEdit->text().trimmed();
    if (!formatSort.isEmpty()) {
        args << "-S" << formatSort;
    }

    const QString rate = m_rateLimitCombo->currentText();
    if (rate != "none") {
        args << "-r" << rate;
    }

    if (m_retriesSpin->value() >= 0) {
        args << "--retries" << QString::number(m_retriesSpin->value());
    }
    if (m_fragmentRetriesSpin->value() >= 0) {
        args << "--fragment-retries" << QString::number(m_fragmentRetriesSpin->value());
    }

    if (m_concurrentFragmentsSpin->value() > 1) {
        args << "--concurrent-fragments" << QString::number(m_concurrentFragmentsSpin->value());
    }

    if (m_socketTimeoutSpin->value() > 0) {
        args << "--socket-timeout" << QString::number(m_socketTimeoutSpin->value());
    }

    const QString proxy = m_proxyEdit->text().trimmed();
    if (!proxy.isEmpty()) {
        args << "--proxy" << proxy;
    }

    const QString cookiesFile = m_cookiesFileEdit->text().trimmed();
    if (!cookiesFile.isEmpty()) {
        args << "--cookies" << cookiesFile;
    }
    const QString cookiesBrowser = m_cookiesFromBrowserCombo->currentText();
    if (!cookiesBrowser.isEmpty() && cookiesBrowser != "none") {
        const QString browserProfile = m_cookiesFromBrowserProfileEdit->text().trimmed();
        if (browserProfile.isEmpty()) {
            args << "--cookies-from-browser" << cookiesBrowser;
        } else {
            args << "--cookies-from-browser" << QString("%1:%2").arg(cookiesBrowser, browserProfile);
        }
    }
    const QString sleepRequests = m_sleepRequestsEdit->text().trimmed();
    if (!sleepRequests.isEmpty()) {
        args << "--sleep-requests" << sleepRequests;
    }
    const QString sleepInterval = m_sleepIntervalEdit->text().trimmed();
    if (!sleepInterval.isEmpty()) {
        args << "--sleep-interval" << sleepInterval;
    }
    const QString maxSleepInterval = m_maxSleepIntervalEdit->text().trimmed();
    if (!maxSleepInterval.isEmpty()) {
        args << "--max-sleep-interval" << maxSleepInterval;
    }
    if (m_skipUnavailableFragmentsCheck->isChecked()) {
        args << "--skip-unavailable-fragments";
    }
    if (m_abortOnUnavailableFragmentCheck->isChecked()) {
        args << "--abort-on-unavailable-fragment";
    }

    const QString userAgent = m_userAgentEdit->text().trimmed();
    if (!userAgent.isEmpty()) {
        args << "--user-agent" << userAgent;
    }

    const QString sponsor = m_sponsorBlockCombo->currentText();
    if (sponsor == "mark all") {
        args << "--sponsorblock-mark" << "all";
    } else if (sponsor == "remove all") {
        args << "--sponsorblock-remove" << "all";
    }
    const QString convertThumb = m_convertThumbnailsCombo->currentText();
    if (convertThumb != "none") {
        args << "--convert-thumbnails" << convertThumb;
    }
    if (m_embedChaptersCheck->isChecked()) {
        args << "--embed-chapters";
    }
    const QString removeChapters = m_removeChaptersEdit->text().trimmed();
    if (!removeChapters.isEmpty()) {
        args << "--remove-chapters" << removeChapters;
    }
    const QString outputTemplate = m_outputTemplateEdit->text().trimmed();
    if (!outputTemplate.isEmpty()) {
        args << "-o" << outputTemplate;
    }
    const QString downloadArchive = m_downloadArchiveEdit->text().trimmed();
    if (!downloadArchive.isEmpty()) {
        args << "--download-archive" << downloadArchive;
    }
    if (m_playlistStartSpin->value() > 0) {
        args << "--playlist-start" << QString::number(m_playlistStartSpin->value());
    }
    if (m_playlistEndSpin->value() > 0) {
        args << "--playlist-end" << QString::number(m_playlistEndSpin->value());
    }
    const QString playlistItems = m_playlistItemsEdit->text().trimmed();
    if (!playlistItems.isEmpty()) {
        args << "--playlist-items" << playlistItems;
    }
    if (m_maxDownloadsSpin->value() > 0) {
        args << "--max-downloads" << QString::number(m_maxDownloadsSpin->value());
    }

    for (int row = 0; row < m_catalogArgsTable->rowCount(); ++row) {
        const auto* argItem = m_catalogArgsTable->item(row, 0);
        const auto* valItem = m_catalogArgsTable->item(row, 1);
        if (!argItem || argItem->text().trimmed().isEmpty()) {
            continue;
        }
        args << argItem->text().trimmed();
        const QString value = valItem ? valItem->text().trimmed() : QString();
        if (!value.isEmpty()) {
            args << value;
        }
    }

    return args;
}

QString MainWindow::selectedFormatText() const {
    if (m_formatCombo && m_formatCombo->isEditable() && m_formatCombo->lineEdit()) {
        return normalizedFormatText(m_formatCombo->lineEdit()->text());
    }
    return m_formatCombo ? normalizedFormatText(m_formatCombo->currentText()) : normalizedFormatText(QString());
}

void MainWindow::addCatalogArg() {
    QString arg = m_catalogArgCombo->currentData().toString();
    if (arg.isEmpty()) {
        arg = m_catalogArgCombo->currentText().trimmed();
    }
    const bool requiresValue = m_catalogArgCombo->currentData(Qt::UserRole + 1).toBool();
    const QString value = m_catalogValueEdit->text().trimmed();
    if (arg.isEmpty()) {
        return;
    }
    if (requiresValue && value.isEmpty()) {
        appendLog(tr("This catalog option requires a value."));
        return;
    }

    const int row = m_catalogArgsTable->rowCount();
    m_catalogArgsTable->insertRow(row);
    m_catalogArgsTable->setItem(row, 0, new QTableWidgetItem(arg));
    m_catalogArgsTable->setItem(row, 1, new QTableWidgetItem(value));
    m_catalogValueEdit->clear();
    updateArgsPreview();
    saveSettings();
}

void MainWindow::removeSelectedCatalogArg() {
    const auto selected = m_catalogArgsTable->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        return;
    }
    m_catalogArgsTable->removeRow(selected.first().row());
    updateArgsPreview();
    saveSettings();
}

void MainWindow::importArgsToGui() {
    bool ok = false;
    const QString raw = QInputDialog::getMultiLineText(
        this,
        tr("Import yt-dlp Arguments"),
        tr("Paste existing yt-dlp args or full command:"),
        QString(),
        &ok
    );
    if (!ok) {
        return;
    }

    QStringList tokens = QProcess::splitCommand(raw.trimmed());
    if (tokens.isEmpty()) {
        return;
    }

    auto looksLikeExecutable = [](const QString& token) {
        const QString t = token.toLower();
        return t.contains("yt-dlp") || t.endsWith(".exe") || t.endsWith(".bat") || t.endsWith(".cmd");
    };
    while (!tokens.isEmpty() && looksLikeExecutable(tokens.first())) {
        tokens.removeFirst();
    }
    if (tokens.isEmpty()) {
        return;
    }

    auto addCatalogRow = [this](const QString& arg, const QString& value) {
        const int row = m_catalogArgsTable->rowCount();
        m_catalogArgsTable->insertRow(row);
        m_catalogArgsTable->setItem(row, 0, new QTableWidgetItem(arg));
        m_catalogArgsTable->setItem(row, 1, new QTableWidgetItem(value));
    };

    auto consumeValue = [&tokens](int& index) -> QString {
        if (index + 1 < tokens.size() && !tokens[index + 1].startsWith('-')) {
            ++index;
            return tokens[index];
        }
        return QString();
    };

    // Reset known GUI controls before applying imported arguments.
    m_writeThumbnailCheck->setChecked(false);
    m_embedThumbnailCheck->setChecked(false);
    m_embedMetadataCheck->setChecked(false);
    m_xattrsCheck->setChecked(false);
    m_writeSubsCheck->setChecked(false);
    m_writeAutoSubsCheck->setChecked(false);
    m_embedSubsCheck->setChecked(false);
    m_noPlaylistCheck->setChecked(false);
    m_ignoreErrorsCheck->setChecked(false);
    m_noWarningsCheck->setChecked(false);
    m_preferFreeFormatsCheck->setChecked(false);
    m_noCheckCertificatesCheck->setChecked(false);
    m_geoBypassCheck->setChecked(false);
    m_liveFromStartCheck->setChecked(false);
    m_writeInfoJsonCheck->setChecked(false);
    m_forceOverwriteCheck->setChecked(false);
    m_noMtimeCheck->setChecked(false);
    m_embedChaptersCheck->setChecked(false);
    m_matchTitleEdit->clear();
    m_removeChaptersEdit->clear();
    m_outputTemplateEdit->clear();
    m_downloadArchiveEdit->clear();
    m_playlistStartSpin->setValue(0);
    m_playlistEndSpin->setValue(0);
    m_playlistItemsEdit->clear();
    m_maxDownloadsSpin->setValue(0);
    m_formatSortEdit->clear();

    m_audioFormatCombo->setCurrentText("none");
    m_audioQualityCombo->setCurrentText("default");
    m_remuxVideoCombo->setCurrentText("none");
    m_recodeVideoCombo->setCurrentText("none");
    m_convertThumbnailsCombo->setCurrentText("none");
    m_rateLimitCombo->setCurrentText("none");
    m_retriesSpin->setValue(-1);
    m_fragmentRetriesSpin->setValue(-1);
    m_concurrentFragmentsSpin->setValue(1);
    m_socketTimeoutSpin->setValue(0);
    m_proxyEdit->clear();
    m_cookiesFileEdit->clear();
    m_cookiesFromBrowserCombo->setCurrentText("none");
    m_cookiesFromBrowserProfileEdit->clear();
    m_sleepRequestsEdit->clear();
    m_sleepIntervalEdit->clear();
    m_maxSleepIntervalEdit->clear();
    m_skipUnavailableFragmentsCheck->setChecked(false);
    m_abortOnUnavailableFragmentCheck->setChecked(false);
    m_userAgentEdit->clear();
    m_subLangCombo->setCurrentText("all");
    m_subFormatCombo->setCurrentText("default");
    m_convertSubsCombo->setCurrentText("none");
    m_sponsorBlockCombo->setCurrentText("none");
    m_catalogArgsTable->setRowCount(0);

    QString firstUrl;
    for (int i = 0; i < tokens.size(); ++i) {
        const QString t = tokens[i];

        if (t == "-f" || t == "--format") {
            const QString value = consumeValue(i);
            if (!value.isEmpty()) {
                m_formatCombo->setCurrentText(value);
            }
            continue;
        }
        if (t == "-P") {
            const QString value = consumeValue(i);
            if (!value.isEmpty()) {
                m_outputDirEdit->setText(value);
            }
            continue;
        }
        if (t == "-r" || t == "--limit-rate") {
            const QString value = consumeValue(i);
            if (!value.isEmpty()) {
                m_rateLimitCombo->setCurrentText(value);
            }
            continue;
        }
        if (t == "-S" || t == "--format-sort") {
            m_formatSortEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "-o" || t == "--output") {
            m_outputTemplateEdit->setText(consumeValue(i));
            continue;
        }

        if (t == "--retries") {
            const QString value = consumeValue(i);
            bool ok = false;
            const int n = value.toInt(&ok);
            if (ok) {
                m_retriesSpin->setValue(n);
            }
            continue;
        }
        if (t == "--fragment-retries") {
            const QString value = consumeValue(i);
            bool ok = false;
            const int n = value.toInt(&ok);
            if (ok) {
                m_fragmentRetriesSpin->setValue(n);
            }
            continue;
        }
        if (t == "--concurrent-fragments") {
            const QString value = consumeValue(i);
            bool ok = false;
            const int n = value.toInt(&ok);
            if (ok) {
                m_concurrentFragmentsSpin->setValue(n);
            }
            continue;
        }
        if (t == "--socket-timeout") {
            const QString value = consumeValue(i);
            bool ok = false;
            const int n = value.toInt(&ok);
            if (ok) {
                m_socketTimeoutSpin->setValue(n);
            }
            continue;
        }
        if (t == "--proxy") {
            m_proxyEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--cookies" || t == "--cookiefile") {
            m_cookiesFileEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--cookies-from-browser") {
            const QString value = consumeValue(i);
            const QStringList parts = value.split(':');
            if (!parts.isEmpty()) {
                m_cookiesFromBrowserCombo->setCurrentText(parts.first());
            }
            if (parts.size() > 1) {
                m_cookiesFromBrowserProfileEdit->setText(parts.mid(1).join(":"));
            }
            continue;
        }
        if (t == "--sleep-requests") {
            m_sleepRequestsEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--sleep-interval") {
            m_sleepIntervalEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--max-sleep-interval") {
            m_maxSleepIntervalEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--user-agent") {
            m_userAgentEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--sub-langs") {
            m_subLangCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--sub-format") {
            m_subFormatCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--convert-subs") {
            m_convertSubsCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--audio-format") {
            m_audioFormatCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--audio-quality") {
            m_audioQualityCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--remux-video") {
            m_remuxVideoCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--recode-video") {
            m_recodeVideoCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--match-title") {
            m_matchTitleEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--download-archive") {
            m_downloadArchiveEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--playlist-start") {
            bool ok = false;
            const int n = consumeValue(i).toInt(&ok);
            if (ok) {
                m_playlistStartSpin->setValue(n);
            }
            continue;
        }
        if (t == "--playlist-end") {
            bool ok = false;
            const int n = consumeValue(i).toInt(&ok);
            if (ok) {
                m_playlistEndSpin->setValue(n);
            }
            continue;
        }
        if (t == "--playlist-items") {
            m_playlistItemsEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--max-downloads") {
            bool ok = false;
            const int n = consumeValue(i).toInt(&ok);
            if (ok) {
                m_maxDownloadsSpin->setValue(n);
            }
            continue;
        }
        if (t == "--convert-thumbnails") {
            m_convertThumbnailsCombo->setCurrentText(consumeValue(i));
            continue;
        }
        if (t == "--remove-chapters") {
            m_removeChaptersEdit->setText(consumeValue(i));
            continue;
        }
        if (t == "--sponsorblock-mark") {
            const QString value = consumeValue(i);
            if (value == "all") {
                m_sponsorBlockCombo->setCurrentText("mark all");
            }
            continue;
        }
        if (t == "--sponsorblock-remove") {
            const QString value = consumeValue(i);
            if (value == "all") {
                m_sponsorBlockCombo->setCurrentText("remove all");
            }
            continue;
        }

        if (t == "--write-thumbnail") { m_writeThumbnailCheck->setChecked(true); continue; }
        if (t == "--embed-thumbnail") { m_embedThumbnailCheck->setChecked(true); continue; }
        if (t == "--embed-metadata") { m_embedMetadataCheck->setChecked(true); continue; }
        if (t == "--xattrs") { m_xattrsCheck->setChecked(true); continue; }
        if (t == "--write-subs") { m_writeSubsCheck->setChecked(true); continue; }
        if (t == "--write-auto-subs") { m_writeAutoSubsCheck->setChecked(true); continue; }
        if (t == "--embed-subs") { m_embedSubsCheck->setChecked(true); continue; }
        if (t == "--no-playlist") { m_noPlaylistCheck->setChecked(true); continue; }
        if (t == "--ignore-errors") { m_ignoreErrorsCheck->setChecked(true); continue; }
        if (t == "--no-warnings") { m_noWarningsCheck->setChecked(true); continue; }
        if (t == "--prefer-free-formats") { m_preferFreeFormatsCheck->setChecked(true); continue; }
        if (t == "--no-check-certificates") { m_noCheckCertificatesCheck->setChecked(true); continue; }
        if (t == "--geo-bypass") { m_geoBypassCheck->setChecked(true); continue; }
        if (t == "--live-from-start") { m_liveFromStartCheck->setChecked(true); continue; }
        if (t == "--write-info-json") { m_writeInfoJsonCheck->setChecked(true); continue; }
        if (t == "--force-overwrites") { m_forceOverwriteCheck->setChecked(true); continue; }
        if (t == "--no-mtime") { m_noMtimeCheck->setChecked(true); continue; }
        if (t == "--embed-chapters") { m_embedChaptersCheck->setChecked(true); continue; }
        if (t == "--skip-unavailable-fragments") { m_skipUnavailableFragmentsCheck->setChecked(true); continue; }
        if (t == "--abort-on-unavailable-fragment") { m_abortOnUnavailableFragmentCheck->setChecked(true); continue; }

        if (t == "-x") {
            // Extract-audio marker; actual format is applied via --audio-format.
            continue;
        }

        if (!t.startsWith('-')) {
            if (firstUrl.isEmpty() && (t.startsWith("http://") || t.startsWith("https://"))) {
                firstUrl = t;
            }
            continue;
        }

        // Unknown options are preserved in catalog.
        QString value;
        if (i + 1 < tokens.size() && !tokens[i + 1].startsWith('-')) {
            value = tokens[i + 1];
            ++i;
        }
        addCatalogRow(t, value);
    }

    if (!firstUrl.isEmpty()) {
        m_urlEdit->setText(firstUrl);
    }
    updateArgsPreview();
    saveSettings();
    appendLog(tr("Imported arguments and reflected known values in GUI."));
}

void MainWindow::openOutputTemplateBuilder() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Output Template Builder"));
    dialog.resize(760, 460);

    auto* root = new QVBoxLayout(&dialog);
    auto* hint = new QLabel(
        tr("Double-click a placeholder to insert it. You can freely type separators like '_' or '.' in the template field."),
        &dialog);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* content = new QHBoxLayout();
    auto* placeholderList = new QListWidget(&dialog);
    placeholderList->addItems({
        "%(title)s",
        "%(fulltitle)s",
        "%(uploader)s",
        "%(uploader_id)s",
        "%(channel)s",
        "%(channel_id)s",
        "%(upload_date)s",
        "%(release_date)s",
        "%(id)s",
        "%(playlist_title)s",
        "%(playlist_index)s",
        "%(duration)s",
        "%(resolution)s",
        "%(ext)s"
    });
    placeholderList->setSelectionMode(QAbstractItemView::SingleSelection);
    content->addWidget(placeholderList, 1);

    auto* right = new QVBoxLayout();
    auto* templateLabel = new QLabel(tr("Template"), &dialog);
    auto* templateEdit = new QLineEdit(&dialog);
    templateEdit->setText(m_outputTemplateEdit->text());
    templateEdit->setPlaceholderText("%(title)s.%(ext)s");
    auto* insertSelectedButton = new QPushButton(tr("Insert Selected"), &dialog);
    auto* example = new QLabel(tr("Example: %(uploader)s/%(upload_date)s_%(title)s.%(ext)s"), &dialog);
    example->setWordWrap(true);

    right->addWidget(templateLabel);
    right->addWidget(templateEdit);
    right->addWidget(insertSelectedButton, 0, Qt::AlignLeft);
    right->addStretch(1);
    right->addWidget(example);
    content->addLayout(right, 2);
    root->addLayout(content, 1);

    auto insertToken = [templateEdit](const QString& token) {
        if (token.isEmpty()) {
            return;
        }
        const int pos = templateEdit->cursorPosition();
        QString text = templateEdit->text();
        text.insert(pos, token);
        templateEdit->setText(text);
        templateEdit->setCursorPosition(pos + token.size());
        templateEdit->setFocus();
    };

    connect(placeholderList, &QListWidget::itemDoubleClicked, &dialog, [insertToken](QListWidgetItem* item) {
        if (!item) {
            return;
        }
        insertToken(item->text());
    });
    connect(insertSelectedButton, &QPushButton::clicked, &dialog, [placeholderList, insertToken]() {
        QListWidgetItem* item = placeholderList->currentItem();
        if (!item) {
            return;
        }
        insertToken(item->text());
    });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    root->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_outputTemplateEdit->setText(templateEdit->text());
    updateArgsPreview();
    saveSettings();
}

void MainWindow::updateArgsPreview() {
    auto quote = [](const QString& s) -> QString {
        if (s.contains(' ')) {
            return QString("\"%1\"").arg(s);
        }
        return s;
    };
    QStringList preview;
    const QString yt = m_ytDlpPathEdit->text().trimmed().isEmpty() ? "yt-dlp" : m_ytDlpPathEdit->text().trimmed();
    preview << quote(yt);
    const QString format = selectedFormatText();
    if (format != "best") {
        preview << "-f" << quote(format);
    }
    if (!m_outputDirEdit->text().trimmed().isEmpty()) {
        preview << "-P" << quote(m_outputDirEdit->text().trimmed());
    }
    for (const QString& a : collectDownloadArgs()) {
        preview << quote(a);
    }
    const QString url = m_urlEdit->text().trimmed();
    preview << quote(url.isEmpty() ? "<URL>" : url);
    m_argsPreviewEdit->setText(preview.join(' '));
    saveSettings();
}

void MainWindow::browseYtDlpPath() {
    const QString current = m_ytDlpPathEdit->text().trimmed();
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("Choose yt-dlp executable"),
        current.isEmpty() ? QDir::homePath() : current);
    if (selected.isEmpty()) {
        return;
    }
    m_ytDlpPathEdit->setText(selected);
    m_taskManager.setYtDlpPath(selected);
    updateArgsPreview();
    saveSettings();
}

void MainWindow::browseOutputDir() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose output folder"), m_outputDirEdit->text());
    if (!dir.isEmpty()) {
        m_outputDirEdit->setText(dir);
        updateArgsPreview();
        saveSettings();
    }
}

void MainWindow::browseChannelOutputDir() {
    const QString dir = QFileDialog::getExistingDirectory(
        this,
        tr("Choose output folder"),
        m_channelOutputDirEdit ? m_channelOutputDirEdit->text() : QDir::homePath());
    if (dir.isEmpty() || !m_channelOutputDirEdit) {
        return;
    }
    m_channelOutputDirEdit->setText(dir);
    saveSettings();
}

void MainWindow::browseCookiesFile() {
    const QString current = m_cookiesFileEdit->text().trimmed();
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("Choose cookies file"),
        current.isEmpty() ? QDir::homePath() : current);
    if (selected.isEmpty()) {
        return;
    }
    m_cookiesFileEdit->setText(selected);
    updateArgsPreview();
    saveSettings();
}

void MainWindow::browseDownloadArchiveFile() {
    const QString current = m_downloadArchiveEdit->text().trimmed();
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("Choose download archive file"),
        current.isEmpty() ? QDir::homePath() : current);
    if (selected.isEmpty()) {
        return;
    }
    m_downloadArchiveEdit->setText(selected);
    updateArgsPreview();
    saveSettings();
}

void MainWindow::addTask() {
    const QString url = m_urlEdit->text().trimmed();
    if (url.isEmpty()) {
        appendLog(tr("URL is empty."));
        return;
    }
    m_taskManager.setYtDlpPath(m_ytDlpPathEdit->text().trimmed());
    const DownloadTask task = DownloadTask::create(
        url,
        m_outputDirEdit->text().trimmed(),
        selectedFormatText(),
        collectDownloadArgs(),
        false);
    m_tasksById.insert(task.id, task);
    warnIfOutputPathMayFailForLargeFiles(task.outputPath, tr("manual download"));
    m_taskManager.enqueue(task);
    m_urlEdit->clear();
    updateArgsPreview();
    saveSettings();
}

void MainWindow::stopSelectedTask() {
    const auto selected = m_taskTable->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        return;
    }
    const int row = selected.first().row();
    const QString taskId = m_taskTable->item(row, 0)->text();
    m_rateLimitedTaskIds.remove(taskId);
    m_tasksById.remove(taskId);
    m_taskManager.stopTask(taskId);
    appendLog(tr("Stop requested: %1").arg(taskId));
}

void MainWindow::stopAllTasks() {
    m_rateLimitedTaskIds.clear();
    m_tasksById.clear();
    m_taskManager.stopAll();
    appendLog(tr("Stop all requested."));
}

void MainWindow::onTaskQueued(const QString& taskId, const DownloadTask& task) {
    m_tasksById.insert(taskId, task);
    const int existingRow = findTaskRow(taskId);
    if (existingRow >= 0) {
        if (m_taskTable->item(existingRow, 2)) {
            m_taskTable->item(existingRow, 2)->setText(tr("Queued"));
        }
        if (m_taskTable->item(existingRow, 3)) {
            m_taskTable->item(existingRow, 3)->setText(task.format);
        }
        if (m_taskTable->item(existingRow, 4)) {
            m_taskTable->item(existingRow, 4)->setText(task.outputPath);
        }
        return;
    }

    const int row = m_taskTable->rowCount();
    m_taskTable->insertRow(row);
    m_taskTable->setItem(row, 0, new QTableWidgetItem(taskId));
    auto* titleItem = new QTableWidgetItem(tr("Fetching title..."));
    titleItem->setToolTip(task.url);
    m_taskTable->setItem(row, 1, titleItem);
    m_taskTable->setItem(row, 2, new QTableWidgetItem(tr("Queued")));
    m_taskTable->setItem(row, 3, new QTableWidgetItem(task.format));
    m_taskTable->setItem(row, 4, new QTableWidgetItem(task.outputPath));
    m_taskTable->setItem(row, 5, new QTableWidgetItem(task.fromMonitor ? tr("Monitor") : tr("Manual")));
}

void MainWindow::onTaskStarted(const QString& taskId) {
    const int row = findTaskRow(taskId);
    if (row >= 0) {
        m_taskTable->item(row, 2)->setText(tr("Running"));
    }
    appendLog(tr("Started: %1").arg(taskId));
}

void MainWindow::onTaskOutput(const QString& taskId, const QString& line) {
    appendLargeFileHintForTaskOutput(taskId, line);
    if (looksLikeRateLimit(line)) {
        m_rateLimitedTaskIds.insert(taskId);
    }
    const int row = findTaskRow(taskId);
    if (row >= 0 && m_taskTable->item(row, 1)) {
        QTableWidgetItem* titleItem = m_taskTable->item(row, 1);
        QString detectedTitle;
        bool playlistTitle = false;

        if (line.startsWith("[qtdlp-playlist]")) {
            detectedTitle = line.mid(QString("[qtdlp-playlist]").size()).trimmed();
            playlistTitle = !detectedTitle.isEmpty() && detectedTitle != "NA";
        } else if (line.startsWith("[qtdlp-title]")) {
            detectedTitle = line.mid(QString("[qtdlp-title]").size()).trimmed();
            if (detectedTitle == "NA") {
                detectedTitle.clear();
            }
        } else if (line.startsWith("[download] Downloading playlist: ")) {
            detectedTitle = line.mid(QString("[download] Downloading playlist: ").size()).trimmed();
            playlistTitle = !detectedTitle.isEmpty();
        } else if (line.startsWith("[download] Destination: ")) {
            QString path = line.mid(QString("[download] Destination: ").size()).trimmed();
            path = QFileInfo(path).completeBaseName();
            detectedTitle = path;
        } else if (line.startsWith("[Merger] Merging formats into ")) {
            QString path = line.mid(QString("[Merger] Merging formats into ").size()).trimmed();
            path.remove('"');
            path = QFileInfo(path).completeBaseName();
            detectedTitle = path;
        }

        if (!detectedTitle.isEmpty()) {
            const bool titleLockedToPlaylist = titleItem->data(Qt::UserRole).toBool();
            const QString current = titleItem->text();
            if (playlistTitle) {
                titleItem->setText(detectedTitle);
                titleItem->setData(Qt::UserRole, true);
            } else if (!titleLockedToPlaylist && (current == tr("Fetching title...") || current.isEmpty())) {
                titleItem->setText(detectedTitle);
            }
        }
    }
    appendLog(QString("[%1] %2").arg(taskId, line));
}

void MainWindow::onTaskFinished(const QString& taskId, int exitCode, bool normalExit) {
    const int row = findTaskRow(taskId);
    const bool rateLimited = m_rateLimitedTaskIds.contains(taskId);
    const bool shouldRetry = rateLimited && m_retryOnRateLimitCheck->isChecked();
    if (row >= 0) {
        QString status;
        if (normalExit && exitCode == 0) {
            status = tr("Completed");
        } else if (shouldRetry) {
            status = tr("Waiting retry (%1s)").arg(m_retryOnRateLimitDelaySpin->value());
        } else {
            status = tr("Failed(%1)").arg(exitCode);
        }
        m_taskTable->item(row, 2)->setText(status);
    }
    if (normalExit && exitCode == 0) {
        m_rateLimitedTaskIds.remove(taskId);
        m_tasksById.remove(taskId);
    } else if (shouldRetry) {
        const DownloadTask originalTask = m_tasksById.value(taskId);
        m_rateLimitedTaskIds.remove(taskId);
        if (!originalTask.id.isEmpty()) {
            DownloadTask retryTask = originalTask;
            retryTask.retryCount += 1;
            const int delayMs = m_retryOnRateLimitDelaySpin->value() * 1000;
            appendLog(tr("Rate limit detected for %1. Retrying in %2 seconds (attempt %3).")
                          .arg(taskId)
                          .arg(m_retryOnRateLimitDelaySpin->value())
                          .arg(retryTask.retryCount + 1));
            QTimer::singleShot(delayMs, this, [this, retryTask]() {
                if (!m_tasksById.contains(retryTask.id)) {
                    return;
                }
                m_tasksById.insert(retryTask.id, retryTask);
                m_taskManager.enqueue(retryTask);
            });
        }
    } else {
        m_rateLimitedTaskIds.remove(taskId);
        m_tasksById.remove(taskId);
    }
    appendLog(tr("Finished: %1 (code=%2, normal=%3)").arg(taskId).arg(exitCode).arg(normalExit));
}

void MainWindow::onRunningCountChanged(int running, int queued) {
    statusBar()->showMessage(tr("Running: %1 | Queued: %2").arg(running).arg(queued));
}

int MainWindow::findTaskRow(const QString& taskId) const {
    for (int row = 0; row < m_taskTable->rowCount(); ++row) {
        if (m_taskTable->item(row, 0)->text() == taskId) {
            return row;
        }
    }
    return -1;
}

ChannelSubscription MainWindow::readChannelForm() const {
    ChannelSubscription sub;
    sub.channelId = resolveMonitorTargetInput(m_channelIdEdit->text());
    sub.outputPath = m_channelOutputDirEdit->text().trimmed();
    sub.presetName = m_channelPresetCombo ? m_channelPresetCombo->currentText().trimmed() : QString();
    sub.format = selectedFormatText();
    sub.extraArgs = collectDownloadArgs();
    sub.saveShorts = m_channelSaveShortsCheck->isChecked();
    sub.saveLive = m_channelSaveLiveCheck->isChecked();
    return sub;
}

bool MainWindow::looksLikeRateLimit(const QString& line) const {
    const QString lower = line.toLower();
    return lower.contains("http error 429") ||
           lower.contains("too many requests") ||
           lower.contains("rate limit") ||
           lower.contains("exceeding the rate limit") ||
           lower.contains("sign in to confirm you") && lower.contains("not a bot") ||
           lower.contains("unusual traffic") ||
           lower.contains("our systems have detected unusual traffic");
}

QString MainWindow::resolveMonitorTargetInput(const QString& input) const {
    const QString raw = input.trimmed();
    if (raw.isEmpty()) {
        return QString();
    }

    if (raw.startsWith('@') && !raw.contains(' ')) {
        return raw;
    }

    const QRegularExpression idPattern("UC[0-9A-Za-z_-]{20,}");
    QRegularExpressionMatch idMatch = idPattern.match(raw);
    if (idMatch.hasMatch()) {
        return idMatch.captured(0);
    }

    const QUrl url(raw);
    if (url.isValid() && (url.scheme() == "http" || url.scheme() == "https")) {
        const QStringList segs = url.path().split('/', Qt::SkipEmptyParts);
        for (int i = 0; i < segs.size(); ++i) {
            if (segs[i] == "channel" && i + 1 < segs.size()) {
                QRegularExpressionMatch m = idPattern.match(segs[i + 1]);
                if (m.hasMatch()) {
                    return m.captured(0);
                }
            }
            if (segs[i].startsWith('@')) {
                return segs[i];
            }
        }
    }

    if (!m_apiKeyEdit || m_apiKeyEdit->text().trimmed().isEmpty()) {
        return QString();
    }
    return resolveChannelIdInput(raw);
}

QString MainWindow::resolveChannelIdInput(const QString& input) const {
    const QString raw = input.trimmed();
    if (raw.isEmpty()) {
        return QString();
    }

    const QRegularExpression idPattern("UC[0-9A-Za-z_-]{20,}");
    QRegularExpressionMatch idMatch = idPattern.match(raw);
    if (idMatch.hasMatch()) {
        return idMatch.captured(0);
    }

    QString handleCandidate;
    if (raw.startsWith('@')) {
        handleCandidate = raw.mid(1);
    }

    const QUrl url(raw);
    if (url.isValid() && (url.scheme() == "http" || url.scheme() == "https")) {
        const QStringList segs = url.path().split('/', Qt::SkipEmptyParts);
        for (int i = 0; i < segs.size(); ++i) {
            if (segs[i] == "channel" && i + 1 < segs.size()) {
                QRegularExpressionMatch m = idPattern.match(segs[i + 1]);
                if (m.hasMatch()) {
                    return m.captured(0);
                }
            }
            if (segs[i].startsWith('@')) {
                handleCandidate = segs[i].mid(1);
            }
        }
    }

    const QString apiKey = m_apiKeyEdit ? m_apiKeyEdit->text().trimmed() : QString();
    if (apiKey.isEmpty()) {
        return QString();
    }

    auto requestJson = [&](const QUrl& reqUrl) -> QJsonObject {
        QNetworkAccessManager net;
        QNetworkRequest req(reqUrl);
        QNetworkReply* reply = net.get(req);

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        timer.start(15000);
        loop.exec();

        if (!reply->isFinished()) {
            reply->abort();
            reply->deleteLater();
            return QJsonObject();
        }
        const QByteArray payload = reply->readAll();
        const bool ok = reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        if (!ok) {
            return QJsonObject();
        }
        const QJsonDocument doc = QJsonDocument::fromJson(payload);
        return doc.isObject() ? doc.object() : QJsonObject();
    };

    auto firstChannelIdFromItems = [](const QJsonObject& root) -> QString {
        const QJsonArray items = root.value("items").toArray();
        if (items.isEmpty()) {
            return QString();
        }
        const QJsonObject first = items.first().toObject();
        if (first.contains("id") && first.value("id").isString()) {
            return first.value("id").toString();
        }
        const QJsonObject snippet = first.value("snippet").toObject();
        return snippet.value("channelId").toString();
    };

    if (!handleCandidate.isEmpty()) {
        QUrl handleUrl("https://www.googleapis.com/youtube/v3/channels");
        QUrlQuery q;
        q.addQueryItem("part", "id");
        q.addQueryItem("forHandle", handleCandidate);
        q.addQueryItem("key", apiKey);
        handleUrl.setQuery(q);
        const QString id = firstChannelIdFromItems(requestJson(handleUrl));
        if (!id.isEmpty()) {
            return id;
        }
    }

    if (!raw.contains(' ') && !raw.contains('/') && !raw.startsWith("http", Qt::CaseInsensitive)) {
        QUrl usernameUrl("https://www.googleapis.com/youtube/v3/channels");
        QUrlQuery q;
        q.addQueryItem("part", "id");
        q.addQueryItem("forUsername", raw);
        q.addQueryItem("key", apiKey);
        usernameUrl.setQuery(q);
        const QString id = firstChannelIdFromItems(requestJson(usernameUrl));
        if (!id.isEmpty()) {
            return id;
        }
    }

    QUrl searchUrl("https://www.googleapis.com/youtube/v3/search");
    QUrlQuery sq;
    sq.addQueryItem("part", "snippet");
    sq.addQueryItem("type", "channel");
    sq.addQueryItem("maxResults", "1");
    sq.addQueryItem("q", raw);
    sq.addQueryItem("key", apiKey);
    searchUrl.setQuery(sq);
    return firstChannelIdFromItems(requestJson(searchUrl));
}

QHash<QString, QString> MainWindow::fetchChannelNamesByIds(const QStringList& channelIds) const {
    QHash<QString, QString> names;
    const QString apiKey = m_apiKeyEdit ? m_apiKeyEdit->text().trimmed() : QString();
    if (apiKey.isEmpty()) {
        return names;
    }

    QStringList uniqueIds = channelIds;
    uniqueIds.removeDuplicates();
    uniqueIds.erase(std::remove_if(uniqueIds.begin(),
                                   uniqueIds.end(),
                                   [](const QString& id) {
                                       const QString trimmed = id.trimmed();
                                       return trimmed.isEmpty() || !trimmed.startsWith("UC");
                                   }),
                    uniqueIds.end());
    if (uniqueIds.isEmpty()) {
        return names;
    }

    QNetworkAccessManager net;
    for (int start = 0; start < uniqueIds.size(); start += 50) {
        const QStringList batch = uniqueIds.mid(start, 50);
        QUrl url("https://www.googleapis.com/youtube/v3/channels");
        QUrlQuery query;
        query.addQueryItem("part", "snippet");
        query.addQueryItem("id", batch.join(','));
        query.addQueryItem("maxResults", QString::number(batch.size()));
        query.addQueryItem("key", apiKey);
        url.setQuery(query);

        QNetworkRequest req(url);
        QNetworkReply* reply = net.get(req);
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        timer.start(15000);
        loop.exec();
        if (!reply->isFinished()) {
            reply->abort();
            reply->deleteLater();
            continue;
        }

        const QByteArray payload = reply->readAll();
        const bool ok = reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        if (!ok) {
            continue;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(payload);
        const QJsonArray items = doc.object().value("items").toArray();
        for (const QJsonValue& itemVal : items) {
            const QJsonObject item = itemVal.toObject();
            const QString id = item.value("id").toString().trimmed();
            const QString title = item.value("snippet").toObject().value("title").toString().trimmed();
            if (!id.isEmpty() && !title.isEmpty()) {
                names.insert(id, title);
            }
        }
    }
    return names;
}

QString MainWindow::fetchChannelNameById(const QString& channelId) const {
    const QString id = channelId.trimmed();
    if (id.isEmpty()) {
        return QString();
    }
    const QHash<QString, QString> names = fetchChannelNamesByIds({id});
    return names.value(id);
}

QStringList MainWindow::fetchSubscriptionsByChannelId(const QString& channelId) const {
    QStringList ids;
    const QString apiKey = m_apiKeyEdit->text().trimmed();
    if (apiKey.isEmpty() || channelId.trimmed().isEmpty()) {
        return ids;
    }

    QNetworkAccessManager net;
    QString pageToken;
    while (true) {
        QUrl url("https://www.googleapis.com/youtube/v3/subscriptions");
        QUrlQuery query;
        query.addQueryItem("part", "snippet");
        query.addQueryItem("channelId", channelId.trimmed());
        query.addQueryItem("maxResults", "50");
        query.addQueryItem("key", apiKey);
        if (!pageToken.isEmpty()) {
            query.addQueryItem("pageToken", pageToken);
        }
        url.setQuery(query);

        QNetworkRequest req(url);
        QNetworkReply* reply = net.get(req);

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        timer.start(20000);
        loop.exec();

        if (!reply->isFinished()) {
            reply->abort();
            reply->deleteLater();
            break;
        }

        const QByteArray payload = reply->readAll();
        const bool ok = reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        if (!ok) {
            break;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(payload);
        const QJsonObject root = doc.object();
        const QJsonArray items = root.value("items").toArray();
        for (const QJsonValue& v : items) {
            const QJsonObject item = v.toObject();
            const QJsonObject snippet = item.value("snippet").toObject();
            const QJsonObject resourceId = snippet.value("resourceId").toObject();
            const QString subChannelId = resourceId.value("channelId").toString();
            if (!subChannelId.isEmpty()) {
                ids << subChannelId;
            }
        }

        pageToken = root.value("nextPageToken").toString();
        if (pageToken.isEmpty()) {
            break;
        }
    }

    ids.removeDuplicates();
    return ids;
}

void MainWindow::addChannel() {
    const QString rawInput = m_channelIdEdit->text().trimmed();
    ChannelSubscription sub = readChannelForm();
    if (rawInput.isEmpty()) {
        appendLog(tr("Monitor target is empty."));
        return;
    }
    if (sub.channelId.isEmpty()) {
        appendLog(tr("Could not resolve monitor target. Enter UC..., channel URL, or @handle."));
        return;
    }
    if (sub.presetName.isEmpty()) {
        appendLog(tr("Preset is not selected."));
        return;
    }
    if (sub.channelName.trimmed().isEmpty()) {
        sub.channelName = fetchChannelNameById(sub.channelId);
    }
    if (sub.channelName.trimmed().isEmpty()) {
        sub.channelName = sub.channelId;
    }
    m_channelsById.insert(sub.channelId, sub);
    m_monitor.addChannel(sub);

    const int row = m_channelTable->rowCount();
    m_updatingChannelTable = true;
    m_channelTable->insertRow(row);
    m_channelTable->setItem(row, 0, new QTableWidgetItem(sub.channelId));
    m_channelTable->setItem(row, 1, new QTableWidgetItem(sub.channelName));
    m_channelTable->setItem(row, 2, new QTableWidgetItem(sub.presetName));
    m_channelTable->setItem(row, 3, new QTableWidgetItem(sub.outputPath));
    auto* shortsItem = new QTableWidgetItem();
    shortsItem->setFlags(shortsItem->flags() | Qt::ItemIsUserCheckable);
    shortsItem->setCheckState(sub.saveShorts ? Qt::Checked : Qt::Unchecked);
    m_channelTable->setItem(row, 4, shortsItem);
    auto* liveItem = new QTableWidgetItem();
    liveItem->setFlags(liveItem->flags() | Qt::ItemIsUserCheckable);
    liveItem->setCheckState(sub.saveLive ? Qt::Checked : Qt::Unchecked);
    m_channelTable->setItem(row, 5, liveItem);
    m_updatingChannelTable = false;

    m_channelIdEdit->clear();
    applyChannelTableFilter();
    saveSettings();
}

void MainWindow::importSubscriptionsFromChannel() {
    const QString sourceInput = m_importSourceChannelIdEdit->text().trimmed();
    if (sourceInput.isEmpty()) {
        appendLog(tr("Import source is empty."));
        return;
    }
    if (m_apiKeyEdit->text().trimmed().isEmpty()) {
        appendLog(tr("API key is empty. Subscription import requires API key."));
        return;
    }
    const QString sourceChannelId = resolveChannelIdInput(sourceInput);
    if (sourceChannelId.isEmpty()) {
        appendLog(tr("Could not resolve import source to channel ID. Check input and API key."));
        return;
    }
    const QString presetName = m_channelPresetCombo ? m_channelPresetCombo->currentText().trimmed() : QString();
    if (presetName.isEmpty()) {
        appendLog(tr("Preset is not selected."));
        return;
    }

    appendLog(tr("Fetching subscriptions for %1 ...").arg(sourceChannelId));
    const QStringList ids = fetchSubscriptionsByChannelId(sourceChannelId);
    if (ids.isEmpty()) {
        appendLog(tr("No subscriptions imported (none found or request failed)."));
        return;
    }
    const QHash<QString, QString> channelNames = fetchChannelNamesByIds(ids);

    int imported = 0;
    for (const QString& id : ids) {
        if (m_channelsById.contains(id)) {
            continue;
        }
        ChannelSubscription sub;
        sub.channelId = id;
        sub.channelName = channelNames.value(id, id);
        sub.outputPath = m_channelOutputDirEdit->text().trimmed();
        sub.presetName = presetName;
        sub.format = selectedFormatText();
        sub.extraArgs = collectDownloadArgs();
        sub.saveShorts = m_channelSaveShortsCheck->isChecked();
        sub.saveLive = m_channelSaveLiveCheck->isChecked();

        m_channelsById.insert(sub.channelId, sub);
        m_monitor.addChannel(sub);

        const int row = m_channelTable->rowCount();
        m_updatingChannelTable = true;
        m_channelTable->insertRow(row);
        m_channelTable->setItem(row, 0, new QTableWidgetItem(sub.channelId));
        m_channelTable->setItem(row, 1, new QTableWidgetItem(sub.channelName));
        m_channelTable->setItem(row, 2, new QTableWidgetItem(sub.presetName));
        m_channelTable->setItem(row, 3, new QTableWidgetItem(sub.outputPath));
        auto* shortsItem = new QTableWidgetItem();
        shortsItem->setFlags(shortsItem->flags() | Qt::ItemIsUserCheckable);
        shortsItem->setCheckState(sub.saveShorts ? Qt::Checked : Qt::Unchecked);
        m_channelTable->setItem(row, 4, shortsItem);
        auto* liveItem = new QTableWidgetItem();
        liveItem->setFlags(liveItem->flags() | Qt::ItemIsUserCheckable);
        liveItem->setCheckState(sub.saveLive ? Qt::Checked : Qt::Unchecked);
        m_channelTable->setItem(row, 5, liveItem);
        m_updatingChannelTable = false;
        ++imported;
    }

    applyChannelTableFilter();
    saveSettings();
    appendLog(tr("Imported %1 channels from subscriptions.").arg(imported));
}

void MainWindow::removeSelectedChannel() {
    const auto selected = m_channelTable->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        return;
    }
    const int row = selected.first().row();
    const QString channelId = m_channelTable->item(row, 0)->text();
    m_monitor.removeChannel(channelId);
    m_channelsById.remove(channelId);
    m_channelTable->removeRow(row);
    applyChannelTableFilter();
    saveSettings();
}

void MainWindow::applyMonitorFiltersToAllChannels() {
    const bool saveShorts = m_monitorSaveShortsAllCheck->isChecked();
    const bool saveLive = m_monitorSaveLiveAllCheck->isChecked();
    const QString presetName = m_channelPresetCombo ? m_channelPresetCombo->currentText().trimmed() : QString();
    const QString outputPath = m_channelOutputDirEdit ? m_channelOutputDirEdit->text().trimmed() : QString();
    m_channelSaveShortsCheck->setChecked(saveShorts);
    m_channelSaveLiveCheck->setChecked(saveLive);

    m_updatingChannelTable = true;
    for (int row = 0; row < m_channelTable->rowCount(); ++row) {
        const QString channelId = m_channelTable->item(row, 0) ? m_channelTable->item(row, 0)->text() : QString();
        if (channelId.isEmpty() || !m_channelsById.contains(channelId)) {
            continue;
        }
        auto& sub = m_channelsById[channelId];
        if (!presetName.isEmpty()) {
            sub.presetName = presetName;
        }
        if (!outputPath.isEmpty()) {
            sub.outputPath = outputPath;
        }
        sub.saveShorts = saveShorts;
        sub.saveLive = saveLive;
        m_monitor.addChannel(sub);

        if (m_channelTable->item(row, 2) && !sub.presetName.isEmpty()) {
            m_channelTable->item(row, 2)->setText(sub.presetName);
        }
        if (m_channelTable->item(row, 3) && !sub.outputPath.isEmpty()) {
            m_channelTable->item(row, 3)->setText(sub.outputPath);
        }
        if (m_channelTable->item(row, 4)) {
            m_channelTable->item(row, 4)->setCheckState(saveShorts ? Qt::Checked : Qt::Unchecked);
        }
        if (m_channelTable->item(row, 5)) {
            m_channelTable->item(row, 5)->setCheckState(saveLive ? Qt::Checked : Qt::Unchecked);
        }
    }
    m_updatingChannelTable = false;
    saveSettings();
}

void MainWindow::onChannelTableItemChanged(QTableWidgetItem* item) {
    if (m_updatingChannelTable || !item) {
        return;
    }
    const int row = item->row();
    const int col = item->column();
    if (col != 2 && col != 3 && col != 4 && col != 5) {
        return;
    }
    const QString channelId = m_channelTable->item(row, 0) ? m_channelTable->item(row, 0)->text() : QString();
    if (channelId.isEmpty() || !m_channelsById.contains(channelId)) {
        return;
    }
    auto& sub = m_channelsById[channelId];
    if (col == 2) {
        sub.presetName = item->text().trimmed();
    } else if (col == 3) {
        sub.outputPath = item->text().trimmed();
    } else if (col == 4) {
        sub.saveShorts = (item->checkState() == Qt::Checked);
    } else if (col == 5) {
        sub.saveLive = (item->checkState() == Qt::Checked);
    }
    m_monitor.addChannel(sub);
    saveSettings();
}

void MainWindow::applyChannelTableFilter() {
    if (!m_channelTable) {
        return;
    }
    const QString needle = m_channelSearchEdit ? m_channelSearchEdit->text().trimmed().toLower() : QString();
    for (int row = 0; row < m_channelTable->rowCount(); ++row) {
        const QString id = m_channelTable->item(row, 0) ? m_channelTable->item(row, 0)->text().toLower() : QString();
        const QString name = m_channelTable->item(row, 1) ? m_channelTable->item(row, 1)->text().toLower() : QString();
        const bool visible = needle.isEmpty() || id.contains(needle) || name.contains(needle);
        m_channelTable->setRowHidden(row, !visible);
    }
}

void MainWindow::toggleMonitor() {
    m_monitor.setRssHubBaseUrl(m_rssHubBaseUrlEdit->text().trimmed());
    m_monitor.setApiKey(m_apiKeyEdit->text().trimmed());
    m_monitor.setPollingIntervalMs(m_pollingSecSpin->value() * 1000);
    if (m_monitor.isRunning()) {
        m_monitor.stop();
        m_monitorToggleButton->setText(tr("Start Monitor"));
    } else {
        m_monitor.start();
        if (m_monitor.isRunning()) {
            m_monitorToggleButton->setText(tr("Stop Monitor"));
        }
    }
    saveSettings();
}

void MainWindow::onLanguageChanged(int index) {
    Q_UNUSED(index)
    saveSettings();
}

void MainWindow::applyLanguage() {
    saveSettings();

    const QString lang = m_languageCombo->currentData().toString();
    QTranslator* translator = qApp->findChild<QTranslator*>("appTranslator");
    if (!translator) {
        translator = new QTranslator(qApp);
        translator->setObjectName("appTranslator");
    }

    qApp->removeTranslator(translator);
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString fileName = QString("qtdlp_%1.qm").arg(lang);
    const QString i18nPath = QDir(appDir).filePath(QString("i18n/%1").arg(fileName));
    const QString localPath = QDir(appDir).filePath(fileName);
    if (translator->load(i18nPath) || translator->load(localPath)) {
        qApp->installTranslator(translator);
    }

    QTimer::singleShot(0, this, &MainWindow::rebuildUiForLanguageChange);
}

void MainWindow::rebuildUiForLanguageChange() {
    const bool monitorWasRunning = m_monitor.isRunning();
    if (monitorWasRunning) {
        m_monitor.stop();
    }

    const QList<ChannelSubscription> existingChannels = m_monitor.channels();
    for (const ChannelSubscription& sub : existingChannels) {
        m_monitor.removeChannel(sub.channelId);
    }
    m_channelsById.clear();

    QObject::disconnect(&m_taskManager, nullptr, this, nullptr);
    QObject::disconnect(&m_monitor, nullptr, this, nullptr);

    QWidget* oldCentral = centralWidget();
    if (oldCentral) {
        oldCentral->deleteLater();
    }

    setupUi();
    setupConnections();
    applyStyle();
    loadSettings();

    if (monitorWasRunning) {
        m_monitor.setRssHubBaseUrl(m_rssHubBaseUrlEdit->text().trimmed());
        m_monitor.setApiKey(m_apiKeyEdit->text().trimmed());
        m_monitor.setPollingIntervalMs(m_pollingSecSpin->value() * 1000);
        m_monitor.start();
        if (m_monitor.isRunning()) {
            m_monitorToggleButton->setText(tr("Stop Monitor"));
        }
    }
}

void MainWindow::checkYtDlpUpdate() {
    const QString ytDlpPath = m_ytDlpPathEdit->text().trimmed().isEmpty() ? "yt-dlp" : m_ytDlpPathEdit->text().trimmed();
    appendLog(tr("Checking yt-dlp updates..."));

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONUTF8", "1");
    env.insert("PYTHONIOENCODING", "utf-8");
    proc.setProcessEnvironment(env);
    proc.start(ytDlpPath, {"-U"});
    if (!proc.waitForStarted(3000)) {
        appendLog(tr("Failed to start yt-dlp. Check the path."));
        return;
    }
    if (!proc.waitForFinished(120000)) {
        proc.kill();
        appendLog(tr("yt-dlp update check timed out."));
        return;
    }

    const QString output = QString::fromUtf8(proc.readAllStandardOutput()) +
                           QString::fromUtf8(proc.readAllStandardError());
    for (const QString& line : output.split('\n', Qt::SkipEmptyParts)) {
        appendLog(QString("[yt-dlp] %1").arg(line.trimmed()));
    }
}

void MainWindow::onNewVideoDetected(const QString& channelId, const QString& videoId, bool isShort, bool isLive) {
    if (!m_channelsById.contains(channelId)) {
        return;
    }
    const ChannelSubscription sub = m_channelsById.value(channelId);
    if (isShort && !sub.saveShorts) {
        appendLog(tr("Skipped by channel filter (shorts disabled): %1 / %2").arg(channelId, videoId));
        return;
    }
    if (isLive && !sub.saveLive) {
        appendLog(tr("Skipped by channel filter (live disabled): %1 / %2").arg(channelId, videoId));
        return;
    }

    QString taskFormat = sub.format;
    QStringList args = sub.extraArgs;
    const QJsonObject preset = findDownloadPreset(sub.presetName);
    if (!preset.isEmpty()) {
        taskFormat = normalizedFormatText(preset.value("format").toString(), normalizedFormatText(sub.format));
        args = collectDownloadArgsFromPreset(preset);
    } else if (!sub.presetName.trimmed().isEmpty()) {
        appendLog(tr("Preset not found. Using stored fallback args: %1").arg(sub.presetName));
    }
    taskFormat = normalizedFormatText(taskFormat);
    const QString videoUrl = QString("https://www.youtube.com/watch?v=%1").arg(videoId);
    const DownloadTask task = DownloadTask::create(videoUrl, sub.outputPath, taskFormat, args, true);
    m_tasksById.insert(task.id, task);
    warnIfOutputPathMayFailForLargeFiles(task.outputPath, tr("monitor download"));
    m_taskManager.enqueue(task);
}

void MainWindow::warnIfOutputPathMayFailForLargeFiles(const QString& outputPath, const QString& context) {
    const QString trimmed = outputPath.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    const QStorageInfo storage(trimmed);
    if (!storage.isValid() || !storage.isReady()) {
        return;
    }
    const QString fsType = QString::fromLatin1(storage.fileSystemType()).trimmed().toUpper();
    if (!(fsType.contains("FAT32") || fsType == "FAT")) {
        return;
    }
    const QString rootKey = storage.rootPath().trimmed().toUpper();
    if (rootKey.isEmpty() || m_warnedStorageRoots.contains(rootKey)) {
        return;
    }
    m_warnedStorageRoots.insert(rootKey);
    appendLog(tr("Warning (%1): output storage '%2' uses %3. Large videos can fail at 4GB limit and leave .part files. "
                 "Use NTFS/exFAT output path.")
                  .arg(context, storage.rootPath(), fsType));
}

void MainWindow::appendLargeFileHintForTaskOutput(const QString& taskId, const QString& line) {
    if (taskId.trimmed().isEmpty() || m_largeFileHintShownTaskIds.contains(taskId)) {
        return;
    }
    const QString lower = line.toLower();
    const bool looksLikeLargeFileError =
        lower.contains("file too large") ||
        lower.contains("no space left on device") ||
        lower.contains("requested file size exceeds") ||
        lower.contains("there is not enough space on the disk");
    if (!looksLikeLargeFileError) {
        return;
    }
    m_largeFileHintShownTaskIds.insert(taskId);
    appendLog(tr("Hint for %1: merge/download failed due to file size or disk space. "
                 "Check free space, avoid FAT32 (4GB limit), and if needed disable 'Write info json'.")
                  .arg(taskId));
}

void MainWindow::appendLog(const QString& line) {
    const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    m_logEdit->appendPlainText(QString("[%1] %2").arg(stamp, line));
}

void MainWindow::closeEvent(QCloseEvent* event) {
    saveSettings();
    QMainWindow::closeEvent(event);
}

