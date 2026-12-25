#include "thread_pool.hpp"
#include "monte_carlo.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

ThreadPool::ThreadPool(std::size_t thread_count, std::uint64_t seed)
{
    std::mt19937_64 seeds(seed);
    workers_.reserve(thread_count);

    try {
        for (std::size_t i = 0; i < thread_count; ++i) {
            workers_.emplace_back(&ThreadPool::runWorker, this, seeds());
        }
    } catch (...) {
        shutdown();
        throw;
    }
}

ThreadPool::~ThreadPool()
{
    shutdown();
}

void ThreadPool::start(const std::string& name, std::shared_ptr<const std::vector<Circle>> circles, std::uint64_t task_count, std::uint64_t tries_per_task)
{
    if (task_count == 0 || tries_per_task == 0 || task_count > std::numeric_limits<std::uint64_t>::max() / tries_per_task) {
        throw std::invalid_argument("Invalid number of trials");
    }

    const auto bounds = boundingBox(*circles);
    Calculation calculation{
        .circles_         = std::move(circles),
        .bounds_          = bounds,
        .tries_per_task_  = tries_per_task,
        .total_tries_     = task_count * tries_per_task,
        .tasks_to_start_  = task_count,
        .tasks_to_finish_ = task_count,
        .start_           = std::chrono::steady_clock::now(),
    };

    {
        std::lock_guard lock(mutex_);

        if (stopping_) {
            throw std::invalid_argument("Pool is stopped");
        }

        auto [entry, inserted] = calculations_.try_emplace(name, std::move(calculation));

        if (!inserted) {
            throw std::invalid_argument("Calculation already exists");
        }

        try {
            queue_.push(&entry->second);
        } catch (...) {
            calculations_.erase(entry);
            throw;
        }
    }

    work_available_.notify_all();
}

ThreadPool::Calculation* ThreadPool::nextTask()
{
    std::unique_lock lock(mutex_);
    work_available_.wait(lock, [this] { return stopping_ || !queue_.empty(); });

    if (queue_.empty()) {
        return nullptr;
    }

    auto* calculation = queue_.front();
    --calculation->tasks_to_start_;

    if (calculation->tasks_to_start_ == 0) {
        queue_.pop();
    }

    return calculation;
}

void ThreadPool::runWorker(std::uint64_t seed)
{
    std::mt19937_64 generator(seed);

    while (auto* calculation = nextTask()) {
        const auto hits = countHits(*calculation->circles_, calculation->bounds_, calculation->tries_per_task_, generator);
        finishTask(*calculation, hits);
    }
}

void ThreadPool::finishTask(Calculation& calculation, std::uint64_t hits)
{
    std::lock_guard lock(mutex_);
    calculation.hits_ += hits;
    --calculation.tasks_to_finish_;

    if (calculation.tasks_to_finish_ == 0) {
        const double width                                      = calculation.bounds_.right_ - calculation.bounds_.left_;
        const double height                                     = calculation.bounds_.top_ - calculation.bounds_.bottom_;
        const double area                                       = width * height * calculation.hits_ / calculation.total_tries_;
        const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - calculation.start_;
        calculation.result_                                     = CalculationResult{elapsed.count(), area};
    }
}

std::optional<CalculationResult> ThreadPool::result(const std::string& name)
{
    std::lock_guard lock(mutex_);
    return calculations_.at(name).result_;
}

bool ThreadPool::shutdown()
{
    {
        std::lock_guard lock(mutex_);

        if (stopping_) {
            return false;
        }

        stopping_ = true;
    }

    work_available_.notify_all();

    for (auto& worker : workers_) {
        worker.join();
    }

    return true;
}
