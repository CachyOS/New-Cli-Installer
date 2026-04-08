#ifndef CACHYOS_GUI_PARTITION_EDITOR_HPP
#define CACHYOS_GUI_PARTITION_EDITOR_HPP

#include "cachyos/installer_config.hpp"
#include "cachyos/partition_planner.hpp"

// import gucc
#include "gucc/bootloader.hpp"

#include <cstdint>   // for uint32_t, uint64_t
#include <map>       // for map
#include <optional>  // for optional
#include <string>    // for string
#include <vector>    // for vector

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>

// Partitioning page state. Every mode ends up as InstallerConfig fields: Erase as
// device + fs_name + allow_auto_partition, the others as partition_edits, which
// are checked live with validate_partition_plan against a snapshot of the disk.
class PartitionEditor final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("owned by InstallerBackend")

    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY planChanged)
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
    Q_PROPERTY(bool loadingDisks READ loadingDisks NOTIFY disksChanged)
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY planChanged)
    Q_PROPERTY(bool loadingTable READ loadingTable NOTIFY planChanged)
    Q_PROPERTY(qulonglong diskSize READ diskSize NOTIFY planChanged)
    Q_PROPERTY(QVariantMap shrinkBounds READ shrinkBounds NOTIFY planChanged)
    Q_PROPERTY(QString filesystem READ filesystem WRITE setFilesystem NOTIFY planChanged)
    Q_PROPERTY(bool encrypt READ encrypt WRITE setEncrypt NOTIFY planChanged)
    // Stored only: typing it never re-plans.
    Q_PROPERTY(QString passphrase READ passphrase WRITE setPassphrase NOTIFY passphraseChanged)
    Q_PROPERTY(int target READ target NOTIFY planChanged)
    Q_PROPERTY(qulonglong keepBytes READ keepBytes NOTIFY keepBytesChanged)
    Q_PROPERTY(QVariantList partitions READ partitions NOTIFY planChanged)
    Q_PROPERTY(QVariantList layout READ layout NOTIFY planChanged)
    Q_PROPERTY(QVariantList freeRegions READ freeRegions NOTIFY planChanged)
    Q_PROPERTY(QVariantList created READ created NOTIFY planChanged)
    Q_PROPERTY(QString newTableType READ newTableType NOTIFY planChanged)
    Q_PROPERTY(QStringList errors READ errors NOTIFY planChanged)
    // No plan errors and, when encrypting, a passphrase.
    Q_PROPERTY(bool valid READ valid NOTIFY validChanged)
    Q_PROPERTY(QStringList summary READ summary NOTIFY planChanged)

 public:
    enum class Mode : std::uint8_t {
        Erase,
        Alongside,
        Replace,
        Manual,
    };
    Q_ENUM(Mode)

    PartitionEditor(cachyos::installer::InstallerConfig& config, gucc::bootloader::BootloaderType bootloader, QObject* parent = nullptr);

    void setEfi(bool efi);
    // The ESP size and mountpoint follow it.
    void setBootloader(gucc::bootloader::BootloaderType bootloader);
    // Off falls back to Erase and refuses Replace/Manual.
    void setManualModesAllowed(bool allowed);

    Q_INVOKABLE void refreshDisks();
    Q_INVOKABLE void requestShrinkBounds(uint number);
    // Alongside: shrink `number` to `keepBytes` and install behind it; 0 proposes a size once it is measured.
    Q_INVOKABLE void setAlongside(uint number, qulonglong keepBytes);
    // Alongside slider: previewShrink only moves keepBytes, commitShrink plans it once.
    Q_INVOKABLE void previewShrink(qint64 keepBytes);
    Q_INVOKABLE void commitShrink();
    // Replace: format `number` as the root.
    Q_INVOKABLE void setReplace(uint number);
    // Manual edits.
    Q_INVOKABLE void createPartition(qulonglong startBytes, qulonglong sizeBytes, const QString& fstype,
        const QString& mountpoint, const QString& label, bool boot, bool esp, const QString& luksPassphrase);
    Q_INVOKABLE void removeCreated(int index);
    Q_INVOKABLE void editPartition(uint number, bool format, const QString& fstype, const QString& mountpoint,
        const QString& mountOpts, const QString& label, bool boot, bool esp, qulonglong resizeBytes);
    Q_INVOKABLE void deletePartition(uint number);
    Q_INVOKABLE void newTable(const QString& tableType);
    Q_INVOKABLE void revert();

    [[nodiscard]] Mode mode() const { return m_mode; }
    void setMode(Mode mode);
    [[nodiscard]] QVariantList disks() const { return m_diskRows; }
    [[nodiscard]] bool loadingDisks() const { return m_loadingDisks; }
    [[nodiscard]] QString device() const { return QString::fromStdString(m_config.device.value_or(std::string{})); }
    void setDevice(const QString& device);
    [[nodiscard]] bool loadingTable() const { return m_loadingTable; }
    [[nodiscard]] qulonglong diskSize() const { return m_snapshot.size_bytes; }
    [[nodiscard]] QVariantMap shrinkBounds() const { return m_shrinkBounds; }
    [[nodiscard]] QString filesystem() const { return m_filesystem; }
    void setFilesystem(const QString& filesystem);
    [[nodiscard]] bool encrypt() const { return m_encrypt; }
    void setEncrypt(bool encrypt);
    [[nodiscard]] QString passphrase() const { return m_passphrase; }
    void setPassphrase(const QString& passphrase);
    [[nodiscard]] int target() const { return m_target; }
    [[nodiscard]] qulonglong keepBytes() const { return m_keep; }
    [[nodiscard]] QVariantList partitions() const { return m_partitionRows; }
    [[nodiscard]] QVariantList layout() const { return m_layoutRows; }
    [[nodiscard]] QVariantList freeRegions() const { return m_freeRows; }
    [[nodiscard]] QVariantList created() const { return m_createdRows; }
    [[nodiscard]] QString newTableType() const { return QString::fromStdString(m_newTable); }
    [[nodiscard]] QStringList errors() const { return m_errors; }
    [[nodiscard]] bool valid() const { return m_valid; }
    [[nodiscard]] QStringList summary() const { return m_summary; }

 signals:
    void disksChanged();
    void planChanged();
    void passphraseChanged();
    void keepBytesChanged();
    void validChanged();

 private:
    struct Disk {
        std::string device;
        std::string model;
        std::uint64_t size{};
        std::string table_type;
    };
    struct ExistingEdit {
        bool deleted{};
        bool format{};
        std::string fstype;
        std::string mountpoint;
        std::string mount_opts;
        std::optional<std::string> label;
        std::optional<bool> boot;
        std::optional<bool> esp;
        std::uint64_t resize_bytes{};

        bool operator==(const ExistingEdit&) const = default;
    };
    struct NewPartition {
        std::uint64_t start{};
        std::uint64_t end{};
        std::string fstype;
        std::string label;
        std::string mountpoint;
        std::string flags;
        std::string luks_passphrase;
    };
    struct Plan {
        std::vector<cachyos::installer::PartitionOp> ops;
        std::vector<cachyos::installer::StagedMount> mounts;
    };

    // Callers only reach it on a real input change, so it always emits once.
    void rebuild();
    void loadTable();
    void resetEdits();
    void setKeep(std::uint64_t bytes);
    [[nodiscard]] auto measure(std::uint32_t number) -> bool;
    void applyPassphrase();
    void updateValid();
    [[nodiscard]] auto partition(std::uint32_t number) const -> const cachyos::installer::partition_planner::PartitionEntry*;
    [[nodiscard]] auto espMount() const -> std::optional<cachyos::installer::StagedMount>;
    [[nodiscard]] auto rootMount(std::string device, bool format) const -> cachyos::installer::StagedMount;
    void buildAlongside(Plan& plan, QStringList& errors) const;
    void buildReplace(Plan& plan, QStringList& errors) const;
    void buildManual(Plan& plan) const;

    cachyos::installer::InstallerConfig& m_config;
    gucc::bootloader::BootloaderType m_bootloader;
    bool m_efi{};
    bool m_manualModesAllowed{};
    Mode m_mode{Mode::Erase};

    std::vector<Disk> m_disks;
    QVariantList m_diskRows;
    bool m_loadingDisks{true};

    cachyos::installer::partition_planner::DiskSnapshot m_snapshot;
    bool m_loadingTable{};
    QVariantMap m_shrinkBounds;

    QString m_filesystem{QStringLiteral("btrfs")};
    bool m_encrypt{};
    QString m_passphrase;

    // Alongside / Replace
    int m_target{-1};
    std::uint64_t m_keep{};
    // previewShrink moved m_keep past the plan
    bool m_shrinkPending{};

    // Manual
    std::map<std::uint32_t, ExistingEdit> m_edits;
    std::vector<NewPartition> m_created;
    std::string m_newTable;

    QVariantList m_partitionRows;
    QVariantList m_layoutRows;
    QVariantList m_freeRows;
    QVariantList m_createdRows;
    QStringList m_errors;
    QStringList m_summary;
    bool m_valid{};
};

#endif  // CACHYOS_GUI_PARTITION_EDITOR_HPP
