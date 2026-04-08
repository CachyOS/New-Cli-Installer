#ifndef CACHYOS_GUI_INSTALL_WORKER_HPP
#define CACHYOS_GUI_INSTALL_WORKER_HPP

#include "cachyos/installer_config.hpp"
#include "cachyos/session.hpp"
#include "cachyos/types.hpp"

#include <memory>       // for shared_ptr
#include <mutex>        // for mutex
#include <optional>     // for optional
#include <string_view>  // for string_view

#include <QString>
#include <QStringList>
#include <QThread>

// Written from any thread, drained by the GUI thread on a timer so a chatty
// install costs one model update per tick instead of one event per line.
class InstallFeed final {
 public:
    struct Progress {
        double fraction{};
        QString step;
    };
    struct Batch {
        QStringList lines;
        std::optional<Progress> progress;
    };

    explicit InstallFeed(qsizetype capacity) noexcept : m_capacity(capacity) { }

    void push_line(std::string_view line);
    void set_progress(double fraction, std::string_view step);
    [[nodiscard]] auto take() -> Batch;

 private:
    std::mutex m_mutex;
    qsizetype m_capacity;
    double m_fraction{};
    Batch m_pending;
};

// Runs the whole install through run_from_config, exactly like the headless CLI.
class InstallWorker final : public QThread {
    Q_OBJECT

 public:
    InstallWorker(cachyos::installer::InstallerConfig config, std::shared_ptr<InstallFeed> feed, QObject* parent = nullptr);
    // Cancels and joins: a destroyed worker never leaves a detached install behind.
    ~InstallWorker() override;

    void cancel() const noexcept { m_session.cancel(); }

    // Valid once finished() was emitted.
    [[nodiscard]] auto result() const -> const cachyos::installer::ValidationResult& { return m_result; }

 protected:
    void run() override;

 private:
    cachyos::installer::InstallerConfig m_config;
    std::shared_ptr<InstallFeed> m_feed;
    cachyos::installer::InstallSession m_session;
    cachyos::installer::ValidationResult m_result;
};

#endif  // CACHYOS_GUI_INSTALL_WORKER_HPP
