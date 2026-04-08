#ifndef CACHYOS_GUI_PACKAGE_MODEL_HPP
#define CACHYOS_GUI_PACKAGE_MODEL_HPP

// import instlib
#include "cachyos/package_resolution.hpp"

// import gucc
#include "gucc/package_profiles.hpp"

#include <cstdint>  // for int32_t
#include <memory>   // for unique_ptr
#include <string>   // for string
#include <vector>   // for vector

#include <QAbstractItemModel>
#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QtQmlIntegration>

class PackageModel;

// The `bundle` groups of a PackageModel as quick-pick cards; their state lives in the tree.
class BundleModel final : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("owned by PackageModel")

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

 public:
    enum Role : std::int32_t {
        NameRole = Qt::UserRole + 1,
        DescriptionRole,
        IconRole,
        CheckStateRole,
    };
    Q_ENUM(Role)

    explicit BundleModel(const PackageModel& tree);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

 signals:
    void countChanged();

 private:
    friend class PackageModel;

    const PackageModel& m_tree;
};

// Calamares netinstall: every visible group of one platform/desktop as a checkable
// group -> subgroup/package tree. The checks are the config itself, `netinstall_groups`
// toggles over the defaults plus `excluded_packages`, read the way resolve_package_set
// reads them, so loading what an edit wrote shows the same checks.
class PackageModel final : public QAbstractItemModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("owned by InstallerBackend")

    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    // Non-empty when the groups could not be loaded; retry() asks again.
    Q_PROPERTY(QString error READ error NOTIFY loadingChanged)
    // Recursive, case-insensitive name/description match; toggle() takes its indices.
    Q_PROPERTY(QAbstractItemModel* filtered READ filtered CONSTANT)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(BundleModel* bundles READ bundles CONSTANT)

 public:
    enum Role : std::int32_t {
        DescriptionRole = Qt::UserRole + 1,
        ImmutableRole,
        NoncheckableRole,
        // not `expanded`: the TreeView delegate owns that name
        StartExpandedRole,
        IsGroupRole,
        IconRole,
        BundleRole,
        // name and description, the filter's haystack
        SearchRole,
    };
    Q_ENUM(Role)

    struct Node;

    explicit PackageModel(QObject* parent = nullptr);
    ~PackageModel() override;

    // Clears loading and error.
    void setGroups(std::vector<gucc::profile::NetinstallGroup> groups);
    // Platform, desktop and locale shape the tree; toggles and exclusions check it.
    void setSelection(const cachyos::installer::PackageSelection& selection);
    void setLoading(bool loading);
    void setError(const QString& error);

    // What edits wrote, only deviations from the defaults; `edited` tells when they change.
    [[nodiscard]] auto toggles() const -> const std::vector<std::string>& { return m_selection.netinstall_groups; }
    [[nodiscard]] auto excluded() const -> const std::vector<std::string>& { return m_selection.excluded_packages; }

    // Takes indices of this model or of `filtered`; refuses immutable and noncheckable rows.
    Q_INVOKABLE void toggle(const QModelIndex& index);
    Q_INVOKABLE void toggleBundle(const QString& name);
    Q_INVOKABLE [[nodiscard]] bool startsExpanded(const QModelIndex& index) const;
    Q_INVOKABLE void retry();

    [[nodiscard]] bool loading() const { return m_loading; }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] QAbstractItemModel* filtered() { return &m_filtered; }
    [[nodiscard]] BundleModel* bundles() { return &m_bundles; }
    [[nodiscard]] QString search() const { return m_search; }
    void setSearch(const QString& search);

    [[nodiscard]] QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
    [[nodiscard]] QModelIndex parent(const QModelIndex& child) const override;
    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

 signals:
    void loadingChanged();
    void searchChanged();
    // a toggle changed toggles() or excluded()
    void edited();
    void retryRequested();

 private:
    friend class BundleModel;

    [[nodiscard]] auto node_at(const QModelIndex& index) const -> Node*;
    [[nodiscard]] auto index_of(const Node& node) const -> QModelIndex;
    void rebuild();
    // Re-derives every check from m_selection, then dataChanged for the ranges that moved.
    void apply_selection();
    void notify_checks(Node& parent);
    void edit(Node& node);

    std::vector<gucc::profile::NetinstallGroup> m_groups;
    cachyos::installer::PackageSelection m_selection;
    std::unique_ptr<Node> m_root;
    // `bundle` group nodes in tree order
    std::vector<Node*> m_bundleNodes;
    BundleModel m_bundles;
    QSortFilterProxyModel m_filtered;
    QString m_search;
    QString m_error;
    bool m_loading{true};
};

#endif  // CACHYOS_GUI_PACKAGE_MODEL_HPP
