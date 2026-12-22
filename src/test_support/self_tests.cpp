#include "agent2d/project.hpp"
#include "agent2d/self_tests.hpp"
#include "agent2d/simulation.hpp"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace agent2d {
namespace {

using Json = nlohmann::json;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void write_json(const std::filesystem::path& path, const Json& value) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        throw std::runtime_error("Could not create test fixture: " + path.string());
    }
    output << value.dump(2);
    if (!output) {
        throw std::runtime_error("Could not write test fixture: " + path.string());
    }
}

std::filesystem::path create_fixture(const std::filesystem::path& root, const Json& scene) {
    const auto project_dir = root / "valid";
    write_json(project_dir / "project.json", {
        {"version", 1},
        {"name", "Self test"},
        {"scene", "scenes/main.json"}
    });
    write_json(project_dir / "scenes/main.json", scene);
    std::filesystem::create_directories(project_dir / "assets");
    std::ofstream asset(project_dir / "assets/data.bin", std::ios::binary);
    asset << "engine asset";
    if (!asset) {
        throw std::runtime_error("Could not write test asset.");
    }
    return project_dir / "project.json";
}

Json valid_scene() {
    return {
        {"version", 1},
        {"objects", Json::array({
            {
                {"id", "moving-box"},
                {"x", -0.5},
                {"y", 0.25},
                {"width", 0.5},
                {"height", 0.5},
                {"velocityX", 0.75},
                {"velocityY", -0.25},
                {"color", Json::array({0.2, 0.7, 1.0})}
            }
        })},
        {"assets", Json::array({"../assets/data.bin"})}
    };
}

} // namespace

SelfTestReport run_self_tests() {
    SelfTestReport report;
    const auto root = std::filesystem::temp_directory_path()
        / ("agent2d-self-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        std::filesystem::create_directories(root);
    } catch (const std::exception& error) {
        report.failed.push_back(std::string("temporary directory: ") + error.what());
        return report;
    }
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }
    } cleanup{root};

    const auto run = [&report](const std::string& name, const auto& test) {
        try {
            test();
            report.passed.push_back(name);
        } catch (const std::exception& error) {
            report.failed.push_back(name + ": " + error.what());
        }
    };

    run("project and asset loading", [&] {
        const auto project_file = create_fixture(root / "load", valid_scene());
        const auto loaded = load_project(project_file);
        require(loaded.ok(), "A valid project with a small asset should load.");
        require(loaded.project->scene.objects.size() == 1U, "The scene object was not retained.");
        require(loaded.project->scene.assets.size() == 1U, "The referenced asset was not retained.");
        require(loaded.project->scene.assets.front().contents.size() == 12U, "Asset bytes were not read.");
    });

    run("duplicate object id rejection", [&] {
        Json scene = valid_scene();
        scene["objects"].push_back(scene["objects"][0]);
        const auto project_file = create_fixture(root / "duplicate", scene);
        const auto loaded = load_project(project_file);
        require(!loaded.ok(), "Duplicate object ids must fail validation.");
        require(!loaded.diagnostics.empty() && loaded.diagnostics.front().code == "duplicate_object_id",
            "Duplicate ids should have a stable diagnostic code.");
    });

    run("path traversal rejection", [&] {
        const auto project_dir = root / "escape";
        const auto outside = root / "outside.json";
        write_json(project_dir / "project.json", {
            {"version", 1},
            {"name", "Path check"},
            {"scene", "../outside.json"}
        });
        write_json(outside, {{"version", 1}, {"objects", Json::array()}});
        const auto loaded = load_project(project_dir / "project.json");
        require(!loaded.ok(), "A scene outside the project directory must be rejected.");
        require(!loaded.diagnostics.empty() && loaded.diagnostics.front().code == "path_outside_project",
            "Path traversal should have a stable diagnostic code.");
    });

    run("repeatable seeded simulation", [&] {
        auto first = load_project(create_fixture(root / "repeat-a", valid_scene()));
        auto second = load_project(create_fixture(root / "repeat-b", valid_scene()));
        require(first.ok() && second.ok(), "Simulation fixtures should load.");
        Simulation run_a(first.project->scene.objects, 42U);
        Simulation run_b(second.project->scene.objects, 42U);
        Simulation different_seed(first.project->scene.objects, 43U);
        for (int frame = 0; frame < 600; ++frame) {
            run_a.advance();
            run_b.advance();
            different_seed.advance();
        }
        require(run_a.checksum() == run_b.checksum(), "The same seed and scene must produce the same checksum.");
        require(run_a.checksum() != different_seed.checksum(), "The run seed must be reflected in the checksum.");
        require(run_a.steps() == 600U, "The simulation must advance by the requested number of fixed steps.");
    });

    run("repeated runtime lifetime", [&] {
        for (int iteration = 0; iteration < 500; ++iteration) {
            Simulation simulation({SceneObject{"temporary", 0.0, 0.0, 0.25, 0.25, 1.0, -1.0, {0.5, 0.5, 0.5}}}, 7U);
            for (int frame = 0; frame < 4; ++frame) {
                simulation.advance();
            }
            require(simulation.steps() == 4U, "A short-lived simulation did not finish its steps.");
        }
    });

    run("repeated SDL startup and shutdown", [] {
        for (int iteration = 0; iteration < 25; ++iteration) {
            if (!SDL_Init(SDL_INIT_EVENTS)) {
                throw std::runtime_error(std::string("SDL events initialization failed: ") + SDL_GetError());
            }
            SDL_Quit();
        }
    });

    return report;
}

} // namespace agent2d
