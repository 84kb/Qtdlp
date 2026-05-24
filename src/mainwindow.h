#pragma once

#include "channelmonitor.h"
#include "taskmanager.h"

#include <QHash>
#include <QMainWindow>
#include <QSet>

class QComboBox;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;
class QPushButton;
class QTabWidget;
class QJsonObject;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

private slots:
    void browseYtDlpPath();
    void browseOutputDir();
    void browseChannelOutputDir();
    void browseCookiesFile();
    void browseDownloadArchiveFile();
    void addTask();
    void stopSelectedTask();
    void stopAllTasks();
    void addChannel();
    void removeSelectedChannel();
    void importSubscriptionsFromChannel();
    void applyMonitorFiltersToAllChannels();
    void onChannelTableItemChanged(QTableWidgetItem* item);
    void toggleMonitor();
    void onLanguageChanged(int index);
    void applyLanguage();
    void checkYtDlpUpdate();
    void addCatalogArg();
    void removeSelectedCatalogArg();
    void saveDownloadPreset();
    void applySelectedPreset();
    void deleteSelectedPreset();
    void exportSelectedPreset();
    void importPresetFromFile();
    void importArgsToGui();
    void updateArgsPreview();
    void openOutputTemplateBuilder();

    void onTaskQueued(const QString& taskId, const DownloadTask& task);
    void onTaskStarted(const QString& taskId);
    void onTaskOutput(const QString& taskId, const QString& line);
    void onTaskFinished(const QString& taskId, int exitCode, bool normalExit);
    void onRunningCountChanged(int running, int queued);
    void onNewVideoDetected(const QString& channelId, const QString& videoId, bool isShort, bool isLive);
    void applyChannelTableFilter();
    void appendLog(const QString& line);

private:
    void closeEvent(QCloseEvent* event) override;
    void setupUi();
    void setupConnections();
    void applyStyle();
    void loadSettings();
    void saveSettings();
    void reloadPresetList();
    QJsonObject buildDownloadPreset() const;
    void applyDownloadPreset(const QJsonObject& preset);
    QJsonObject findDownloadPreset(const QString& presetName) const;
    QStringList collectDownloadArgsFromPreset(const QJsonObject& preset) const;
    QString resolveMonitorTargetInput(const QString& input) const;
    QString resolveChannelIdInput(const QString& input) const;
    QString fetchChannelNameById(const QString& channelId) const;
    QHash<QString, QString> fetchChannelNamesByIds(const QStringList& channelIds) const;
    QStringList parseExtraArgs(const QString& text) const;
    QStringList fetchSubscriptionsByChannelId(const QString& channelId) const;
    QStringList collectDownloadArgs() const;
    QString selectedFormatText() const;
    int findTaskRow(const QString& taskId) const;
    ChannelSubscription readChannelForm() const;
    void warnIfOutputPathMayFailForLargeFiles(const QString& outputPath, const QString& context);
    void appendLargeFileHintForTaskOutput(const QString& taskId, const QString& line);
    bool looksLikeRateLimit(const QString& line) const;
    void rebuildUiForLanguageChange();

    TaskManager m_taskManager;
    ChannelMonitor m_monitor;

    QLineEdit* m_ytDlpPathEdit = nullptr;
    QLineEdit* m_urlEdit = nullptr;
    QLineEdit* m_outputDirEdit = nullptr;
    QComboBox* m_formatCombo = nullptr;
    QSpinBox* m_parallelSpin = nullptr;
    QCheckBox* m_writeThumbnailCheck = nullptr;
    QCheckBox* m_embedMetadataCheck = nullptr;
    QCheckBox* m_writeSubsCheck = nullptr;
    QCheckBox* m_writeAutoSubsCheck = nullptr;
    QCheckBox* m_embedSubsCheck = nullptr;
    QCheckBox* m_noPlaylistCheck = nullptr;
    QCheckBox* m_ignoreErrorsCheck = nullptr;
    QCheckBox* m_noWarningsCheck = nullptr;
    QCheckBox* m_preferFreeFormatsCheck = nullptr;
    QCheckBox* m_noCheckCertificatesCheck = nullptr;
    QCheckBox* m_geoBypassCheck = nullptr;
    QCheckBox* m_liveFromStartCheck = nullptr;
    QCheckBox* m_writeInfoJsonCheck = nullptr;
    QCheckBox* m_forceOverwriteCheck = nullptr;
    QCheckBox* m_noMtimeCheck = nullptr;
    QCheckBox* m_embedThumbnailCheck = nullptr;
    QCheckBox* m_xattrsCheck = nullptr;
    QComboBox* m_subLangCombo = nullptr;
    QComboBox* m_subFormatCombo = nullptr;
    QComboBox* m_convertSubsCombo = nullptr;
    QComboBox* m_audioFormatCombo = nullptr;
    QComboBox* m_audioQualityCombo = nullptr;
    QComboBox* m_remuxVideoCombo = nullptr;
    QComboBox* m_recodeVideoCombo = nullptr;
    QComboBox* m_sponsorBlockCombo = nullptr;
    QComboBox* m_convertThumbnailsCombo = nullptr;
    QCheckBox* m_embedChaptersCheck = nullptr;
    QLineEdit* m_removeChaptersEdit = nullptr;
    QLineEdit* m_outputTemplateEdit = nullptr;
    QLineEdit* m_formatSortEdit = nullptr;
    QComboBox* m_rateLimitCombo = nullptr;
    QSpinBox* m_retriesSpin = nullptr;
    QSpinBox* m_fragmentRetriesSpin = nullptr;
    QSpinBox* m_concurrentFragmentsSpin = nullptr;
    QSpinBox* m_socketTimeoutSpin = nullptr;
    QCheckBox* m_retryOnRateLimitCheck = nullptr;
    QSpinBox* m_retryOnRateLimitDelaySpin = nullptr;
    QLineEdit* m_proxyEdit = nullptr;
    QLineEdit* m_cookiesFileEdit = nullptr;
    QComboBox* m_cookiesFromBrowserCombo = nullptr;
    QLineEdit* m_cookiesFromBrowserProfileEdit = nullptr;
    QLineEdit* m_sleepRequestsEdit = nullptr;
    QLineEdit* m_sleepIntervalEdit = nullptr;
    QLineEdit* m_maxSleepIntervalEdit = nullptr;
    QCheckBox* m_skipUnavailableFragmentsCheck = nullptr;
    QCheckBox* m_abortOnUnavailableFragmentCheck = nullptr;
    QLineEdit* m_userAgentEdit = nullptr;
    QLineEdit* m_matchTitleEdit = nullptr;
    QLineEdit* m_downloadArchiveEdit = nullptr;
    QSpinBox* m_playlistStartSpin = nullptr;
    QSpinBox* m_playlistEndSpin = nullptr;
    QLineEdit* m_playlistItemsEdit = nullptr;
    QSpinBox* m_maxDownloadsSpin = nullptr;
    QComboBox* m_catalogArgCombo = nullptr;
    QLineEdit* m_catalogValueEdit = nullptr;
    QPushButton* m_addCatalogArgButton = nullptr;
    QPushButton* m_removeCatalogArgButton = nullptr;
    QTableWidget* m_catalogArgsTable = nullptr;
    QLineEdit* m_argsPreviewEdit = nullptr;
    QPushButton* m_importArgsButton = nullptr;
    QTableWidget* m_taskTable = nullptr;
    QPlainTextEdit* m_logEdit = nullptr;
    QPushButton* m_startButton = nullptr;
    QPushButton* m_stopSelectedButton = nullptr;
    QPushButton* m_stopAllButton = nullptr;
    QComboBox* m_presetCombo = nullptr;
    QPushButton* m_savePresetButton = nullptr;
    QPushButton* m_applyPresetButton = nullptr;
    QPushButton* m_deletePresetButton = nullptr;
    QPushButton* m_exportPresetButton = nullptr;
    QPushButton* m_importPresetButton = nullptr;

    QLineEdit* m_apiKeyEdit = nullptr;
    QLineEdit* m_rssHubBaseUrlEdit = nullptr;
    QLineEdit* m_channelIdEdit = nullptr;
    QLineEdit* m_importSourceChannelIdEdit = nullptr;
    QLineEdit* m_channelSearchEdit = nullptr;
    QLineEdit* m_channelOutputDirEdit = nullptr;
    QComboBox* m_channelPresetCombo = nullptr;
    QCheckBox* m_channelSaveShortsCheck = nullptr;
    QCheckBox* m_channelSaveLiveCheck = nullptr;
    QCheckBox* m_monitorSaveShortsAllCheck = nullptr;
    QCheckBox* m_monitorSaveLiveAllCheck = nullptr;
    QPushButton* m_applyMonitorFiltersButton = nullptr;
    QPushButton* m_importSubscriptionsButton = nullptr;
    QSpinBox* m_pollingSecSpin = nullptr;
    QTableWidget* m_channelTable = nullptr;
    QPushButton* m_monitorToggleButton = nullptr;
    bool m_updatingChannelTable = false;

    QComboBox* m_languageCombo = nullptr;
    QPushButton* m_applyLanguageButton = nullptr;
    QPushButton* m_checkUpdateButton = nullptr;
    QHash<QString, ChannelSubscription> m_channelsById;
    QHash<QString, DownloadTask> m_tasksById;
    QSet<QString> m_warnedStorageRoots;
    QSet<QString> m_largeFileHintShownTaskIds;
    QSet<QString> m_rateLimitedTaskIds;
    bool m_loadingSettings = false;
};
