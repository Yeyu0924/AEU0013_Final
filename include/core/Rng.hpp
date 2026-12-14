#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace pz {

class Rng {
public:
    explicit Rng(std::uint32_t seed);
    explicit Rng(const std::string& seed);

    static std::uint64_t HashString(const std::string& value);

    // Inclusive range. Throws std::invalid_argument if min > max.
    int UniformInt(int min, int max);
    // Returns a value in [0, 1).
    float UniformFloat();
    // chance <= 0 is false; chance >= 1 is true; NaN is false.
    bool Chance(double chance);

    template <typename Container>
    const typename Container::value_type& Choose(const Container& container) {
        const auto size = std::distance(std::begin(container), std::end(container));
        if (size <= 0) {
            throw std::invalid_argument("cannot choose from an empty container");
        }
        if (static_cast<std::uintmax_t>(size) > static_cast<std::uintmax_t>(std::numeric_limits<int>::max())) {
            throw std::length_error("container is too large for deterministic index selection");
        }
        auto it = std::begin(container);
        std::advance(it, UniformInt(0, static_cast<int>(size - 1)));
        return *it;
    }

    template <typename Container>
    std::vector<typename Container::value_type> Sample(const Container& container, std::size_t count) {
        using Value = typename Container::value_type;
        std::vector<Value> values(std::begin(container), std::end(container));
        if (count > values.size()) {
            throw std::invalid_argument("sample size exceeds container size");
        }
        if (values.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw std::length_error("container is too large for deterministic index selection");
        }
        for (std::size_t i = 0; i < count; ++i) {
            const int selected = UniformInt(static_cast<int>(i), static_cast<int>(values.size() - 1));
            using std::swap;
            swap(values[i], values[static_cast<std::size_t>(selected)]);
        }
        values.resize(count);
        return values;
    }

    // In-place Fisher-Yates shuffle for random-access containers (e.g. vector/array/deque).
    template <typename Container>
    void Shuffle(Container& container) {
        auto first = std::begin(container);
        const auto size = std::distance(first, std::end(container));
        if (size < 2) return;
        if (static_cast<std::uintmax_t>(size) >
            static_cast<std::uintmax_t>(std::numeric_limits<int>::max())) {
            throw std::length_error("container is too large for deterministic index selection");
        }

        using Difference = typename std::iterator_traits<decltype(first)>::difference_type;
        for (Difference remaining = size; remaining > 1; --remaining) {
            const int selected = UniformInt(0, static_cast<int>(remaining - 1));
            std::iter_swap(first + (remaining - 1), first + static_cast<Difference>(selected));
        }
    }

private:
    std::mt19937 engine_;
};

} // namespace pz
