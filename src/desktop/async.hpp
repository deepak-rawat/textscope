#pragma once

#include "core/core.hpp"
#include <QFutureWatcher>
#include <QtConcurrent>
#include <exception>

namespace textscope {
template <typename T> struct TaskResult {
    std::optional<T> value;
    QString error;
};

template <typename T, typename Work, typename Done>
void runAsync(QObject *owner, Work work, Done done) {
    auto *watcher = new QFutureWatcher<TaskResult<T>>(owner);
    QObject::connect(watcher, &QFutureWatcher<TaskResult<T>>::finished, owner,
                     [watcher, done = std::move(done)]() mutable {
                         auto result = watcher->result();
                         watcher->deleteLater();
                         done(std::move(result));
                     });
    watcher->setFuture(QtConcurrent::run([work = std::move(work)]() mutable {
        TaskResult<T> result;
        try {
            result.value.emplace(work());
        } catch (const std::exception &error) {
            result.error = QString::fromUtf8(error.what());
        }

        return result;
    }));
}

inline CancelFlag newCancel() {
    return std::make_shared<std::atomic_bool>(false);
}
inline void cancel(const CancelFlag &flag) {
    if (flag)
        flag->store(true);
}

}
