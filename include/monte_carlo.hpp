#pragma once

#include "geometry.hpp"

#include <random>

std::uint64_t countHits(const std::vector<Circle>& circles, Rectangle bounds, std::uint64_t tries, std::mt19937_64& generator);
