#include "InstallWorker.hpp"

#include "cachyos/run_from_config.hpp"

// import gucc
#include "gucc/process.hpp"

#include <utility>  // for move, exchange

namespace {

class FeedObserver final : public cachyos::installer::InstallObserver {
 public:
    explicit FeedObserver(InstallFeed& feed) noexcept : m_feed(feed) { }

    void on_progress(const cachyos::installer::ProgressEvent& event) noexcept override {
        m_feed.set_progress(event.fraction, event.message);
    }

 private:
    InstallFeed& m_feed;
};

}  // namespace

void InstallFeed::push_line(std::string_view line) {
    const std::scoped_lock lock{m_mutex};
    if (m_pending.lines.size() >= m_capacity) {
        m_pending.lines.removeFirst();
    }
    m_pending.lines.append(QString::fromUtf8(line.data(), static_cast<qsizetype>(line.size())));
}

void InstallFeed::set_progress(double fraction, std::string_view step) {
    const std::scoped_lock lock{m_mutex};
    // negative means indeterminate: the bar stays where it is
    if (fraction >= 0.0) {
        m_fraction = fraction;
    }
    m_pending.progress = Progress{
        .fraction = m_fraction,
        .step     = QString::fromUtf8(step.data(), static_cast<qsizetype>(step.size())),
    };
}

auto InstallFeed::take() -> Batch {
    const std::scoped_lock lock{m_mutex};
    return std::exchange(m_pending, {});
}

InstallWorker::InstallWorker(cachyos::installer::InstallerConfig config, std::shared_ptr<InstallFeed> feed, QObject* parent)
  : QThread(parent), m_config(std::move(config)), m_feed(std::move(feed)), m_session(gucc::utils::default_runner()) {
}

InstallWorker::~InstallWorker() {
    // the runner is global: a finished worker must not cancel later commands
    if (isRunning()) {
        cancel();
    }
    wait();
}

void InstallWorker::run() {
    FeedObserver observer{*m_feed};
    const auto handle = m_session.add_observer(observer);
    m_result          = cachyos::installer::run_from_config(m_config, m_session);
}
