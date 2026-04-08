#include "PackageModel.hpp"

#include <algorithm>      // for ranges::any_of, ranges::contains, ranges::find, ranges::find_if
#include <iterator>       // for prev
#include <optional>       // for optional
#include <ranges>         // for ranges::views, ranges::to
#include <string_view>    // for string_view
#include <unordered_map>  // for unordered_map
#include <utility>        // for move

using namespace Qt::StringLiterals;
using namespace std::string_view_literals;

struct PackageModel::Node {
    // null for packages and the root
    const gucc::profile::NetinstallGroup* group{};
    QString name;
    QString description;
    // what excluded_packages names, `$LOCALE` substituted
    std::string package;
    // the chosen desktop's group: on whatever the toggles say
    bool desktop{};
    bool immutable{};
    // group: resolved on/off; package: installed
    bool on{};
    Qt::CheckState state{Qt::Unchecked};
    // what the views were last told
    Qt::CheckState shown{Qt::Unchecked};
    Node* parent{};
    int row{};
    std::vector<std::unique_ptr<Node>> children;

    [[nodiscard]] bool is_group() const { return group != nullptr; }
    [[nodiscard]] bool checkable() const { return !immutable && (group == nullptr || !group->noncheckable); }

    auto add_child(std::unique_ptr<Node> child) -> Node& {
        child->parent = this;
        child->row    = static_cast<int>(children.size());
        return *children.emplace_back(std::move(child));
    }
};

namespace {

using cachyos::installer::PackageSelection;
using gucc::profile::NetinstallGroup;
using Node    = PackageModel::Node;
using Toggles = std::unordered_map<std::string_view, bool>;

[[nodiscard]] auto takes_defaults(const PackageSelection& selection) -> bool {
    return selection.platform != "server"sv;
}

[[nodiscard]] auto shown_in_tree(const NetinstallGroup& group, const PackageSelection& selection) -> bool {
    return !group.hidden
        && (group.platform == "any"sv || group.platform == selection.platform)
        && (group.desktop.empty() || group.desktop == selection.desktop);
}

// last toggle wins
[[nodiscard]] auto toggle_map(const std::vector<std::string>& toggles) -> Toggles {
    Toggles out;
    for (const std::string_view toggle : toggles) {
        const bool off = toggle.starts_with('!');
        out.insert_or_assign(off ? toggle.substr(1) : toggle, !off);
    }
    return out;
}

[[nodiscard]] auto toggle_name(std::string_view toggle) -> std::string_view {
    return toggle.starts_with('!') ? toggle.substr(1) : toggle;
}

[[nodiscard]] auto has_group(const std::vector<NetinstallGroup>& groups, std::string_view name) -> bool {
    return std::ranges::any_of(groups, [name](const NetinstallGroup& group) {
        return group.name == name || has_group(group.subgroups, name);
    });
}

// `de_DE.UTF-8` tries `de_DE`, then `de`, then the English text
[[nodiscard]] auto pick_description(const NetinstallGroup& group, std::string_view locale) -> QString {
    const auto stem     = locale.substr(0, locale.find_first_of(".@"sv));
    const auto language = cachyos::installer::locale_language(locale);
    for (const std::string_view key : {stem, std::string_view{language}}) {
        if (const auto it = std::ranges::find(group.descriptions, key, [](const auto& entry) -> std::string_view { return entry.first; });
            it != group.descriptions.end()) {
            return QString::fromStdString(it->second);
        }
    }
    return QString::fromStdString(group.description);
}

// mirrors installer-lib's substitute_locale: under `en` the package is dropped
[[nodiscard]] auto substitute_locale(std::string_view package, std::string_view language) -> std::optional<std::string> {
    if (!package.contains("LOCALE"sv)) {
        return std::string{package};
    }
    if (language == "en"sv) {
        return std::nullopt;
    }
    std::string name{package};
    for (const auto token : {"${LOCALE}"sv, "$LOCALE"sv}) {
        for (auto pos = name.find(token); pos != std::string::npos; pos = name.find(token, pos + language.size())) {
            name.replace(pos, token.size(), language);
        }
    }
    return name;
}

auto make_group(const NetinstallGroup& group, const PackageSelection& selection, std::string_view language) -> std::unique_ptr<Node> {
    auto node = std::make_unique<Node>(Node{
        .group       = &group,
        .name        = QString::fromStdString(group.name),
        .description = pick_description(group, selection.locale),
        .desktop     = !group.desktop.empty(),
        .immutable   = group.immutable || !group.desktop.empty(),
    });
    for (const auto& package : group.packages) {
        if (auto name = substitute_locale(package, language)) {
            node->add_child(std::make_unique<Node>(Node{.name = QString::fromStdString(*name), .package = std::move(*name), .immutable = group.immutable}));
        }
    }
    for (const auto& sub : group.subgroups | std::ranges::views::filter([&selection](const auto& entry) { return shown_in_tree(entry, selection); })) {
        node->add_child(make_group(sub, selection, language));
    }
    return node;
}

// resolve_package_set's walk over the shown groups; @p forced is an ancestor's toggle
void decode(Node& node, std::optional<bool> forced, const Toggles& toggles, const PackageSelection& selection) {
    if (node.desktop) {
        forced = true;
    } else if (const auto it = toggles.find(node.group->name); it != toggles.end()) {
        forced = it->second;
    }
    node.on = forced.value_or(takes_defaults(selection) && node.group->selected);
    for (auto& child : node.children) {
        if (child->is_group()) {
            decode(*child, forced, toggles, selection);
        } else {
            child->on = node.on && !std::ranges::contains(selection.excluded_packages, child->package);
        }
    }
}

// decode's inverse: a toggle only where the inherited state is not the wanted one
void encode(const Node& node, std::optional<bool> forced, const PackageSelection& selection, std::vector<std::string>& out) {
    if (node.desktop) {
        forced = true;
    } else if (node.on != forced.value_or(takes_defaults(selection) && node.group->selected)) {
        out.push_back(node.on ? node.group->name : "!" + node.group->name);
        forced = node.on;
    }
    for (const auto& child : node.children) {
        if (child->is_group()) {
            encode(*child, forced, selection, out);
        }
    }
}

// Calamares PackageTreeItem: a parent's check is its children's, a childless node its own
auto settle(Node& node) -> Qt::CheckState {
    if (node.children.empty()) {
        node.state = node.on ? Qt::Checked : Qt::Unchecked;
        return node.state;
    }
    bool any_on{};
    bool any_off{};
    for (auto& child : node.children) {
        const auto state = settle(*child);
        any_on           = any_on || state != Qt::Unchecked;
        any_off          = any_off || state != Qt::Checked;
    }
    if (!any_off) {
        node.state = Qt::Checked;
    } else {
        node.state = any_on ? Qt::PartiallyChecked : Qt::Unchecked;
    }
    return node.state;
}

void sync_shown(Node& node) {
    node.shown = node.state;
    for (auto& child : node.children) {
        sync_shown(*child);
    }
}

void add_value(std::vector<std::string>& values, const std::string& value) {
    if (!std::ranges::contains(values, value)) {
        values.push_back(value);
    }
}

// Calamares checks or unchecks the whole subtree; immutable subgroups keep theirs
void check_subtree(Node& group, bool on, std::vector<std::string>& excluded) {
    group.on = on;
    for (auto& child : group.children) {
        if (child->is_group()) {
            if (!child->immutable) {
                check_subtree(*child, on, excluded);
            }
        } else {
            if (on) {
                std::erase(excluded, child->package);
            }
            child->on = on;
        }
    }
}

// a package of an unchecked group turns the group on with only that package
void check_package(Node& package, std::vector<std::string>& excluded) {
    auto& group = *package.parent;
    if (!group.on) {
        group.on = true;
        for (auto& sibling : group.children) {
            if (!sibling->is_group() && sibling.get() != &package) {
                add_value(excluded, sibling->package);
            }
        }
    }
    if (package.on) {
        add_value(excluded, package.package);
    } else {
        std::erase(excluded, package.package);
    }
    package.on = !package.on;
}

// Calamares derives a group's selection from its children: one left with nothing
// checked is off, which also drops the hidden subgroups that follow it
void normalize(Node* group, const Node* root) {
    for (; group != root; group = group->parent) {
        if (group->on && group->state == Qt::Unchecked && !group->children.empty() && !group->desktop && !group->immutable) {
            group->on = false;
        }
    }
}

void collect_packages(const Node& node, std::unordered_map<std::string_view, bool>& installed_somewhere) {
    for (const auto& child : node.children) {
        if (child->is_group()) {
            collect_packages(*child, installed_somewhere);
        } else {
            auto& entry = installed_somewhere[child->package];
            entry       = entry || node.on;
        }
    }
}

// an exclusion only means something under a group that is on; names the tree
// does not show (base packages) are someone else's
void prune_exclusions(const Node& root, std::vector<std::string>& excluded) {
    std::unordered_map<std::string_view, bool> installed_somewhere;
    collect_packages(root, installed_somewhere);
    std::erase_if(excluded, [&installed_somewhere](const std::string& name) {
        const auto it = installed_somewhere.find(name);
        return it != installed_somewhere.end() && !it->second;
    });
}

}  // namespace

BundleModel::BundleModel(const PackageModel& tree)
  : m_tree(tree) { }

int BundleModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_tree.m_bundleNodes.size());
}

QVariant BundleModel::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const auto& node = *m_tree.m_bundleNodes[static_cast<std::size_t>(index.row())];
    switch (role) {
    case NameRole:
        return node.name;
    case DescriptionRole:
        return node.description;
    case IconRole:
        return QString::fromStdString(node.group->icon);
    case CheckStateRole:
        return static_cast<int>(node.state);
    default:
        return {};
    }
}

QHash<int, QByteArray> BundleModel::roleNames() const {
    return {
        {NameRole, "name"_ba},
        {DescriptionRole, "description"_ba},
        {IconRole, "icon"_ba},
        {CheckStateRole, "checkState"_ba},
    };
}

PackageModel::PackageModel(QObject* parent)
  : QAbstractItemModel(parent), m_root(std::make_unique<Node>()), m_bundles(*this) {
    m_filtered.setSourceModel(this);
    m_filtered.setRecursiveFilteringEnabled(true);
    m_filtered.setAutoAcceptChildRows(true);
    m_filtered.setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_filtered.setFilterRole(SearchRole);
}

PackageModel::~PackageModel() = default;

void PackageModel::setGroups(std::vector<gucc::profile::NetinstallGroup> groups) {
    m_groups           = std::move(groups);
    const bool changed = m_loading || !m_error.isEmpty();
    m_loading          = false;
    m_error.clear();
    rebuild();
    if (changed) {
        emit loadingChanged();
    }
}

void PackageModel::setSelection(const cachyos::installer::PackageSelection& selection) {
    const bool reshape = selection.platform != m_selection.platform || selection.desktop != m_selection.desktop || selection.locale != m_selection.locale;
    m_selection        = selection;
    if (reshape) {
        rebuild();
    } else {
        apply_selection();
    }
}

void PackageModel::setLoading(bool loading) {
    if (m_loading != loading) {
        m_loading = loading;
        emit loadingChanged();
    }
}

void PackageModel::setError(const QString& error) {
    if (m_error != error || m_loading) {
        m_error   = error;
        m_loading = false;
        emit loadingChanged();
    }
}

void PackageModel::retry() {
    if (m_loading) {
        return;
    }
    m_error.clear();
    m_loading = true;
    emit loadingChanged();
    emit retryRequested();
}

void PackageModel::rebuild() {
    const auto bundles_before = m_bundleNodes.size();
    beginResetModel();
    m_bundles.beginResetModel();
    m_root = std::make_unique<Node>();
    m_bundleNodes.clear();
    const auto language = cachyos::installer::locale_language(m_selection.locale);
    for (const auto& group : m_groups | std::ranges::views::filter([this](const auto& entry) { return shown_in_tree(entry, m_selection); })) {
        m_root->add_child(make_group(group, m_selection, language));
    }
    const auto toggles = toggle_map(m_selection.netinstall_groups);
    for (auto& child : m_root->children) {
        decode(*child, std::nullopt, toggles, m_selection);
    }
    settle(*m_root);
    sync_shown(*m_root);
    // pre-order, as the cards read top to bottom
    auto collect = [this](this const auto& self, Node& node) -> void {
        if (node.is_group() && node.group->is_bundle) {
            m_bundleNodes.push_back(&node);
        }
        for (auto& child : node.children) {
            self(*child);
        }
    };
    collect(*m_root);
    m_bundles.endResetModel();
    endResetModel();
    if (bundles_before != m_bundleNodes.size()) {
        emit m_bundles.countChanged();
    }
}

void PackageModel::apply_selection() {
    const auto toggles = toggle_map(m_selection.netinstall_groups);
    for (auto& child : m_root->children) {
        decode(*child, std::nullopt, toggles, m_selection);
    }
    settle(*m_root);
    for (std::size_t row = 0; row < m_bundleNodes.size(); ++row) {
        if (const auto& node = *m_bundleNodes[row]; node.state != node.shown) {
            const auto idx = m_bundles.index(static_cast<int>(row));
            emit m_bundles.dataChanged(idx, idx, {BundleModel::CheckStateRole});
        }
    }
    notify_checks(*m_root);
}

// one dataChanged per run of changed siblings
void PackageModel::notify_checks(Node& parent) {
    auto& children   = parent.children;
    const auto moved = [](const std::unique_ptr<Node>& node) { return node->state != node->shown; };
    for (auto first = std::ranges::find_if(children, moved); first != children.end();) {
        const auto last = std::ranges::find_if_not(first, children.end(), moved);
        emit dataChanged(index_of(**first), index_of(**std::prev(last)), {Qt::CheckStateRole});
        for (auto& node : std::ranges::subrange(first, last)) {
            node->shown = node->state;
        }
        first = std::ranges::find_if(last, children.end(), moved);
    }
    for (auto& child : parent.children) {
        if (!child->children.empty()) {
            notify_checks(*child);
        }
    }
}

void PackageModel::edit(Node& node) {
    const auto toggles_before  = m_selection.netinstall_groups;
    const auto excluded_before = m_selection.excluded_packages;
    auto& excluded             = m_selection.excluded_packages;

    if (node.is_group()) {
        check_subtree(node, node.state != Qt::Checked, excluded);
    } else {
        check_package(node, excluded);
    }
    settle(*m_root);
    normalize(node.is_group() ? &node : node.parent, m_root.get());
    prune_exclusions(*m_root, excluded);

    // toggles naming no group stay; the shown groups' are rewritten, the rest are no-ops
    auto toggles = m_selection.netinstall_groups
        | std::ranges::views::filter([this](std::string_view toggle) { return !has_group(m_groups, toggle_name(toggle)); })
        | std::ranges::to<std::vector<std::string>>();
    for (const auto& child : m_root->children) {
        encode(*child, std::nullopt, m_selection, toggles);
    }
    m_selection.netinstall_groups = std::move(toggles);

    // the config is the truth: show what it now says
    apply_selection();
    if (m_selection.netinstall_groups != toggles_before || m_selection.excluded_packages != excluded_before) {
        emit edited();
    }
}

void PackageModel::toggle(const QModelIndex& index) {
    auto* node = node_at(index.model() == &m_filtered ? m_filtered.mapToSource(index) : index);
    if (node != nullptr && node->checkable()) {
        edit(*node);
    }
}

void PackageModel::toggleBundle(const QString& name) {
    if (const auto it = std::ranges::find(m_bundleNodes, name, &Node::name); it != m_bundleNodes.end() && (*it)->checkable()) {
        edit(**it);
    }
}

bool PackageModel::startsExpanded(const QModelIndex& index) const {
    const auto* node = node_at(index.model() == &m_filtered ? m_filtered.mapToSource(index) : index);
    return node != nullptr && node->is_group() && node->group->expanded;
}

void PackageModel::setSearch(const QString& search) {
    if (m_search == search) {
        return;
    }
    m_search = search;
    m_filtered.setFilterFixedString(search);
    emit searchChanged();
}

auto PackageModel::node_at(const QModelIndex& index) const -> Node* {
    return index.isValid() && index.model() == this ? static_cast<Node*>(index.internalPointer()) : nullptr;
}

auto PackageModel::index_of(const Node& node) const -> QModelIndex {
    return createIndex(node.row, 0, &node);
}

QModelIndex PackageModel::index(int row, int column, const QModelIndex& parent) const {
    if (!hasIndex(row, column, parent)) {
        return {};
    }
    const auto* owner = parent.isValid() ? node_at(parent) : m_root.get();
    return index_of(*owner->children[static_cast<std::size_t>(row)]);
}

QModelIndex PackageModel::parent(const QModelIndex& child) const {
    const auto* node = node_at(child);
    if (node == nullptr || node->parent == m_root.get()) {
        return {};
    }
    return index_of(*node->parent);
}

int PackageModel::rowCount(const QModelIndex& parent) const {
    if (parent.column() > 0) {
        return 0;
    }
    const auto* owner = parent.isValid() ? node_at(parent) : m_root.get();
    return owner != nullptr ? static_cast<int>(owner->children.size()) : 0;
}

int PackageModel::columnCount(const QModelIndex& /*parent*/) const {
    return 1;
}

QVariant PackageModel::data(const QModelIndex& index, int role) const {
    const auto* node = node_at(index);
    if (node == nullptr) {
        return {};
    }
    switch (role) {
    case Qt::DisplayRole:
        return node->name;
    case Qt::CheckStateRole:
        return static_cast<int>(node->state);
    case DescriptionRole:
        return node->description;
    case ImmutableRole:
        return node->immutable;
    case NoncheckableRole:
        return node->is_group() && node->group->noncheckable;
    case StartExpandedRole:
        return node->is_group() && node->group->expanded;
    case IsGroupRole:
        return node->is_group();
    case IconRole:
        return node->is_group() ? QString::fromStdString(node->group->icon) : QString{};
    case BundleRole:
        return node->is_group() && node->group->is_bundle;
    case SearchRole:
        return node->description.isEmpty() ? node->name : node->name + u'\n' + node->description;
    default:
        return {};
    }
}

Qt::ItemFlags PackageModel::flags(const QModelIndex& index) const {
    const auto* node = node_at(index);
    if (node == nullptr) {
        return Qt::NoItemFlags;
    }
    return node->checkable() ? (Qt::ItemIsEnabled | Qt::ItemIsUserCheckable) : Qt::ItemIsEnabled;
}

QHash<int, QByteArray> PackageModel::roleNames() const {
    return {
        {Qt::DisplayRole, "name"_ba},
        {Qt::CheckStateRole, "checkState"_ba},
        {DescriptionRole, "description"_ba},
        {ImmutableRole, "immutable"_ba},
        {NoncheckableRole, "noncheckable"_ba},
        {StartExpandedRole, "startExpanded"_ba},
        {IsGroupRole, "isGroup"_ba},
        {IconRole, "icon"_ba},
        {BundleRole, "bundle"_ba},
    };
}
