#ifndef CACHYOS_GUI_LOG_MODEL_HPP
#define CACHYOS_GUI_LOG_MODEL_HPP

#include <deque>  // for deque

#include <QAbstractListModel>
#include <QStringList>
#include <QtQmlIntegration>

// Ring buffer of log lines; the oldest lines drop out once `capacity` is reached.
class LogModel final : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("owned by InstallerBackend")

 public:
    static constexpr qsizetype kDefaultCapacity = 20000;

    explicit LogModel(qsizetype capacity = kDefaultCapacity, QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void append(QStringList lines);

 private:
    qsizetype m_capacity;
    std::deque<QString> m_lines;
};

#endif  // CACHYOS_GUI_LOG_MODEL_HPP
