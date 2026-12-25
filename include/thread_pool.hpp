#pragma once

#include "geometry.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>

struct CalculationResult {
    double milliseconds_;
    double area_;
};

class ThreadPool
{
public:
    ThreadPool(std::size_t thread_count, std::uint64_t seed);
    ~ThreadPool();

    void start(const std::string& name, std::shared_ptr<const std::vector<Circle>> circles, std::uint64_t task_count, std::uint64_t tries_per_task);
    std::optional<CalculationResult> result(const std::string& name);
    bool shutdown();

private:
    struct Calculation {
        std::shared_ptr<const std::vector<Circle>> circles_;
        Rectangle bounds_;
        std::uint64_t tries_per_task_;
        std::uint64_t total_tries_;
        std::uint64_t tasks_to_start_;
        std::uint64_t tasks_to_finish_;
        std::chrono::steady_clock::time_point start_;
        std::uint64_t hits_ = 0;
        std::optional<CalculationResult> result_;
    };

    void runWorker(std::uint64_t seed);
    Calculation* nextTask();
    void finishTask(Calculation& calculation, std::uint64_t hits);

    std::mutex mutex_;
    std::condition_variable work_available_;
    bool stopping_ = false;
    std::unordered_map<std::string, Calculation> calculations_;
    std::queue<Calculation*> queue_;
    std::vector<std::thread> workers_;
};
