#pragma once

#include "agent2d/project.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace agent2d {

class Simulation {
public:
    static constexpr double fixed_step_seconds = 1.0 / 60.0;

    Simulation(std::vector<SceneObject> objects, std::uint64_t seed);

    void advance();
    [[nodiscard]] const std::vector<SceneObject>& objects() const noexcept;
    [[nodiscard]] std::uint64_t steps() const noexcept;
    [[nodiscard]] std::uint64_t checksum() const noexcept;

private:
    void mix(double value) noexcept;

    std::vector<SceneObject> objects_;
    std::uint64_t steps_{};
    std::uint64_t checksum_;
};

} // namespace agent2d
