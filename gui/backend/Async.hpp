#ifndef CACHYOS_GUI_ASYNC_HPP
#define CACHYOS_GUI_ASYNC_HPP

#include <type_traits>  // for invoke_result_t
#include <utility>      // for move

#include <QFutureWatcher>
#include <QThreadPool>
#include <QtConcurrentRun>

// Runs @p work on @p pool and hands its result to @p done on @p context's thread.
// @p work must not capture @p context: if @p context dies first the result is dropped.
template <class Work, class Done>
void run_async(QObject* context, QThreadPool* pool, Work work, Done done) {
    using Result  = std::invoke_result_t<Work>;
    auto* watcher = new QFutureWatcher<Result>(context);
    QObject::connect(watcher, &QFutureWatcherBase::finished, context, [watcher, done = std::move(done)] mutable {
        done(watcher->future().takeResult());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run(pool, std::move(work)));
}

template <class Work, class Done>
void run_async(QObject* context, Work work, Done done) {
    run_async(context, QThreadPool::globalInstance(), std::move(work), std::move(done));
}

#endif  // CACHYOS_GUI_ASYNC_HPP
