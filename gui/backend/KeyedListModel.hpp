#ifndef CACHYOS_GUI_KEYED_LIST_MODEL_HPP
#define CACHYOS_GUI_KEYED_LIST_MODEL_HPP

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QString>
#include <QtQmlIntegration>

// Read-only combo/list rows picked by a stable key; QML binds `currentIndex: model.indexOfKey(value)`.
class KeyedListModel final : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("owned by InstallerBackend")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

 public:
    enum Role : int {
        KeyRole = Qt::UserRole + 1,
        LabelRole,
        DetailRole,
    };

    struct Row {
        QString key;
        QString label;
        QString detail;

        bool operator==(const Row&) const = default;
    };

    using QAbstractListModel::QAbstractListModel;

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }
    // -1 when absent; the first row wins on duplicate keys.
    Q_INVOKABLE [[nodiscard]] int indexOfKey(const QString& key) const { return m_index.value(key, -1); }

    // Resets only when the rows differ.
    void setRows(QList<Row> rows);

 signals:
    void countChanged();

 private:
    QList<Row> m_rows;
    QHash<QString, int> m_index;
};

#endif  // CACHYOS_GUI_KEYED_LIST_MODEL_HPP
