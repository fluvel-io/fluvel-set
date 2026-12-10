// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QFuture>
#include <QPromise>
#include <QThreadPool>

#include <memory>
#include <utility>

namespace fluvel
{

/**
 * @brief Runs @p job in a thread of the global pool and gives its future.
 *
 * @p job receives the promise of the future (QPromise<T>&): it adds its result to it, reports
 * its progress with it and checks QPromise::isCanceled() to stop early. The promise is started
 * before the job and finished after it. Follow the future with a QFutureWatcher, whose signals
 * come in the thread of the watcher.
 *
 * The job runs after the caller has gone on: it must not use an object that may be destroyed
 * meanwhile (a window, a controller). It keeps what it needs by value; cancelling the future
 * then stops it without waiting for it.
 *
 * QFuture, QPromise and QThreadPool belong to Qt Core: no other Qt module is needed (this is
 * what QtConcurrent::run() does with a promise).
 */
template <typename T, typename Job>
QFuture<T> runInPool(Job job)
{
    // Shared: the task of the pool is copied, and a promise cannot be.
    auto promise = std::make_shared<QPromise<T>>();
    QFuture<T> future = promise->future();

    QThreadPool::globalInstance()->start(
        [promise, job = std::move(job)]() mutable
        {
            promise->start();
            job(*promise);
            promise->finish();
        });

    return future;
}

} // namespace fluvel
