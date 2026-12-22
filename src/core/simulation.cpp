#include "agent2d/simulation.hpp"

#include <bit>

namespace agent2d {
namespace {

constexpr std::uint64_t fnv_prime = 1099511628211ULL;

} // namespace

Simulation::Simulation(std::vector<SceneObject> objects, std::uint64_t seed)
    : objects_(std::move(objects)), checksum_(14695981039346656037ULL ^ seed) {}

void Simulation::advance() {
    for (auto& object : objects_) {
        object.x += object.velocity_x * fixed_step_seconds;
        object.y += object.velocity_y * fixed_step_seconds;
        mix(object.x);
        mix(object.y);
    }
    ++steps_;
}

const std::vector<SceneObject>& Simulation::objects() const noexcept {
    return objects_;
}

std::uint64_t Simulation::steps() const noexcept {
    return steps_;
}

std::uint64_t Simulation::checksum() const noexcept {
    return checksum_;
}

void Simulation::mix(double value) noexcept {
    checksum_ ^= std::bit_cast<std::uint64_t>(value);
    checksum_ *= fnv_prime;
}

} // namespace agent2d
