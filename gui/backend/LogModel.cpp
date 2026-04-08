#include "LogModel.hpp"

#include <utility>  // for move

using namespace Qt::StringLiterals;

LogModel::LogModel(qsizetype capacity, QObject* parent)
  : QAbstractListModel(parent), m_capacity(capacity) {
}

int LogModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_lines.size());
}

QVariant LogModel::data(const QModelIndex& index, int role) const {
    if (role != Qt::DisplayRole || !checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }
    return m_lines[static_cast<std::size_t>(index.row())];
}

QHash<int, QByteArray> LogModel::roleNames() const {
    return {{Qt::DisplayRole, "line"_ba}};
}

void LogModel::append(QStringList lines) {
    if (lines.size() > m_capacity) {
        lines = lines.sliced(lines.size() - m_capacity);
    }
    if (lines.isEmpty()) {
        return;
    }

    const auto size     = static_cast<qsizetype>(m_lines.size());
    const auto overflow = size + lines.size() - m_capacity;
    if (overflow > 0) {
        beginRemoveRows({}, 0, static_cast<int>(overflow - 1));
        m_lines.erase(m_lines.begin(), m_lines.begin() + overflow);
        endRemoveRows();
    }

    const auto first = static_cast<int>(m_lines.size());
    beginInsertRows({}, first, first + static_cast<int>(lines.size()) - 1);
    for (auto& line : lines) {
        m_lines.push_back(std::move(line));
    }
    endInsertRows();
}
