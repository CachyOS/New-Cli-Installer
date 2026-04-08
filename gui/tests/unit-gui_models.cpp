#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "KeyedListModel.hpp"
#include "LogModel.hpp"
#include "PackageModel.hpp"

// import gucc
#include "gucc/file_utils.hpp"

#include <algorithm>  // for ranges::all_of, ranges::contains, ranges::none_of, ranges::sort
#include <string>     // for string
#include <utility>    // for pair, move
#include <vector>     // for vector

using namespace Qt::StringLiterals;
using cachyos::installer::PackageSelection;
using gucc::profile::NetinstallGroup;
using Strings = std::vector<std::string>;

namespace {

[[nodiscard]] auto lines(const LogModel& model) -> QStringList {
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row) {
        out << model.data(model.index(row), Qt::DisplayRole).toString();
    }
    return out;
}

[[nodiscard]] auto sorted(Strings values) -> Strings {
    std::ranges::sort(values);
    return values;
}

// A: selected, a1 a2, visible subgroup s (s1), hidden subgroup h (h1)
// B: immutable; C: hidden and selected; D: handheld only; K, G: desktops, K with subgroup KA
// N: noncheckable around subgroup n; L: translated, with a `$LOCALE` package; X: bundle
[[nodiscard]] auto sample_groups() -> std::vector<NetinstallGroup> {
    return {
        {.name = "A", .selected = true, .packages = {"a1", "a2"}, .subgroups = {{.name = "s", .selected = true, .packages = {"s1"}}, {.name = "h", .selected = true, .hidden = true, .packages = {"h1"}}}},
        {.name = "B", .immutable = true, .packages = {"b1"}},
        {.name = "C", .selected = true, .hidden = true, .packages = {"c1"}},
        {.name = "D", .platform = "handheld", .selected = true, .packages = {"d1"}},
        {.name = "K", .desktop = "kde", .packages = {"k1", "k2"}, .subgroups = {{.name = "KA", .packages = {"ka1"}}}},
        {.name = "G", .desktop = "gnome", .packages = {"g1"}},
        {.name = "N", .noncheckable = true, .subgroups = {{.name = "n", .packages = {"n1"}}}},
        {.name = "L", .description = "English", .descriptions = {{"de", "Deutsch"}, {"pt_BR", "Brasileiro"}}, .packages = {"l1", "l-$LOCALE"}},
        {.name = "X", .description = "Extras", .icon = "star", .is_bundle = true, .packages = {"x1", "x2"}},
    };
}

[[nodiscard]] auto desktop_selection(Strings toggles = {}, Strings excluded = {}) -> PackageSelection {
    return {.platform = "desktop", .locale = "en_US.UTF-8", .desktop = "kde", .netinstall_groups = std::move(toggles), .excluded_packages = std::move(excluded)};
}

[[nodiscard]] auto names(const QAbstractItemModel& model, const QModelIndex& parent = {}) -> QStringList {
    QStringList out;
    for (int row = 0; row < model.rowCount(parent); ++row) {
        out << model.index(row, 0, parent).data(Qt::DisplayRole).toString();
    }
    return out;
}

[[nodiscard]] auto child(const QAbstractItemModel& model, const QString& name, const QModelIndex& parent = {}) -> QModelIndex {
    for (int row = 0; row < model.rowCount(parent); ++row) {
        if (const auto idx = model.index(row, 0, parent); idx.data(Qt::DisplayRole).toString() == name) {
            return idx;
        }
    }
    return {};
}

[[nodiscard]] auto state(const QModelIndex& index) -> int {
    return index.data(Qt::CheckStateRole).toInt();
}

// `name=state` depth first
void dump_states(const QAbstractItemModel& model, const QModelIndex& parent, QStringList& out) {
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto idx = model.index(row, 0, parent);
        out << u"%1=%2"_s.arg(idx.data(Qt::DisplayRole).toString()).arg(state(idx));
        dump_states(model, idx, out);
    }
}

[[nodiscard]] auto dump_states(const QAbstractItemModel& model) -> QStringList {
    QStringList out;
    dump_states(model, {}, out);
    return out;
}

void checked_packages(const QAbstractItemModel& model, const QModelIndex& parent, Strings& out) {
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto idx = model.index(row, 0, parent);
        if (!idx.data(PackageModel::IsGroupRole).toBool() && state(idx) == Qt::Checked) {
            out.push_back(idx.data(Qt::DisplayRole).toString().toStdString());
        }
        checked_packages(model, idx, out);
    }
}

// what resolve_package_set installs from what the model wrote
[[nodiscard]] auto resolved(const PackageModel& model, PackageSelection selection) -> Strings {
    selection.netinstall_groups = model.toggles();
    selection.excluded_packages = model.excluded();
    auto packages               = cachyos::installer::resolve_package_set(sample_groups(), selection);
    packages.critical.append_range(packages.optional);
    return sorted(std::move(packages.critical));
}

}  // namespace

TEST_CASE("KeyedListModel finds rows by key and resets only on change")
{
    KeyedListModel model;
    int resets{};
    QObject::connect(&model, &QAbstractItemModel::modelReset, &model, [&resets] { ++resets; });

    const QList<KeyedListModel::Row> rows{{.key = u"us"_s, .label = u"English (US)"_s}, {.key = u"de"_s, .label = u"German"_s}, {.key = u"us"_s, .label = u"dup"_s}};
    model.setRows(rows);
    CHECK_EQ(model.count(), 3);
    CHECK_EQ(model.indexOfKey(u"de"_s), 1);
    CHECK_EQ(model.indexOfKey(u"us"_s), 0);
    CHECK_EQ(model.indexOfKey(u"fr"_s), -1);
    CHECK_EQ(model.data(model.index(1), KeyedListModel::LabelRole).toString(), u"German"_s);

    model.setRows(rows);
    CHECK_EQ(resets, 1);

    model.setRows({});
    CHECK_EQ(model.count(), 0);
    CHECK_EQ(model.indexOfKey(u"de"_s), -1);
}

TEST_CASE("LogModel drops the oldest lines past its capacity")
{
    LogModel model{3};

    model.append({u"a"_s, u"b"_s});
    CHECK_EQ(lines(model), QStringList{u"a"_s, u"b"_s});

    model.append({u"c"_s, u"d"_s});
    CHECK_EQ(lines(model), QStringList{u"b"_s, u"c"_s, u"d"_s});

    model.append({u"1"_s, u"2"_s, u"3"_s, u"4"_s, u"5"_s});
    CHECK_EQ(lines(model), QStringList{u"3"_s, u"4"_s, u"5"_s});

    model.append({});
    CHECK_EQ(model.rowCount(), 3);
}

TEST_CASE("PackageModel shows the visible groups of the platform and the chosen desktop")
{
    PackageModel model;
    model.setSelection(desktop_selection());
    model.setGroups(sample_groups());

    CHECK_FALSE(model.loading());
    CHECK_EQ(names(model), QStringList{u"A"_s, u"B"_s, u"K"_s, u"N"_s, u"L"_s, u"X"_s});
    const auto group_a = child(model, u"A"_s);
    CHECK_EQ(names(model, group_a), QStringList{u"a1"_s, u"a2"_s, u"s"_s});
    CHECK(group_a.data(PackageModel::IsGroupRole).toBool());
    CHECK_FALSE(child(model, u"a1"_s, group_a).data(PackageModel::IsGroupRole).toBool());
    // English drops `$LOCALE` packages
    CHECK_EQ(names(model, child(model, u"L"_s)), QStringList{u"l1"_s});
    CHECK_EQ(dump_states(model), QStringList{u"A=2"_s, u"a1=2"_s, u"a2=2"_s, u"s=2"_s, u"s1=2"_s, u"B=0"_s, u"b1=0"_s, u"K=2"_s, u"k1=2"_s, u"k2=2"_s,
                                     u"KA=2"_s, u"ka1=2"_s, u"N=0"_s, u"n=0"_s, u"n1=0"_s, u"L=0"_s, u"l1=0"_s, u"X=0"_s, u"x1=0"_s, u"x2=0"_s});

    SUBCASE("the desktop group follows the desktop step and is read-only")
    {
        auto gnome    = desktop_selection();
        gnome.desktop = "gnome";
        model.setSelection(gnome);
        CHECK_EQ(names(model), QStringList{u"A"_s, u"B"_s, u"G"_s, u"N"_s, u"L"_s, u"X"_s});
        const auto group_g = child(model, u"G"_s);
        CHECK_EQ(state(group_g), Qt::Checked);
        CHECK(group_g.data(PackageModel::ImmutableRole).toBool());
        model.toggle(group_g);
        CHECK_EQ(state(group_g), Qt::Checked);
        CHECK(model.toggles().empty());
    }
    SUBCASE("handheld shows its own groups")
    {
        auto handheld     = desktop_selection();
        handheld.platform = "handheld";
        model.setSelection(handheld);
        CHECK(names(model).contains(u"D"_s));
    }
    SUBCASE("server takes no defaults and no desktop")
    {
        model.setSelection({.platform = "server", .locale = "en_US.UTF-8"});
        CHECK_EQ(names(model), QStringList{u"A"_s, u"B"_s, u"N"_s, u"L"_s, u"X"_s});
        CHECK_EQ(state(child(model, u"A"_s)), Qt::Unchecked);
    }
}

TEST_CASE("PackageModel propagates checks and signals only the rows that moved")
{
    PackageModel model;
    model.setSelection(desktop_selection());
    model.setGroups(sample_groups());

    int resets{};
    QList<std::pair<QModelIndex, QModelIndex>> ranges;
    QList<QList<int>> roles;
    QObject::connect(&model, &QAbstractItemModel::modelReset, &model, [&resets] { ++resets; });
    QObject::connect(&model, &QAbstractItemModel::dataChanged, &model, [&](const QModelIndex& first, const QModelIndex& last, const QList<int>& changed) {
        ranges.emplace_back(first, last);
        roles << changed;
    });
    const auto group_a = child(model, u"A"_s);
    const auto a1      = child(model, u"a1"_s, group_a);

    SUBCASE("unchecking a package makes its group partial and excludes the package")
    {
        model.toggle(a1);
        CHECK_EQ(state(a1), Qt::Unchecked);
        CHECK_EQ(state(group_a), Qt::PartiallyChecked);
        CHECK(model.toggles().empty());
        CHECK_EQ(model.excluded(), Strings{"a1"});
        CHECK_EQ(resets, 0);
        REQUIRE_EQ(ranges.size(), 2);
        CHECK_EQ(ranges[0], std::pair{group_a, group_a});
        CHECK_EQ(ranges[1], std::pair{a1, a1});
        CHECK(std::ranges::all_of(roles, [](const QList<int>& changed) { return changed == QList<int>{Qt::CheckStateRole}; }));

        SUBCASE("re-checking it removes the exclusion")
        {
            model.toggle(a1);
            CHECK(model.excluded().empty());
            CHECK_EQ(state(group_a), Qt::Checked);
        }
        SUBCASE("checking the partial group checks all of it")
        {
            model.toggle(group_a);
            CHECK(model.excluded().empty());
            CHECK_EQ(state(a1), Qt::Checked);
        }
    }
    SUBCASE("unchecking a group unchecks its subtree, hidden subgroups included")
    {
        model.toggle(group_a);
        CHECK_EQ(model.toggles(), Strings{"!A"});
        CHECK_EQ(state(group_a), Qt::Unchecked);
        CHECK_EQ(state(child(model, u"s"_s, group_a)), Qt::Unchecked);
        // A, then a1..s in one range, then s1
        REQUIRE_EQ(ranges.size(), 3);
        CHECK_EQ(ranges[1].first.row(), 0);
        CHECK_EQ(ranges[1].second.row(), 2);
        CHECK_EQ(resolved(model, desktop_selection()), sorted({"c1", "k1", "k2", "ka1"}));
    }
    SUBCASE("a subgroup checked under an unchecked parent leaves the parent partial")
    {
        model.toggle(group_a);
        model.toggle(child(model, u"s"_s, group_a));
        CHECK_EQ(model.toggles(), Strings{"!A", "s"});
        CHECK_EQ(state(group_a), Qt::PartiallyChecked);
    }
    SUBCASE("a package of an unchecked group checks the group with only that package")
    {
        const auto group_x = child(model, u"X"_s);
        model.toggle(child(model, u"x1"_s, group_x));
        CHECK_EQ(model.toggles(), Strings{"X"});
        CHECK_EQ(model.excluded(), Strings{"x2"});
        CHECK_EQ(state(group_x), Qt::PartiallyChecked);

        SUBCASE("unchecking it again is back to the defaults")
        {
            model.toggle(child(model, u"x1"_s, group_x));
            CHECK(model.toggles().empty());
            CHECK(model.excluded().empty());
            CHECK_EQ(state(group_x), Qt::Unchecked);
        }
    }
    SUBCASE("the desktop's packages and subgroups can be left out, its group cannot")
    {
        const auto group_k = child(model, u"K"_s);
        model.toggle(child(model, u"k1"_s, group_k));
        CHECK_EQ(model.excluded(), Strings{"k1"});
        CHECK_EQ(state(group_k), Qt::PartiallyChecked);
        model.toggle(group_k);
        CHECK_EQ(model.excluded(), Strings{"k1"});
        model.toggle(child(model, u"KA"_s, group_k));
        CHECK_EQ(model.toggles(), Strings{"!KA"});
    }
}

TEST_CASE("PackageModel refuses immutable and noncheckable rows")
{
    PackageModel model;
    model.setSelection(desktop_selection());
    model.setGroups(sample_groups());

    const auto group_b = child(model, u"B"_s);
    CHECK(group_b.data(PackageModel::ImmutableRole).toBool());
    CHECK_FALSE(model.flags(group_b).testFlag(Qt::ItemIsUserCheckable));
    model.toggle(group_b);
    CHECK_EQ(state(group_b), Qt::Unchecked);
    const auto b1 = child(model, u"b1"_s, group_b);
    CHECK(b1.data(PackageModel::ImmutableRole).toBool());
    model.toggle(b1);
    CHECK(model.toggles().empty());
    CHECK(model.excluded().empty());

    const auto group_n = child(model, u"N"_s);
    CHECK(group_n.data(PackageModel::NoncheckableRole).toBool());
    model.toggle(group_n);
    CHECK(model.toggles().empty());
    model.toggle(child(model, u"n"_s, group_n));
    CHECK_EQ(model.toggles(), Strings{"n"});
    CHECK_EQ(state(group_n), Qt::Checked);
}

TEST_CASE("PackageModel reloads what its edits wrote")
{
    PackageModel model;
    model.setSelection(desktop_selection());
    model.setGroups(sample_groups());

    const auto group_a = child(model, u"A"_s);
    model.toggle(child(model, u"a1"_s, group_a));
    model.toggle(child(model, u"s"_s, group_a));
    model.toggle(child(model, u"x1"_s, child(model, u"X"_s)));
    model.toggle(child(model, u"k2"_s, child(model, u"K"_s)));
    CHECK_EQ(model.toggles(), Strings{"!s", "X"});
    CHECK_EQ(sorted(model.excluded()), Strings{"a1", "k2", "x2"});
    const auto selection = desktop_selection(model.toggles(), model.excluded());

    PackageModel reloaded;
    reloaded.setSelection(selection);
    reloaded.setGroups(sample_groups());
    CHECK_EQ(dump_states(reloaded), dump_states(model));

    // what installs is what is checked, plus the hidden groups that follow theirs
    Strings shown{"c1", "h1"};
    checked_packages(model, {}, shown);
    CHECK_EQ(resolved(model, desktop_selection()), sorted(shown));

    SUBCASE("loading the same selection signals nothing")
    {
        int changes{};
        QObject::connect(&model, &QAbstractItemModel::dataChanged, &model, [&changes] { ++changes; });
        model.setSelection(selection);
        CHECK_EQ(changes, 0);
    }
}

TEST_CASE("PackageModel picks the description and `$LOCALE` packages of the system language")
{
    PackageModel model;
    model.setGroups(sample_groups());
    const auto described = [&model](std::string locale) {
        auto selection   = desktop_selection();
        selection.locale = std::move(locale);
        model.setSelection(selection);
        return child(model, u"L"_s).data(PackageModel::DescriptionRole).toString();
    };

    CHECK_EQ(described("de_DE.UTF-8"), u"Deutsch"_s);
    CHECK_EQ(names(model, child(model, u"L"_s)), QStringList{u"l1"_s, u"l-de"_s});
    CHECK_EQ(described("pt_BR.UTF-8"), u"Brasileiro"_s);
    CHECK_EQ(described("pt_PT.UTF-8"), u"English"_s);
    CHECK_EQ(described("fr_FR.UTF-8"), u"English"_s);
    CHECK_EQ(described(""), u"English"_s);
}

TEST_CASE("PackageModel bundle cards, search and loading")
{
    PackageModel model;
    CHECK(model.loading());
    model.setSelection(desktop_selection());
    model.setGroups(sample_groups());

    auto* bundles = model.bundles();
    REQUIRE_EQ(bundles->rowCount(), 1);
    const auto card = bundles->index(0);
    CHECK_EQ(card.data(BundleModel::NameRole).toString(), u"X"_s);
    CHECK_EQ(card.data(BundleModel::IconRole).toString(), u"star"_s);
    CHECK_EQ(card.data(BundleModel::DescriptionRole).toString(), u"Extras"_s);
    CHECK_EQ(card.data(BundleModel::CheckStateRole).toInt(), Qt::Unchecked);

    SUBCASE("a card toggles its group in the tree")
    {
        int card_changes{};
        QObject::connect(bundles, &QAbstractItemModel::dataChanged, bundles, [&card_changes] { ++card_changes; });
        model.toggleBundle(u"X"_s);
        CHECK_EQ(state(child(model, u"X"_s)), Qt::Checked);
        CHECK_EQ(card.data(BundleModel::CheckStateRole).toInt(), Qt::Checked);
        CHECK_EQ(model.toggles(), Strings{"X"});
        CHECK_EQ(card_changes, 1);
        model.toggle(child(model, u"x1"_s, child(model, u"X"_s)));
        CHECK_EQ(card.data(BundleModel::CheckStateRole).toInt(), Qt::PartiallyChecked);
    }
    SUBCASE("search matches names and descriptions in any case, and toggles reach the source")
    {
        auto* filtered = model.filtered();
        model.setSearch(u"EXTRAS"_s);
        CHECK_EQ(names(*filtered), QStringList{u"X"_s});
        CHECK_EQ(filtered->rowCount(filtered->index(0, 0)), 2);
        model.setSearch(u"ka1"_s);
        CHECK_EQ(names(*filtered), QStringList{u"K"_s});
        const auto subgroup = filtered->index(0, 0, filtered->index(0, 0));
        CHECK_EQ(subgroup.data(Qt::DisplayRole).toString(), u"KA"_s);
        model.toggle(subgroup);
        CHECK_EQ(model.toggles(), Strings{"!KA"});
    }
    SUBCASE("a failed load offers one retry at a time")
    {
        int retries{};
        QObject::connect(&model, &PackageModel::retryRequested, &model, [&retries] { ++retries; });
        model.setError(u"offline"_s);
        CHECK_FALSE(model.loading());
        CHECK_EQ(model.error(), u"offline"_s);
        model.retry();
        CHECK(model.loading());
        CHECK(model.error().isEmpty());
        model.retry();
        CHECK_EQ(retries, 1);
        model.setGroups(sample_groups());
        CHECK_FALSE(model.loading());
    }
}

TEST_CASE("PackageModel over the vendored net-profiles.toml")
{
    // tests run from the repo root
    auto groups = gucc::profile::parse_netinstall_groups(gucc::file_utils::read_whole_file("net-profiles.toml"));
    REQUIRE(groups);
    const auto all_groups = *groups;
    PackageModel model;
    model.setSelection(desktop_selection());
    model.setGroups(std::move(*groups));

    const auto top = names(model);
    CHECK(top.contains(u"KDE-Desktop"_s));
    CHECK_FALSE(top.contains(u"GNOME-Desktop"_s));
    CHECK_FALSE(top.contains(u"CachyOS Handhelds"_s));
    CHECK(std::ranges::none_of(top, [](const QString& name) { return name.contains(u"(hidden"_s); }));

    model.toggle(child(model, u"CachyOS shell configuration"_s));
    model.toggle(child(model, u"ark"_s, child(model, u"KDE-Desktop"_s)));
    model.toggle(child(model, u"Printing-Support"_s));
    CHECK_EQ(model.excluded(), Strings{"ark"});

    // what the tree shows checked is installed, what was left out is not
    auto resolved = cachyos::installer::resolve_package_set(all_groups, desktop_selection(model.toggles(), model.excluded()));
    resolved.critical.append_range(resolved.optional);
    Strings checked;
    checked_packages(model, {}, checked);
    CHECK(std::ranges::all_of(checked, [&resolved](const std::string& name) { return std::ranges::contains(resolved.critical, name); }));
    CHECK_FALSE(std::ranges::contains(resolved.critical, "ark"));

    PackageModel reloaded;
    reloaded.setSelection(desktop_selection(model.toggles(), model.excluded()));
    reloaded.setGroups(all_groups);
    CHECK_EQ(dump_states(reloaded), dump_states(model));
}
