#include "InstallerBackend.hpp"
#include "Async.hpp"

// import instlib
#include "cachyos/headless_plan.hpp"
#include "cachyos/installer_data.hpp"
#include "cachyos/logging.hpp"
#include "cachyos/packages.hpp"
#include "cachyos/requirements.hpp"
#include "cachyos/system.hpp"
#include "cachyos/validators.hpp"

// import gucc
#include "gucc/io_utils.hpp"
#include "gucc/locale.hpp"
#include "gucc/package_list.hpp"
#include "gucc/timezone.hpp"

#include <algorithm>  // for ranges::all_of, ranges::contains, ranges::copy, ranges::sort
#include <iterator>   // for back_inserter
#include <ranges>     // for ranges::views
#include <utility>    // for move

#include <QLocale>

#include <spdlog/spdlog.h>

using namespace Qt::StringLiterals;
using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

using cachyos::installer::InstallerConfig;
using Row = KeyedListModel::Row;

// Calamares packagechooser_bootloader default
constexpr auto kDefaultBootloader = gucc::bootloader::BootloaderType::Limine;
// what the hidden advanced fields fall back to
constexpr auto kDefaultKernel = "linux-cachyos"sv;
constexpr auto kDefaultShell  = "/bin/bash"sv;

[[nodiscard]] auto requirements_bypassed() noexcept -> bool {
    // lets the UI be exercised on machines that fail the mandatory checks
    static const bool bypassed = qEnvironmentVariableIsSet("CACHYOS_INSTALLER_BYPASS_REQS");
    return bypassed;
}

template <std::ranges::input_range R>
[[nodiscard]] auto to_qstrings(R&& range) -> QStringList {
    return std::forward<R>(range) | std::ranges::views::transform([](std::string_view value) {
        return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
    }) | std::ranges::to<QStringList>();
}

[[nodiscard]] auto to_strings(const QStringList& list) -> std::vector<std::string> {
    return list | std::ranges::views::transform(&QString::toStdString) | std::ranges::to<std::vector<std::string>>();
}

// the same net-profiles sources run_from_config resolves packages from
[[nodiscard]] auto net_profile_info(const InstallerConfig& config) -> gucc::package::NetProfileInfo {
    auto ctx = cachyos::installer::installer_config_inputs(config).ctx;
#ifdef COS_DEV_NET_PROFILES
    ctx.net_profiles_fallback_url = COS_DEV_NET_PROFILES;
#endif
    return {
        .net_profs_url          = ctx.net_profiles_url,
        .net_profs_fallback_url = ctx.net_profiles_fallback_url,
        .net_profs_user_path    = ctx.net_profiles_user_path,
    };
}

// installer-lib reports lowercase fragments ("username is empty"); the form shows sentences
[[nodiscard]] auto field_error(const std::optional<std::string>& field, auto validate) -> QString {
    const auto result = validate(field.value_or(std::string{}));
    if (result) {
        return {};
    }
    auto message = QString::fromStdString(result.error());
    if (!message.isEmpty()) {
        message[0] = message[0].toUpper();
    }
    return message;
}

[[nodiscard]] auto offered_bootloaders(bool efi) -> std::vector<cachyos::installer::data::BootloaderOption> {
    using Mode = cachyos::installer::InstallContext::SystemMode;
    return cachyos::installer::data::bootloader_options(efi ? Mode::UEFI : Mode::BIOS);
}

[[nodiscard]] auto pick(const QList<Row>& rows, const QString& preferred) -> QString {
    return std::ranges::contains(rows, preferred, &Row::key) ? preferred : rows.value(0).key;
}

// "en_US.UTF-8" -> "English (United States)"
[[nodiscard]] auto locale_label(const QString& name) -> QString {
    const QLocale locale{name};
    if (locale.language() == QLocale::C || locale.nativeLanguageName().isEmpty()) {
        return name;
    }
    return u"%1 (%2)"_s.arg(locale.nativeLanguageName(), locale.nativeTerritoryName());
}

// Calamares' makeLoginNameSuggestion: the first word plus the initials of the rest
[[nodiscard]] auto login_suggestion(const QString& full_name) -> QString {
    QString clean;
    for (const QChar chr : full_name.normalized(QString::NormalizationForm_KD)) {
        if (chr.category() == QChar::Mark_NonSpacing || chr == u'-' || chr == u'\'') {
            continue;
        }
        clean += chr.unicode() < 128 && chr.isLetterOrNumber() ? chr.toLower() : u' ';
    }
    const auto parts = clean.split(u' ', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return {};
    }
    auto login = parts.front();
    for (const auto& part : parts | std::ranges::views::drop(1)) {
        login += part.front();
    }
    return cachyos::installer::is_valid_username(login.toStdString()) ? login : QString{};
}

// what a headless config would leave to its documented defaults, made explicit
[[nodiscard]] auto initial_config() -> InstallerConfig {
    InstallerConfig config{};
    config.headless_mode = true;
    config.hostname      = "cachyos";
    config.bootloader    = std::string{gucc::bootloader::bootloader_to_string(kDefaultBootloader)};
    config.kernel        = std::string{kDefaultKernel};
    config.desktop       = "kde";
    config.user_shell    = std::string{kDefaultShell};
    return config;
}

}  // namespace

InstallerBackend::InstallerBackend(QObject* parent)
  : QObject(parent), m_config(initial_config()), m_partitioning(m_config, kDefaultBootloader), m_feed(std::make_shared<InstallFeed>(LogModel::kDefaultCapacity)) {
    m_netProfiles.setMaxThreadCount(1);

    cachyos::installer::logging::attach_callback_sink([feed = m_feed](std::string_view line) { feed->push_line(line); });
    m_drainTimer.setInterval(50);
    connect(&m_drainTimer, &QTimer::timeout, this, &InstallerBackend::drainFeed);
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(0);
    connect(&m_refreshTimer, &QTimer::timeout, this, &InstallerBackend::refresh);

    connect(&m_partitioning, &PartitionEditor::planChanged, this, &InstallerBackend::scheduleRefresh);
    connect(&m_partitioning, &PartitionEditor::passphraseChanged, this, &InstallerBackend::scheduleRefresh);
    connect(&m_partitioning, &PartitionEditor::validChanged, this, &InstallerBackend::navigationChanged);
    connect(&m_packages, &PackageModel::edited, this, [this] {
        m_config.netinstall_groups = m_packages.toggles();
        if (m_config.excluded_packages == m_packages.excluded()) {
            scheduleRefresh();
            return;
        }
        m_config.excluded_packages = m_packages.excluded();
        notify(&InstallerBackend::desktopChanged);
    });
    connect(&m_packages, &PackageModel::retryRequested, this, &InstallerBackend::loadNetinstallGroups);
    // the tree follows the desktop step and the system language
    connect(this, &InstallerBackend::desktopChanged, this, &InstallerBackend::syncPackageSelection);
    connect(this, &InstallerBackend::localeChanged, this, &InstallerBackend::syncPackageSelection);
    syncPackageSelection();

    run_async(this, [] { return cachyos::installer::detect_system(); }, [this](std::expected<cachyos::installer::SystemInfo, std::string> info) {
            if (!info) {
                spdlog::error("detect_system: {}", info.error());
                return;
            }
            m_isUefi = info->system_mode == cachyos::installer::InstallContext::SystemMode::UEFI;
            m_partitioning.setEfi(m_isUefi);
            if (const auto offered = offered_bootloaders(m_isUefi); !std::ranges::contains(offered, m_config.bootloader.value_or(""), &cachyos::installer::data::BootloaderOption::key)) {
                setBootloader(offered.empty() ? QString{} : QString::fromUtf8(offered.front().key));
            }
            emit systemChanged(); });

    cachyos::installer::register_builtin_requirements();
    refreshRequirements();
    loadLists();
    loadNetinstallGroups();
    loadServerProfiles();
    m_partitioning.refreshDisks();
    scheduleRefresh();
}

InstallerBackend::~InstallerBackend() {
    m_drainTimer.stop();
    // ~InstallWorker cancels a running session and joins it
    m_worker.reset();
    cachyos::installer::logging::detach_callback_sink();
}

void InstallerBackend::setCurrentPage(int page) {
    if (isInstalling() || page < 0 || page > static_cast<int>(Page::Review)) {
        return;
    }
    // a finished install stays finished; a failed or cancelled one may be retried
    if (m_page >= Page::Install && m_installState != InstallState::Failed && m_installState != InstallState::Cancelled) {
        return;
    }
    showPage(static_cast<Page>(page));
}

void InstallerBackend::goToStep(int page) {
    if (page < currentPage()) {
        setCurrentPage(page);
    }
}

void InstallerBackend::showPage(Page page) {
    if (m_page == page) {
        return;
    }
    if (page < Page::Install && (m_installState == InstallState::Failed || m_installState == InstallState::Cancelled)) {
        m_worker.reset();
        m_errorMessage.clear();
        m_installProgress = 0.0;
        m_installStatus.clear();
        emit installProgressChanged();
        setInstallState(InstallState::Idle);
        // the failed run may have changed the partition table the retry plans against
        m_partitioning.refreshDisks();
    }
    m_page = page;
    if (m_page == Page::Review) {
        scheduleRefresh();
    }
    emit currentPageChanged();
    emit navigationChanged();
}

bool InstallerBackend::canGoNext() const {
    if (isInstalling()) {
        return false;
    }
    switch (m_page) {
    case Page::Welcome:
        return m_requirementsMet || requirements_bypassed();
    case Page::Disk:
        return m_partitioning.valid();
    case Page::Review:
        return m_configValid;
    case Page::Install:
    case Page::Finished:
        return false;
    case Page::Region:
    case Page::Desktop:
    case Page::Software:
    case Page::Account:
        return true;
    }
    return false;
}

bool InstallerBackend::canGoBack() const {
    if (isInstalling()) {
        return false;
    }
    switch (m_page) {
    case Page::Welcome:
    case Page::Finished:
        return false;
    case Page::Install:
        return m_installState == InstallState::Failed || m_installState == InstallState::Cancelled;
    default:
        return true;
    }
}

void InstallerBackend::setAdvanced(bool advanced) {
    if (m_advanced == advanced) {
        return;
    }
    m_advanced = advanced;
    emit advancedChanged();
    m_partitioning.setManualModesAllowed(advanced);
    if (!advanced) {
        resetAdvanced();
    }
}

// nothing hidden stays in the config
void InstallerBackend::resetAdvanced() {
    setKernel(QString::fromUtf8(kDefaultKernel));
    setServerMode(false);
    setSshKey({});
    setShell(QString::fromUtf8(kDefaultShell));
    setRootPassword({});
}

QVariantList InstallerBackend::bootloaderOptions() const {
    return offered_bootloaders(m_isUefi) | std::ranges::views::transform([](const auto& option) {
        return QVariant{QVariantMap{
            {u"key"_s, QString::fromUtf8(option.key)},
            {u"label"_s, QString::fromUtf8(option.label)},
            {u"description"_s, QString::fromUtf8(option.description)},
        }};
    }) | std::ranges::to<QVariantList>();
}

QStringList InstallerBackend::filesystemList() {
    return to_qstrings(cachyos::installer::data::available_filesystems);
}

QStringList InstallerBackend::kernelList() {
    return to_qstrings(cachyos::installer::data::available_kernels);
}

QStringList InstallerBackend::desktopList() {
    return to_qstrings(cachyos::installer::data::available_desktops);
}

QStringList InstallerBackend::shellList() {
    return to_qstrings(cachyos::installer::data::available_shells);
}

QString InstallerBackend::fullNameError() const {
    return field_error(m_config.user_full_name, cachyos::installer::validate_full_name);
}

QString InstallerBackend::usernameError() const {
    return field_error(m_config.user_name, cachyos::installer::validate_username);
}

QString InstallerBackend::hostnameError() const {
    return field_error(m_config.hostname, cachyos::installer::validate_hostname);
}

QString InstallerBackend::userPasswordError() const {
    return field_error(m_config.user_pass, cachyos::installer::validate_password);
}

QString InstallerBackend::rootPasswordError() const {
    return m_config.root_pass ? field_error(m_config.root_pass, cachyos::installer::validate_password) : QString{};
}

QString InstallerBackend::text(const std::optional<std::string>& field) {
    return field ? QString::fromStdString(*field) : QString{};
}

auto InstallerBackend::setText(std::optional<std::string>& field, const QString& value, Signal changed) -> bool {
    auto next = value.isEmpty() ? std::nullopt : std::optional{value.toStdString()};
    if (field == next) {
        return false;
    }
    field = std::move(next);
    notify(changed);
    return true;
}

void InstallerBackend::setFlag(bool& field, bool value, Signal changed) {
    if (field != value) {
        field = value;
        notify(changed);
    }
}

void InstallerBackend::notify(Signal changed) {
    emit(this->*changed)();
    scheduleRefresh();
}

void InstallerBackend::setBootloader(const QString& value) {
    const auto name = value.toStdString();
    const auto type = gucc::bootloader::bootloader_from_string(name);
    if (!type || !std::ranges::contains(offered_bootloaders(m_isUefi), name, &cachyos::installer::data::BootloaderOption::key)) {
        return;
    }
    if (setText(m_config.bootloader, value, &InstallerBackend::bootloaderChanged)) {
        m_partitioning.setBootloader(*type);
    }
}

void InstallerBackend::setKernel(const QString& value) {
    if (m_advanced || value == QString::fromUtf8(kDefaultKernel)) {
        setText(m_config.kernel, value, &InstallerBackend::desktopChanged);
    }
}

void InstallerBackend::setDesktop(const QString& value) {
    if (value == desktop()) {
        return;
    }
    // exclusions name packages of one desktop
    m_config.excluded_packages.clear();
    setText(m_config.desktop, value, &InstallerBackend::desktopChanged);
}

void InstallerBackend::setKeymap(const QString& value) {
    if (value == keymap()) {
        return;
    }
    // variants belong to one layout
    m_config.xkb_variant.reset();
    setText(m_config.xkbmap, value, &InstallerBackend::keyboardChanged);
    fillKeyboardVariants();
}

void InstallerBackend::fillKeyboardVariants() {
    QList<Row> rows{{.label = u"Default"_s}};
    const auto layout = m_config.xkbmap.value_or("");
    for (const auto& variant : m_xkbVariants | std::ranges::views::filter([&layout](const auto& entry) { return entry.layout == layout; })) {
        rows.push_back({.key = QString::fromStdString(variant.name), .label = QString::fromStdString(variant.description)});
    }
    m_keyboardVariants.setRows(std::move(rows));
}

void InstallerBackend::setFullName(const QString& value) {
    if (value == fullName()) {
        return;
    }
    m_config.user_full_name = value.isEmpty() ? std::nullopt : std::optional{value.toStdString()};
    if (!m_customLogin) {
        const auto login = login_suggestion(value);
        if (!login.isEmpty() || value.isEmpty()) {
            m_config.user_name = login.isEmpty() ? std::nullopt : std::optional{login.toStdString()};
        }
    }
    notify(&InstallerBackend::accountChanged);
}

void InstallerBackend::setUsername(const QString& value) {
    // the field echoes suggestions back; only a different value is the user's own
    if (value == username()) {
        return;
    }
    m_customLogin = !value.isEmpty();
    setText(m_config.user_name, value, &InstallerBackend::accountChanged);
}

void InstallerBackend::setRootPassword(const QString& value) {
    if (m_advanced || value.isEmpty()) {
        setText(m_config.root_pass, value, &InstallerBackend::accountChanged);
    }
}

void InstallerBackend::setShell(const QString& value) {
    if (m_advanced || value == QString::fromUtf8(kDefaultShell)) {
        setText(m_config.user_shell, value, &InstallerBackend::accountChanged);
    }
}

void InstallerBackend::setServerProfile(const QString& value) {
    // an empty profile would turn server mode off
    if (serverMode() && !value.isEmpty()) {
        setText(m_config.server_profile, value, &InstallerBackend::desktopChanged);
    }
}

void InstallerBackend::setServerMode(bool value) {
    if (value == serverMode() || (value && (!m_advanced || m_defaultServerProfile.empty()))) {
        return;
    }
    // a server profile and a desktop exclude each other
    m_config.server_profile = value ? std::optional{m_defaultServerProfile} : std::nullopt;
    m_config.server_mode    = value;
    m_config.desktop        = value ? std::nullopt : std::optional{"kde"s};
    m_config.excluded_packages.clear();
    notify(&InstallerBackend::desktopChanged);
}

QString InstallerBackend::sshKey() const {
    return m_config.ssh_authorized_keys.empty() ? QString{} : QString::fromStdString(m_config.ssh_authorized_keys.front());
}

void InstallerBackend::setSshKey(const QString& value) {
    const auto key = value.trimmed();
    if (!m_advanced && !key.isEmpty()) {
        return;
    }
    auto keys = key.isEmpty() ? std::vector<std::string>{} : std::vector{key.toStdString()};
    if (m_config.ssh_authorized_keys != keys) {
        m_config.ssh_authorized_keys = std::move(keys);
        notify(&InstallerBackend::desktopChanged);
    }
}

QStringList InstallerBackend::excludedPackages() const {
    return to_qstrings(m_config.excluded_packages);
}

void InstallerBackend::setExcludedPackages(const QStringList& value) {
    auto packages = to_strings(value);
    if (m_config.excluded_packages != packages) {
        m_config.excluded_packages = std::move(packages);
        notify(&InstallerBackend::desktopChanged);
    }
}

void InstallerBackend::scheduleRefresh() {
    // a running check describes the config before this change
    ++m_validationGeneration;
    if (m_configValid) {
        m_configValid = false;
        emit validationChanged();
        emit navigationChanged();
    }
    m_refreshTimer.start();
}

void InstallerBackend::refresh() {
    if (auto summary = buildSummary(); summary != m_summary) {
        m_summary = std::move(summary);
        emit summaryChanged();
    }
    if (m_page == Page::Review) {
        validate();
    } else if (m_validating) {
        m_validating = false;
        emit validationChanged();
    }
}

void InstallerBackend::validate() {
    const auto generation = m_validationGeneration;
    if (!m_validating) {
        m_validating = true;
        emit validationChanged();
    }

    run_async(this, [config = m_config, efi = m_isUefi] {
            std::vector<std::string> errors;
            if (auto valid = cachyos::installer::validate_headless_config(config); !valid) {
                errors = std::move(valid).error();
            }
            if (auto strategy = cachyos::installer::headless_strategy_from_config(config, efi); !strategy) {
                errors.append_range(std::move(strategy).error());
            }
            return errors; }, [this, generation](std::vector<std::string> errors) {
            if (generation != m_validationGeneration) {
                return;
            }
            m_configErrors = to_qstrings(errors);
            m_configValid  = errors.empty();
            m_validating   = false;
            emit validationChanged();
            emit navigationChanged(); });
}

auto InstallerBackend::buildSummary() const -> QVariantList {
    const auto or_unset = [](const std::optional<std::string>& field) {
        return field ? QString::fromStdString(*field) : u"not set"_s;
    };
    const auto joined = [](const std::vector<std::string>& values) {
        return to_qstrings(values).join(u", "_s);
    };
    const auto section = [](const QString& title, Page page, const QStringList& lines) {
        return QVariant{QVariantMap{{u"title"_s, title}, {u"page"_s, static_cast<int>(page)}, {u"lines"_s, lines}}};
    };

    QStringList desktop{
        serverMode() ? u"Server, %1 profile, no desktop"_s.arg(or_unset(m_config.server_profile))
                     : or_unset(m_config.desktop),
        u"Kernel: "_s + or_unset(m_config.kernel),
    };
    // desktops always get the LTS kernel as a boot fallback, as in Calamares
    if (!serverMode() && m_config.kernel != "linux-cachyos-lts") {
        desktop.last() += u", linux-cachyos-lts as fallback"_s;
    }
    if (serverMode()) {
        desktop << (m_config.ssh_authorized_keys.empty() ? u"No SSH key"_s : u"SSH key set"_s);
    }

    // netinstall_groups holds toggles over the defaults: "name" adds a group, "!name" drops one
    QStringList added;
    QStringList dropped;
    for (const auto& toggle : m_config.netinstall_groups) {
        if (toggle.starts_with('!')) {
            dropped << QString::fromStdString(toggle.substr(1));
        } else {
            added << QString::fromStdString(toggle);
        }
    }
    QStringList packages;
    if (!added.isEmpty()) {
        packages << u"Added: "_s + added.join(u", "_s);
    }
    if (!dropped.isEmpty()) {
        packages << u"Removed: "_s + dropped.join(u", "_s);
    }
    if (!m_config.excluded_packages.empty()) {
        packages << u"Left out: "_s + joined(m_config.excluded_packages);
    }
    if (!m_config.additional_packages.empty()) {
        packages << u"Extra packages: "_s + joined(m_config.additional_packages);
    }
    if (packages.isEmpty()) {
        packages << u"Recommended defaults"_s;
    }

    QStringList location{u"Time zone: "_s + or_unset(m_config.timezone), u"System language: "_s + or_unset(m_config.locale)};
    if (m_config.formats_locale) {
        location << u"Numbers and dates: "_s + or_unset(m_config.formats_locale);
    }

    QStringList keyboard{u"Layout: "_s + or_unset(m_config.xkbmap)};
    if (m_config.xkb_variant) {
        keyboard << u"Variant: "_s + or_unset(m_config.xkb_variant);
    }
    if (m_config.xkb_model) {
        keyboard << u"Model: "_s + or_unset(m_config.xkb_model);
    }

    QStringList users{
        u"Login: "_s + or_unset(m_config.user_name),
        u"Computer name: "_s + or_unset(m_config.hostname),
        u"Shell: "_s + or_unset(m_config.user_shell),
        m_config.root_pass ? u"Separate administrator password"_s : u"Administrator uses the same password"_s,
    };
    if (m_config.user_full_name) {
        users.prepend(u"Name: "_s + or_unset(m_config.user_full_name));
    }
    if (m_config.autologin) {
        users << u"Logs in automatically"_s;
    }

    return {
        section(u"Location"_s, Page::Region, location),
        section(u"Keyboard"_s, Page::Region, keyboard),
        section(u"Bootloader"_s, Page::Disk, {or_unset(m_config.bootloader)}),
        section(u"Partitions"_s, Page::Disk, m_partitioning.summary()),
        section(u"Desktop"_s, Page::Desktop, desktop),
        section(u"Packages"_s, Page::Software, packages),
        section(u"Users"_s, Page::Account, users),
    };
}

void InstallerBackend::refreshRequirements() {
    m_checkingRequirements = true;
    emit requirementsChanged();
    run_async(this, [] { return cachyos::installer::check_requirements({}); }, [this](std::vector<cachyos::installer::Requirement> results) {
            m_requirements = results | std::ranges::views::transform([](const cachyos::installer::Requirement& result) {
                return QVariant{QVariantMap{
                    {u"messageOk"_s, QString::fromStdString(result.message_ok)},
                    {u"messageFailed"_s, QString::fromStdString(result.message_failed)},
                    {u"satisfied"_s, result.satisfied},
                    {u"mandatory"_s, result.mandatory},
                }};
            }) | std::ranges::to<QVariantList>();
            m_requirementsMet      = std::ranges::all_of(results, [](const auto& result) { return !result.mandatory || result.satisfied; });
            m_checkingRequirements = false;
            emit requirementsChanged();
            emit navigationChanged(); });
}

void InstallerBackend::loadLists() {
    struct Lists {
        QList<Row> locales;
        QList<Row> regions;
        QHash<QString, QStringList> zones;
        QList<Row> keymaps;
        QList<Row> models;
        std::vector<gucc::keyboard::XkbVariant> variants;
    };
    run_async(this, [] {
            Lists lists;
            lists.locales = gucc::locale::get_possible_locales() | std::ranges::views::transform([](const std::string& name) {
                const auto key = QString::fromStdString(name);
                return Row{.key = key, .label = locale_label(key), .detail = key};
            }) | std::ranges::to<QList<Row>>();
            // "Region/Zone" only, as Calamares
            for (const auto& name : gucc::timezone::get_available_timezones()) {
                const auto timezone = QString::fromStdString(name);
                const auto slash    = timezone.indexOf(u'/');
                if (slash <= 0) {
                    continue;
                }
                const auto region = timezone.left(slash);
                const auto [zones, added] = lists.zones.try_emplace(region);
                if (added) {
                    lists.regions.push_back({.key = region, .label = region});
                }
                (*zones).second << timezone.mid(slash + 1);
            }
            auto xkb = gucc::keyboard::get_xkb_rules();
            // Calamares lists layouts by their human name
            std::ranges::sort(xkb.layouts, {}, &gucc::keyboard::XkbEntry::description);
            const auto row = [](const gucc::keyboard::XkbEntry& entry) {
                return Row{.key = QString::fromStdString(entry.name), .label = QString::fromStdString(entry.description)};
            };
            lists.keymaps = xkb.layouts | std::ranges::views::transform(row) | std::ranges::to<QList<Row>>();
            lists.models  = QList<Row>{{.label = u"Default"_s}};
            std::ranges::copy(xkb.models | std::ranges::views::transform(row), std::back_inserter(lists.models));
            lists.variants = std::move(xkb.variants);
            return lists; }, [this](Lists lists) {
            // Calamares CachyOS defaults, unless the user picked already
            if (!m_config.locale) {
                setLocale(pick(lists.locales, u"en_US.UTF-8"_s));
            }
            if (!m_config.timezone && !lists.regions.isEmpty()) {
                const auto region = pick(lists.regions, u"America"_s);
                const auto zones  = lists.zones.value(region);
                setTimezone(region + u'/' + (zones.contains(u"New_York"_s) ? u"New_York"_s : zones.value(0)));
            }
            if (!m_config.xkb_model && std::ranges::contains(lists.models, u"pc105"_s, &Row::key)) {
                setKeyboardModel(u"pc105"_s);
            }
            m_xkbVariants = std::move(lists.variants);
            if (!m_config.xkbmap && std::ranges::contains(lists.keymaps, u"us"_s, &Row::key)) {
                setKeymap(u"us"_s);
            }
            fillKeyboardVariants();
            m_locales.setRows(std::move(lists.locales));
            m_timezoneRegions.setRows(std::move(lists.regions));
            m_zones = std::move(lists.zones);
            m_keymaps.setRows(std::move(lists.keymaps));
            m_keyboardModels.setRows(std::move(lists.models));
            m_loadingLists = false;
            emit loadingListsChanged(); });
}

void InstallerBackend::loadNetinstallGroups() {
    m_packages.setLoading(true);
    run_async(this, &m_netProfiles, [info = net_profile_info(m_config)] { return gucc::package::get_netinstall_groups(info); }, [this](std::optional<std::vector<gucc::profile::NetinstallGroup>> groups) {
            if (!groups) {
                spdlog::warn("could not load netinstall groups");
                m_packages.setError(u"The software list could not be loaded. Check the network connection and try again."_s);
                return;
            }
            m_packages.setGroups(std::move(*groups)); });
}

// the selection run_from_config resolves packages with
void InstallerBackend::syncPackageSelection() {
    m_packages.setSelection(cachyos::installer::package_selection(cachyos::installer::installer_config_inputs(m_config).ctx, m_config.locale.value_or("")));
}

void InstallerBackend::loadServerProfiles() {
    run_async(this, &m_netProfiles, [ctx = cachyos::installer::installer_config_inputs(m_config).ctx] { return cachyos::installer::fetch_server_profiles(ctx); }, [this](std::expected<gucc::profile::ServerProfiles, std::string> profiles) {
            if (!profiles) {
                spdlog::warn("could not load server profiles: {}", profiles.error());
                return;
            }
            m_serverProfiles = profiles->profiles | std::ranges::views::transform([](const gucc::profile::ServerProfile& profile) {
                return QVariant{QVariantMap{
                    {u"key"_s, QString::fromStdString(profile.id)},
                    {u"name"_s, QString::fromStdString(profile.name.empty() ? profile.id : profile.name)},
                    {u"description"_s, QString::fromStdString(profile.description)},
                }};
            }) | std::ranges::to<QVariantList>();
            const auto& listed     = profiles->profiles;
            m_defaultServerProfile = std::ranges::contains(listed, profiles->default_profile, &gucc::profile::ServerProfile::id)
                ? profiles->default_profile
                : (listed.empty() ? std::string{} : listed.front().id);
            emit serverProfilesChanged(); });
}

void InstallerBackend::fetchDesktopPackages(const QString& desktop) {
    run_async(this, &m_netProfiles, [info = net_profile_info(m_config), name = desktop.toStdString()] { return gucc::package::get_pkglist_desktop(name, info).value_or(std::vector<std::string>{}); }, [this, desktop](std::vector<std::string> packages) { emit desktopPackagesReady(desktop, to_qstrings(packages)); });
}

void InstallerBackend::startInstallation() {
    if (m_page != Page::Review || m_installState != InstallState::Idle || !m_configValid) {
        return;
    }
    m_installProgress = 0.0;
    m_installStatus   = u"Starting installation…"_s;
    emit installProgressChanged();

    m_worker = std::make_unique<InstallWorker>(m_config, m_feed);
    connect(m_worker.get(), &QThread::finished, this, &InstallerBackend::onInstallFinished);
    setInstallState(InstallState::Running);
    showPage(Page::Install);
    m_drainTimer.start();
    m_worker->start();
}

void InstallerBackend::cancelInstallation() {
    if (m_installState != InstallState::Running) {
        return;
    }
    spdlog::info("installation cancellation requested");
    m_installStatus = u"Cancelling… waiting for the current step to stop."_s;
    emit installProgressChanged();
    setInstallState(InstallState::Cancelling);
    m_worker->cancel();
}

void InstallerBackend::reboot() {
#ifdef NDEVENV
    run_async(this, [] { return gucc::utils::exec_checked(std::vector<std::string>{"/usr/bin/systemctl", "reboot"}); }, [this](bool rebooting) {
            if (!rebooting) {
                spdlog::error("failed to run 'systemctl reboot'");
                emit rebootFailed();
            } });
#else
    spdlog::info("dev build: not rebooting the host");
#endif
}

void InstallerBackend::drainFeed() {
    auto batch = m_feed->take();
    if (!batch.lines.isEmpty() && batch.lines.back() != m_lastLogLine) {
        m_lastLogLine = batch.lines.back();
        emit lastLogLineChanged();
    }
    m_log.append(std::move(batch.lines));
    if (batch.progress) {
        m_installProgress = batch.progress->fraction;
        m_installStatus   = std::move(batch.progress->step);
        emit installProgressChanged();
    }
}

void InstallerBackend::onInstallFinished() {
    m_drainTimer.stop();
    drainFeed();

    const auto& result = m_worker->result();
    if (result.success) {
        setInstallState(InstallState::Succeeded);
        showPage(Page::Finished);
        return;
    }
    const bool cancelled = m_installState == InstallState::Cancelling;
    m_errorMessage       = to_qstrings(result.errors).join(u'\n');
    if (m_errorMessage.isEmpty()) {
        m_errorMessage = cancelled ? u"The installation was cancelled."_s : u"The installation stopped without reporting why; see the log."_s;
    }
    setInstallState(cancelled ? InstallState::Cancelled : InstallState::Failed);
}

void InstallerBackend::setInstallState(InstallState state) {
    if (m_installState != state) {
        m_installState = state;
        emit installStateChanged();
        emit navigationChanged();
    }
}
