#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace agent2d {

struct Diagnostic {
    std::string severity;
    std::string code;
    std::string message;
    std::string path;
};

struct SceneObject {
    std::string id;
    double x{};
    double y{};
    double width{0.25};
    double height{0.25};
    double velocity_x{};
    double velocity_y{};
    std::array<double, 3> color{0.2, 0.7, 1.0};
};

struct Asset {
    std::filesystem::path path;
    std::vector<std::byte> contents;
};

struct Scene {
    std::filesystem::path path;
    std::vector<SceneObject> objects;
    std::vector<Asset> assets;
};

struct Project {
    std::string name;
    std::filesystem::path path;
    Scene scene;
};

struct ProjectLoadResult {
    std::optional<Project> project;
    std::vector<Diagnostic> diagnostics;

    [[nodiscard]] bool ok() const noexcept;
};

[[nodiscard]] ProjectLoadResult load_project(const std::filesystem::path& project_path);

} // namespace agent2d
