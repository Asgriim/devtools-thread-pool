#include "geometry.hpp"
#include "thread_pool.hpp"

#include <array>
#include <format>
#include <functional>
#include <iostream>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

using Words = std::vector<std::string>;

static void checkSize(const Words& words, std::size_t expected)
{
    if (words.size() != expected) {
        throw std::invalid_argument("Wrong number of arguments");
    }
}

static void checkName(const std::string& name)
{
    if (!std::isalpha(name.front(), std::locale::classic())) {
        throw std::invalid_argument("Invalid name");
    }
}

template <typename Integer>
static Integer parseInteger(const std::string& token)
{
    std::istringstream input(token);
    Integer value;
    input >> value;

    if (input.fail() || !input.eof()) {
        throw std::invalid_argument("Expected an integer");
    }

    return value;
}

static void printCircle(const Circle& circle)
{
    std::cout << std::format("{} ({} {})\n", circle.radius_, circle.x_, circle.y_);
}

static void printBounds(const Rectangle& bounds)
{
    std::cout << std::format("({} {}) ({} {})\n", bounds.left_, bounds.bottom_, bounds.right_, bounds.top_);
}

class Commands
{
public:
    Commands(std::size_t thread_count, std::uint64_t seed)
        : pool_(thread_count, seed)
    {
    }

    void execute(const Words& words);

private:
    void addCircle(const Words& words);
    void addSet(const Words& words);
    void showCircle(const Words& words);
    void showSet(const Words& words);
    void showFrame(const Words& words);
    void showSetFrame(const Words& words);
    void startCalculation(const Words& words);
    void showStatus(const Words& words);
    void shutdown(const Words& words);

    std::unordered_map<std::string, Circle> circles_;
    std::unordered_map<std::string, std::shared_ptr<const std::vector<Circle>>> sets_;
    ThreadPool pool_;
};

void Commands::addCircle(const Words& words)
{
    checkSize(words, 5);
    const auto& name = words[1];
    checkName(name);

    const Circle circle{parseInteger<int>(words[2]), parseInteger<int>(words[3]), parseInteger<int>(words[4])};

    if (circle.radius_ <= 0 || circles_.contains(name)) {
        throw std::invalid_argument("Invalid circle");
    }

    circles_.emplace(name, circle);
}

void Commands::addSet(const Words& words)
{
    if (words.size() < 3) {
        throw std::invalid_argument("Missing set arguments");
    }

    const auto& name = words[1];
    checkName(name);
    const auto size = parseInteger<std::int64_t>(words[2]);

    if (size <= 0 || static_cast<std::size_t>(size) != words.size() - 3 || sets_.contains(name)) {
        throw std::invalid_argument("Invalid set");
    }

    std::vector<Circle> circles;
    circles.reserve(size);

    for (std::size_t i = 3; i < words.size(); ++i) {
        circles.push_back(circles_.at(words[i]));
    }

    sets_.emplace(name, std::make_shared<const std::vector<Circle>>(std::move(circles)));
}

void Commands::showCircle(const Words& words)
{
    checkSize(words, 2);
    printCircle(circles_.at(words[1]));
}

void Commands::showSet(const Words& words)
{
    checkSize(words, 2);

    for (const auto& circle : *sets_.at(words[1])) {
        printCircle(circle);
    }
}

void Commands::showFrame(const Words& words)
{
    checkSize(words, 2);
    printBounds(boundingBox(circles_.at(words[1])));
}

void Commands::showSetFrame(const Words& words)
{
    checkSize(words, 2);
    printBounds(boundingBox(*sets_.at(words[1])));
}

void Commands::startCalculation(const Words& words)
{
    checkSize(words, 5);
    const auto& name = words[1];
    checkName(name);

    const auto& circles       = sets_.at(words[2]);
    const auto task_count     = parseInteger<std::int64_t>(words[3]);
    const auto tries_per_task = parseInteger<std::int64_t>(words[4]);

    if (task_count <= 0 || tries_per_task <= 0) {
        throw std::invalid_argument("Invalid calculation parameters");
    }

    pool_.start(name, circles, task_count, tries_per_task);
}

void Commands::showStatus(const Words& words)
{
    checkSize(words, 2);
    const auto result = pool_.result(words[1]);

    if (result) {
        std::cout << std::format("{:.3f} {:.3f}\n", result->milliseconds_, result->area_);
    } else {
        std::cout << "<IN PROGRESS>\n";
    }
}

void Commands::shutdown(const Words& words)
{
    checkSize(words, 1);

    if (!pool_.shutdown()) {
        throw std::invalid_argument("Pool is already stopped");
    }
}

void Commands::execute(const Words& words)
{
    using namespace std::string_view_literals;

    static constexpr std::array handlers{
        std::pair{"circle"sv, &Commands::addCircle},
        std::pair{"set"sv, &Commands::addSet},
        std::pair{"show"sv, &Commands::showCircle},
        std::pair{"showset"sv, &Commands::showSet},
        std::pair{"frame"sv, &Commands::showFrame},
        std::pair{"frameset"sv, &Commands::showSetFrame},
        std::pair{"area-pool"sv, &Commands::startCalculation},
        std::pair{"status"sv, &Commands::showStatus},
        std::pair{"shutdown"sv, &Commands::shutdown},
    };

    if (words.empty()) {
        throw std::invalid_argument("Empty command");
    }

    for (const auto& [name, handle] : handlers) {
        if (name == words.front()) {
            std::invoke(handle, *this, words);
            return;
        }
    }

    std::cout << "<UNKNOWN COMMAND>\n";
}

static void readCommands(Commands& commands)
{
    std::string line;

    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        Words words;
        std::string word;

        while (input >> word) {
            words.push_back(word);
        }

        try {
            commands.execute(words);
        } catch (const std::exception&) {
            std::cout << "<INVALID COMMAND>\n";
        }
    }
}

int main(int argc, char** argv)
{
    if (argc != 2 && argc != 3) {
        std::cerr << "Usage: lab <threads> [seed]\n";
        return 1;
    }

    try {
        const auto thread_count = parseInteger<std::int64_t>(argv[1]);

        if (thread_count <= 0) {
            throw std::invalid_argument("Thread count must be positive");
        }

        std::int64_t seed = 0;

        if (argc == 3) {
            seed = parseInteger<std::int64_t>(argv[2]);

            if (seed < 0) {
                throw std::invalid_argument("Seed must be nonnegative");
            }
        }

        Commands commands(thread_count, seed);
        readCommands(commands);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
