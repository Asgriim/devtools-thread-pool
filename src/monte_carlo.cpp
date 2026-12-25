#include "monte_carlo.hpp"

std::uint64_t countHits(const std::vector<Circle>& circles, Rectangle bounds, std::uint64_t tries, std::mt19937_64& generator)
{
    std::uniform_real_distribution<double> sample_x(bounds.left_, bounds.right_);
    std::uniform_real_distribution<double> sample_y(bounds.bottom_, bounds.top_);
    std::uint64_t hits = 0;

    for (std::uint64_t i = 0; i < tries; ++i) {
        const double x = sample_x(generator);
        const double y = sample_y(generator);

        for (const auto& circle : circles) {
            if (containsPoint(circle, x, y)) {
                ++hits;
                break;
            }
        }
    }

    return hits;
}
