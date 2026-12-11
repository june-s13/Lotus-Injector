#include "lotus/core/InjectionManager.hpp"

#include "lotus/core/Logger.hpp"

#include <chrono>
#include <utility>

namespace lotus {

InjectionManager::InjectionManager() : worker_(&InjectionManager::workerLoop, this) {}

InjectionManager::~InjectionManager() {
    running_ = false;
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void InjectionManager::submit(InjectionRequest request) {
    {
        std::lock_guard lock(mutex_);
        queue_.push_back(std::move(request));
    }
    cv_.notify_one();
}

bool InjectionManager::busy() const {
    std::lock_guard lock(mutex_);
    return inFlight_ || !queue_.empty();
}

std::size_t InjectionManager::pending() const {
    std::lock_guard lock(mutex_);
    return queue_.size() + (inFlight_ ? 1 : 0);
}

std::vector<CompletedInjection> InjectionManager::drain() {
    std::lock_guard lock(mutex_);
    return std::exchange(completed_, {});
}

void InjectionManager::workerLoop() {
    while (running_) {
        InjectionRequest request;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return !queue_.empty() || !running_; });
            if (!running_ && queue_.empty()) {
                return;
            }
            request = std::move(queue_.front());
            queue_.pop_front();
            inFlight_ = true;
        }

        const auto start = std::chrono::steady_clock::now();
        InjectionResult result;

        if (auto injector = makeInjector(request.method)) {
            LOTUS_INFO("Injecting '{}' into pid {} via {}",
                       request.dllPath,
                       request.pid,
                       describe(request.method).name);
            result = injector->inject(request);
        } else {
            result = InjectionResult::fail("No injector implementation for the selected method");
        }

        result.elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start);

        if (result.success) {
            LOTUS_INFO("Success: {} ({} ms)", result.message, result.elapsed.count());
        } else {
            LOTUS_ERROR("Failed: {}", result.message);
        }

        if (request.options.postInjectDelayMs > 0) {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(request.options.postInjectDelayMs));
        }

        {
            std::lock_guard lock(mutex_);
            completed_.push_back({std::move(request), std::move(result)});
            inFlight_ = false;
        }
    }
}

} // namespace lotus
