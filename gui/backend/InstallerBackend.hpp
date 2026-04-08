#ifndef CACHYOS_GUI_INSTALLER_BACKEND_HPP
#define CACHYOS_GUI_INSTALLER_BACKEND_HPP

#include "InstallWorker.hpp"
#include "KeyedListModel.hpp"
#include "LogModel.hpp"
#include "PackageModel.hpp"
#include "PartitionEditor.hpp"

// import instlib
#include "cachyos/installer_config.hpp"

// import gucc
#include "gucc/keyboard.hpp"

#include <cstdint>  // for uint8_t, uint64_t
#include <memory>   // for unique_ptr, shared_ptr
#include <string>   // for string
#include <vector>   // for vector

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration>

// Owns the one InstallerConfig the wizard fills in. The pages write its fields,
// the Review page shows what validate_headless_config and
// headless_strategy_from_config say about it, and Install hands it to
// run_from_config, so the GUI installs exactly what the headless CLI would.
class InstallerBackend final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged)
    Q_PROPERTY(bool canGoNext READ canGoNext NOTIFY navigationChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY navigationChanged)
    // Off hides kernel, shell, server mode, root password and Replace/Manual, and resets them.
    Q_PROPERTY(bool advanced READ advanced WRITE setAdvanced NOTIFY advancedChanged)

    Q_PROPERTY(bool isUefi READ isUefi NOTIFY systemChanged)
    Q_PROPERTY(QVariantList bootloaderOptions READ bootloaderOptions NOTIFY systemChanged)
    Q_PROPERTY(QVariantList requirements READ requirements NOTIFY requirementsChanged)
    Q_PROPERTY(bool checkingRequirements READ checkingRequirements NOTIFY requirementsChanged)

    Q_PROPERTY(QStringList filesystemList READ filesystemList CONSTANT)
    Q_PROPERTY(QStringList kernelList READ kernelList CONSTANT)
    Q_PROPERTY(QStringList desktopList READ desktopList CONSTANT)
    Q_PROPERTY(QStringList shellList READ shellList CONSTANT)
    Q_PROPERTY(KeyedListModel* locales READ locales CONSTANT)
    Q_PROPERTY(KeyedListModel* timezoneRegions READ timezoneRegions CONSTANT)
    Q_PROPERTY(KeyedListModel* keymaps READ keymaps CONSTANT)
    Q_PROPERTY(KeyedListModel* keyboardModels READ keyboardModels CONSTANT)
    // Follows keymap.
    Q_PROPERTY(KeyedListModel* keyboardVariants READ keyboardVariants CONSTANT)
    Q_PROPERTY(bool loadingLists READ loadingLists NOTIFY loadingListsChanged)
    Q_PROPERTY(QVariantList serverProfiles READ serverProfiles NOTIFY serverProfilesChanged)

    // InstallerConfig fields
    Q_PROPERTY(QString locale READ locale WRITE setLocale NOTIFY localeChanged)
    // Empty follows locale.
    Q_PROPERTY(QString formatsLocale READ formatsLocale WRITE setFormatsLocale NOTIFY localeChanged)
    Q_PROPERTY(QString timezone READ timezone WRITE setTimezone NOTIFY localeChanged)
    Q_PROPERTY(QString keymap READ keymap WRITE setKeymap NOTIFY keyboardChanged)
    Q_PROPERTY(QString keyboardModel READ keyboardModel WRITE setKeyboardModel NOTIFY keyboardChanged)
    Q_PROPERTY(QString keyboardVariant READ keyboardVariant WRITE setKeyboardVariant NOTIFY keyboardChanged)
    Q_PROPERTY(QString bootloader READ bootloader WRITE setBootloader NOTIFY bootloaderChanged)
    Q_PROPERTY(QString kernel READ kernel WRITE setKernel NOTIFY desktopChanged)
    Q_PROPERTY(QString desktop READ desktop WRITE setDesktop NOTIFY desktopChanged)
    Q_PROPERTY(bool serverMode READ serverMode WRITE setServerMode NOTIFY desktopChanged)
    Q_PROPERTY(QString serverProfile READ serverProfile WRITE setServerProfile NOTIFY desktopChanged)
    Q_PROPERTY(QString sshKey READ sshKey WRITE setSshKey NOTIFY desktopChanged)
    Q_PROPERTY(QStringList excludedPackages READ excludedPackages WRITE setExcludedPackages NOTIFY desktopChanged)
    Q_PROPERTY(QString hostname READ hostname WRITE setHostname NOTIFY accountChanged)
    Q_PROPERTY(QString fullName READ fullName WRITE setFullName NOTIFY accountChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY accountChanged)
    Q_PROPERTY(QString userPassword READ userPassword WRITE setUserPassword NOTIFY accountChanged)
    // Empty leaves root_pass unset, which reuses the user password.
    Q_PROPERTY(QString rootPassword READ rootPassword WRITE setRootPassword NOTIFY accountChanged)
    Q_PROPERTY(QString shell READ shell WRITE setShell NOTIFY accountChanged)
    Q_PROPERTY(bool autologin READ autologin WRITE setAutologin NOTIFY accountChanged)
    // the installer-lib validators the summary applies, per field as it is typed; "" = valid
    Q_PROPERTY(QString fullNameError READ fullNameError NOTIFY accountChanged)
    Q_PROPERTY(QString usernameError READ usernameError NOTIFY accountChanged)
    Q_PROPERTY(QString hostnameError READ hostnameError NOTIFY accountChanged)
    Q_PROPERTY(QString userPasswordError READ userPasswordError NOTIFY accountChanged)
    Q_PROPERTY(QString rootPasswordError READ rootPasswordError NOTIFY accountChanged)
    Q_PROPERTY(bool carryNetwork READ carryNetwork WRITE setCarryNetwork NOTIFY optionsChanged)

    Q_PROPERTY(PartitionEditor* partitioning READ partitioning CONSTANT)
    Q_PROPERTY(PackageModel* packages READ packages CONSTANT)
    Q_PROPERTY(LogModel* log READ log CONSTANT)

    // {title, page, lines} sections; `page` is the step goToStep edits it on.
    Q_PROPERTY(QVariantList summary READ summary NOTIFY summaryChanged)
    Q_PROPERTY(QStringList configErrors READ configErrors NOTIFY validationChanged)
    Q_PROPERTY(bool validating READ validating NOTIFY validationChanged)
    Q_PROPERTY(bool configValid READ configValid NOTIFY validationChanged)

    Q_PROPERTY(InstallState installState READ installState NOTIFY installStateChanged)
    Q_PROPERTY(bool isInstalling READ isInstalling NOTIFY installStateChanged)
    Q_PROPERTY(double installProgress READ installProgress NOTIFY installProgressChanged)
    Q_PROPERTY(QString installStatus READ installStatus NOTIFY installProgressChanged)
    Q_PROPERTY(QString lastLogLine READ lastLogLine NOTIFY lastLogLineChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY installStateChanged)

 public:
    enum class Page : std::uint8_t {
        Welcome,
        Region,
        Disk,
        Desktop,
        Software,
        Account,
        Review,
        Install,
        Finished,
    };
    Q_ENUM(Page)

    enum class InstallState : std::uint8_t {
        Idle,
        Running,
        Cancelling,
        Succeeded,
        Failed,
        Cancelled,
    };
    Q_ENUM(InstallState)

    explicit InstallerBackend(QObject* parent = nullptr);
    // Cancels the session and joins the worker.
    ~InstallerBackend() override;

    [[nodiscard]] int currentPage() const { return static_cast<int>(m_page); }
    // Steps up to Review; Install is entered by startInstallation.
    void setCurrentPage(int page);
    [[nodiscard]] bool canGoNext() const;
    [[nodiscard]] bool canGoBack() const;
    [[nodiscard]] bool advanced() const { return m_advanced; }
    void setAdvanced(bool advanced);

    [[nodiscard]] bool isUefi() const { return m_isUefi; }
    // {key, label, description}; BIOS offers grub and limine only.
    [[nodiscard]] QVariantList bootloaderOptions() const;
    [[nodiscard]] QVariantList requirements() const { return m_requirements; }
    [[nodiscard]] bool checkingRequirements() const { return m_checkingRequirements; }

    [[nodiscard]] static QStringList filesystemList();
    [[nodiscard]] static QStringList kernelList();
    [[nodiscard]] static QStringList desktopList();
    [[nodiscard]] static QStringList shellList();
    [[nodiscard]] KeyedListModel* locales() { return &m_locales; }
    [[nodiscard]] KeyedListModel* timezoneRegions() { return &m_timezoneRegions; }
    [[nodiscard]] KeyedListModel* keymaps() { return &m_keymaps; }
    [[nodiscard]] KeyedListModel* keyboardModels() { return &m_keyboardModels; }
    [[nodiscard]] KeyedListModel* keyboardVariants() { return &m_keyboardVariants; }
    [[nodiscard]] bool loadingLists() const { return m_loadingLists; }
    [[nodiscard]] QVariantList serverProfiles() const { return m_serverProfiles; }
    // Zone names below @p region: timezone = region + "/" + zone.
    Q_INVOKABLE [[nodiscard]] QStringList zonesForRegion(const QString& region) const { return m_zones.value(region); }

    [[nodiscard]] QString locale() const { return text(m_config.locale); }
    void setLocale(const QString& value) { setText(m_config.locale, value, &InstallerBackend::localeChanged); }
    [[nodiscard]] QString formatsLocale() const { return text(m_config.formats_locale); }
    void setFormatsLocale(const QString& value) { setText(m_config.formats_locale, value, &InstallerBackend::localeChanged); }
    [[nodiscard]] QString timezone() const { return text(m_config.timezone); }
    void setTimezone(const QString& value) { setText(m_config.timezone, value, &InstallerBackend::localeChanged); }
    [[nodiscard]] QString keymap() const { return text(m_config.xkbmap); }
    void setKeymap(const QString& value);
    [[nodiscard]] QString keyboardModel() const { return text(m_config.xkb_model); }
    void setKeyboardModel(const QString& value) { setText(m_config.xkb_model, value, &InstallerBackend::keyboardChanged); }
    [[nodiscard]] QString keyboardVariant() const { return text(m_config.xkb_variant); }
    void setKeyboardVariant(const QString& value) { setText(m_config.xkb_variant, value, &InstallerBackend::keyboardChanged); }
    [[nodiscard]] QString bootloader() const { return text(m_config.bootloader); }
    // Refuses a bootloader the firmware is not offered.
    void setBootloader(const QString& value);
    [[nodiscard]] QString kernel() const { return text(m_config.kernel); }
    void setKernel(const QString& value);
    [[nodiscard]] QString desktop() const { return text(m_config.desktop); }
    void setDesktop(const QString& value);
    [[nodiscard]] bool serverMode() const { return m_config.server_profile.has_value(); }
    void setServerMode(bool value);
    [[nodiscard]] QString serverProfile() const { return text(m_config.server_profile); }
    void setServerProfile(const QString& value);
    [[nodiscard]] QString sshKey() const;
    void setSshKey(const QString& value);
    [[nodiscard]] QStringList excludedPackages() const;
    void setExcludedPackages(const QStringList& value);
    [[nodiscard]] QString hostname() const { return text(m_config.hostname); }
    void setHostname(const QString& value) { setText(m_config.hostname, value, &InstallerBackend::accountChanged); }
    [[nodiscard]] QString username() const { return text(m_config.user_name); }
    [[nodiscard]] QString fullName() const { return text(m_config.user_full_name); }
    // Also suggests the login, as Calamares, until the user types one.
    void setFullName(const QString& value);
    void setUsername(const QString& value);
    [[nodiscard]] QString userPassword() const { return text(m_config.user_pass); }
    void setUserPassword(const QString& value) { setText(m_config.user_pass, value, &InstallerBackend::accountChanged); }
    [[nodiscard]] QString rootPassword() const { return text(m_config.root_pass); }
    [[nodiscard]] QString fullNameError() const;
    [[nodiscard]] QString usernameError() const;
    [[nodiscard]] QString hostnameError() const;
    [[nodiscard]] QString userPasswordError() const;
    [[nodiscard]] QString rootPasswordError() const;
    void setRootPassword(const QString& value);
    [[nodiscard]] QString shell() const { return text(m_config.user_shell); }
    void setShell(const QString& value);
    [[nodiscard]] bool autologin() const { return m_config.autologin; }
    void setAutologin(bool value) { setFlag(m_config.autologin, value, &InstallerBackend::accountChanged); }
    [[nodiscard]] bool carryNetwork() const { return m_config.carry_network; }
    void setCarryNetwork(bool value) { setFlag(m_config.carry_network, value, &InstallerBackend::optionsChanged); }

    [[nodiscard]] PartitionEditor* partitioning() { return &m_partitioning; }
    [[nodiscard]] PackageModel* packages() { return &m_packages; }
    [[nodiscard]] LogModel* log() { return &m_log; }

    [[nodiscard]] QVariantList summary() const { return m_summary; }
    [[nodiscard]] QStringList configErrors() const { return m_configErrors; }
    [[nodiscard]] bool validating() const { return m_validating; }
    [[nodiscard]] bool configValid() const { return m_configValid; }

    [[nodiscard]] InstallState installState() const { return m_installState; }
    [[nodiscard]] bool isInstalling() const { return m_installState == InstallState::Running || m_installState == InstallState::Cancelling; }
    [[nodiscard]] double installProgress() const { return m_installProgress; }
    [[nodiscard]] QString installStatus() const { return m_installStatus; }
    [[nodiscard]] QString lastLogLine() const { return m_lastLogLine; }
    [[nodiscard]] QString errorMessage() const { return m_errorMessage; }

    // Back to an earlier step only, e.g. Review's "Change" links or a retry after Failed/Cancelled.
    Q_INVOKABLE void goToStep(int page);
    Q_INVOKABLE void refreshRequirements();
    // The desktop's own package list, for picking excluded_packages; answered by desktopPackagesReady.
    Q_INVOKABLE void fetchDesktopPackages(const QString& desktop);
    Q_INVOKABLE void startInstallation();
    Q_INVOKABLE void cancelInstallation();
    // Off the GUI thread; rebootFailed when systemctl fails. No-op in dev builds.
    Q_INVOKABLE void reboot();

 signals:
    void currentPageChanged();
    void navigationChanged();
    void advancedChanged();
    void systemChanged();
    void requirementsChanged();
    void loadingListsChanged();
    void serverProfilesChanged();
    void localeChanged();
    void keyboardChanged();
    void bootloaderChanged();
    void desktopChanged();
    void accountChanged();
    void optionsChanged();
    void summaryChanged();
    void validationChanged();
    void installStateChanged();
    void installProgressChanged();
    void lastLogLineChanged();
    void desktopPackagesReady(const QString& desktop, const QStringList& packages);
    void rebootFailed();

 private:
    using Signal = void (InstallerBackend::*)();

    [[nodiscard]] static QString text(const std::optional<std::string>& field);
    [[nodiscard]] auto buildSummary() const -> QVariantList;
    auto setText(std::optional<std::string>& field, const QString& value, Signal changed) -> bool;
    void setFlag(bool& field, bool value, Signal changed);
    // Emits @p changed and schedules the summary/validation refresh.
    void notify(Signal changed);
    void scheduleRefresh();
    void refresh();
    void resetAdvanced();
    void showPage(Page page);
    void validate();
    void loadLists();
    void fillKeyboardVariants();
    void loadNetinstallGroups();
    void syncPackageSelection();
    void loadServerProfiles();
    void drainFeed();
    void onInstallFinished();
    void setInstallState(InstallState state);

    cachyos::installer::InstallerConfig m_config;
    PartitionEditor m_partitioning;
    PackageModel m_packages;
    LogModel m_log;

    Page m_page{Page::Welcome};
    bool m_advanced{};
    bool m_isUefi{};

    QVariantList m_requirements;
    bool m_requirementsMet{};
    bool m_checkingRequirements{};

    KeyedListModel m_locales;
    KeyedListModel m_timezoneRegions;
    KeyedListModel m_keymaps;
    KeyedListModel m_keyboardModels;
    KeyedListModel m_keyboardVariants;
    QHash<QString, QStringList> m_zones;
    std::vector<gucc::keyboard::XkbVariant> m_xkbVariants;
    bool m_loadingLists{true};

    QVariantList m_serverProfiles;
    // what turning server mode on picks
    std::string m_defaultServerProfile;
    bool m_customLogin{};

    // coalesces every edit of one event-loop pass into one summary/validation pass
    QTimer m_refreshTimer;
    QVariantList m_summary;
    QStringList m_configErrors;
    bool m_validating{};
    bool m_configValid{};
    std::uint64_t m_validationGeneration{};

    // net-profiles fetches share an unsynchronised cache, so they run one at a time
    QThreadPool m_netProfiles;

    std::shared_ptr<InstallFeed> m_feed;
    std::unique_ptr<InstallWorker> m_worker;
    QTimer m_drainTimer;
    InstallState m_installState{InstallState::Idle};
    double m_installProgress{};
    QString m_installStatus;
    QString m_lastLogLine;
    QString m_errorMessage;
};

#endif  // CACHYOS_GUI_INSTALLER_BACKEND_HPP
