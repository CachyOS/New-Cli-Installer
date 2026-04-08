#include "KeyedListModel.hpp"

#include <ranges>   // for ranges::views
#include <utility>  // for move

using namespace Qt::StringLiterals;

int KeyedListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant KeyedListModel::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }
    const auto& row = m_rows.at(index.row());
    switch (role) {
    case KeyRole:
        return row.key;
    case Qt::DisplayRole:
    case LabelRole:
        return row.label;
    case DetailRole:
        return row.detail;
    default:
        return {};
    }
}

QHash<int, QByteArray> KeyedListModel::roleNames() const {
    return {{KeyRole, "key"_ba}, {LabelRole, "label"_ba}, {DetailRole, "detail"_ba}};
}

void KeyedListModel::setRows(QList<Row> rows) {
    if (rows == m_rows) {
        return;
    }
    const auto old_count = count();
    beginResetModel();
    m_rows = std::move(rows);
    m_index.clear();
    m_index.reserve(m_rows.size());
    for (const auto [row, entry] : m_rows | std::ranges::views::enumerate) {
        m_index.try_emplace(entry.key, static_cast<int>(row));
    }
    endResetModel();
    if (count() != old_count) {
        emit countChanged();
    }
}
