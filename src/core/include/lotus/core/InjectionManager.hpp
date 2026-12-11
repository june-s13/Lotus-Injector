#pragma once

#include "lotus/core/Injector.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace lotus {

/// A request paired with its outcome, handed back to the UI.
struct CompletedInjection {
    InjectionRequest request;
    InjectionResult result;
};

/// Runs injections on a background worker so the GUI never blocks.
///
/// This is the "responsive UI" piece: the window thread calls `submit()` and
/// keeps rendering; each frame it calls `drain()` to collect finished jobs.
/// Jobs run one at a time (injecting concurrently into the same target invites
/// races), but the queue lets the user line several up.
class InjectionManager {
public:
    InjectionManager();
    ~InjectionManager();

    InjectionManager(const InjectionManager&) = delete;
    InjectionManager& operator=(const InjectionManager&) = delete;

    /// Queue a request. Returns immediately.
    void submit(InjectionRequest request);

    /// True while a job is queued or in flight.
    [[nodiscard]] bool busy() const;

    /// Number of jobs waiting or running.
    [[nodiscard]] std::size_t pending() const;

    /// Collect everything finished since the last call (non-blocking).
    [[nodiscard]] std::vector<CompletedInjection> drain();

private:
    void workerLoop();

    std::thread worker_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;

    std::deque<InjectionRequest> queue_;
    std::vector<CompletedInjection> completed_;
    std::atomic<bool> running_{true};
    std::atomic<bool> inFlight_{false};
};

} // namespace lotus
