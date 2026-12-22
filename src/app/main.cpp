#include "agent2d/opengl_renderer.hpp"
#include "agent2d/project.hpp"
#include "agent2d/self_tests.hpp"
#include "agent2d/simulation.hpp"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <charconv>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Json = nlohmann::json;
constexpr std::uint64_t max_frames = 1000000ULL;

struct RunOptions {
    std::string project_path;
    std::uint64_t frames{};
    std::uint64_t seed{};
    bool headless{};
    bool frames_were_set{};
};

struct CliError {
    std::string code;
    std::string message;
};

Json diagnostics_json(const std::vector<agent2d::Diagnostic>& diagnostics) {
    auto result = Json::array();
    for (const auto& diagnostic : diagnostics) {
        result.push_back({
            {"severity", diagnostic.severity},
            {"code", diagnostic.code},
            {"message", diagnostic.message},
            {"path", diagnostic.path}
        });
    }
    return result;
}

int emit_response(
    std::string_view command,
    bool ok,
    const std::vector<agent2d::Diagnostic>& diagnostics,
    const Json& result,
    int exit_code) {
    const Json response{
        {"schemaVersion", 1},
        {"ok", ok},
        {"command", command},
        {"diagnostics", diagnostics_json(diagnostics)},
        {"result", result}
    };
    std::cout << response.dump() << '\n';
    return exit_code;
}

agent2d::Diagnostic cli_diagnostic(std::string code, std::string message) {
    return agent2d::Diagnostic{"error", std::move(code), std::move(message), "command-line"};
}

template <typename Integer>
bool parse_integer(std::string_view input, Integer& value) {
    if (input.empty()) {
        return false;
    }
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size();
}

bool parse_run_options(int argc, char** argv, int first_argument, bool allow_window, RunOptions& options, CliError& error) {
    bool window_was_set = false;
    bool project_was_set = false;
    bool seed_was_set = false;
    for (int index = first_argument; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--headless") {
            if (options.headless || window_was_set) {
                error = {"conflicting_options", "--headless and --window cannot be combined."};
                return false;
            }
            options.headless = true;
        } else if (argument == "--window") {
            if (!allow_window || options.headless || window_was_set) {
                error = {"invalid_option", "--window is only valid for a windowed run."};
                return false;
            }
            window_was_set = true;
        } else if (argument == "--project" || argument == "--frames" || argument == "--seed") {
            if (index + 1 >= argc) {
                error = {"missing_option_value", std::string("Expected a value after ") + std::string(argument) + "."};
                return false;
            }
            const std::string_view value(argv[++index]);
            if (argument == "--project") {
                if (value.empty() || project_was_set) {
                    error = {"invalid_option", "--project must appear once with a non-empty path."};
                    return false;
                }
                options.project_path = value;
                project_was_set = true;
            } else if (argument == "--frames") {
                if (options.frames_were_set || !parse_integer(value, options.frames) || options.frames == 0U || options.frames > max_frames) {
                    error = {"invalid_frame_count", "--frames must be an integer from 1 to 1000000."};
                    return false;
                }
                options.frames_were_set = true;
            } else {
                if (seed_was_set || !parse_integer(value, options.seed)) {
                    error = {"invalid_seed", "--seed must be an unsigned 64-bit integer."};
                    return false;
                }
                seed_was_set = true;
            }
        } else {
            error = {"unknown_option", std::string("Unknown option: ") + std::string(argument)};
            return false;
        }
    }
    if (options.headless && !options.frames_were_set) {
        options.frames = 120U;
    }
    return true;
}

int validate_project(const std::filesystem::path& path) {
    const auto loaded = agent2d::load_project(path);
    if (!loaded.ok()) {
        return emit_response("validate", false, loaded.diagnostics, Json::object(), 1);
    }
    const auto& project = *loaded.project;
    return emit_response("validate", true, {}, {
        {"name", project.name},
        {"projectPath", project.path.string()},
        {"scenePath", project.scene.path.string()},
        {"objects", project.scene.objects.size()},
        {"assets", project.scene.assets.size()}
    }, 0);
}

int run_headless(const RunOptions& options) {
    agent2d::Scene scene;
    if (!options.project_path.empty()) {
        auto loaded = agent2d::load_project(options.project_path);
        if (!loaded.ok()) {
            return emit_response("run", false, loaded.diagnostics, Json::object(), 1);
        }
        scene = std::move(loaded.project->scene);
    }

    constexpr std::uint64_t max_object_steps = 10000000ULL;
    const auto object_count = static_cast<std::uint64_t>(scene.objects.size());
    if (object_count != 0U && options.frames > max_object_steps / object_count) {
        return emit_response("run", false,
            {cli_diagnostic("run_limit_exceeded", "Requested frame and object counts exceed the 10000000 object-step limit.")},
            Json::object(), 1);
    }

    agent2d::Simulation simulation(std::move(scene.objects), options.seed);
    for (std::uint64_t frame = 0; frame < options.frames; ++frame) {
        simulation.advance();
    }
    std::ostringstream checksum;
    checksum << std::hex << std::setfill('0') << std::setw(16) << simulation.checksum();
    return emit_response("run", true, {}, {
        {"mode", "headless"},
        {"frames", simulation.steps()},
        {"seed", options.seed},
        {"fixedStepSeconds", agent2d::Simulation::fixed_step_seconds},
        {"objects", simulation.objects().size()},
        {"checksum", checksum.str()}
    }, 0);
}

struct WindowDeleter {
    void operator()(SDL_Window* window) const noexcept {
        if (window != nullptr) {
            SDL_DestroyWindow(window);
        }
    }
};

class SdlRuntime {
public:
    explicit SdlRuntime(SDL_InitFlags flags) {
        if (!SDL_Init(flags)) {
            throw std::runtime_error(std::string("SDL initialization failed: ") + SDL_GetError());
        }
    }

    ~SdlRuntime() {
        SDL_Quit();
    }

    SdlRuntime(const SdlRuntime&) = delete;
    SdlRuntime& operator=(const SdlRuntime&) = delete;
};

class WindowSession {
public:
    WindowSession() : sdl_(SDL_INIT_VIDEO | SDL_INIT_EVENTS) {
        if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2)
            || !SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1)
            || !SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1)) {
            throw std::runtime_error(std::string("OpenGL attributes could not be set: ") + SDL_GetError());
        }
        window_.reset(SDL_CreateWindow(
            "AI-Agent-First 2D Engine",
            960,
            540,
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE));
        if (!window_) {
            throw std::runtime_error(std::string("Window creation failed: ") + SDL_GetError());
        }
        context_ = SDL_GL_CreateContext(window_.get());
        if (context_ == nullptr) {
            throw std::runtime_error(std::string("OpenGL context creation failed: ") + SDL_GetError());
        }
    }

    ~WindowSession() {
        if (context_ != nullptr) {
            SDL_GL_DestroyContext(context_);
        }
    }

    WindowSession(const WindowSession&) = delete;
    WindowSession& operator=(const WindowSession&) = delete;

    [[nodiscard]] SDL_Window* window() const noexcept {
        return window_.get();
    }

private:
    SdlRuntime sdl_;
    std::unique_ptr<SDL_Window, WindowDeleter> window_;
    SDL_GLContext context_{};
};

int run_windowed(const RunOptions& options) {
    agent2d::Scene scene;
    if (!options.project_path.empty()) {
        auto loaded = agent2d::load_project(options.project_path);
        if (!loaded.ok()) {
            return emit_response("run", false, loaded.diagnostics, Json::object(), 1);
        }
        scene = std::move(loaded.project->scene);
    }

    WindowSession session;
    agent2d::OpenGLRenderer renderer;
    agent2d::Simulation simulation(std::move(scene.objects), options.seed);
    bool running = true;
    std::uint64_t frames = 0;
    while (running && (!options.frames_were_set || frames < options.frames)) {
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT
                || (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)) {
                running = false;
            }
        }
        if (!running) {
            break;
        }
        int width = 0;
        int height = 0;
        if (!SDL_GetWindowSizeInPixels(session.window(), &width, &height)) {
            throw std::runtime_error(std::string("Window size query failed: ") + SDL_GetError());
        }
        renderer.draw(simulation.objects(), width, height);
        SDL_GL_SwapWindow(session.window());
        simulation.advance();
        ++frames;
        SDL_Delay(1);
    }
    return emit_response("run", true, {}, {
        {"mode", "windowed"},
        {"frames", frames},
        {"seed", options.seed},
        {"objects", simulation.objects().size()}
    }, 0);
}

int run_tests() {
    const auto report = agent2d::run_self_tests();
    Json passed = report.passed;
    Json failed = report.failed;
    const bool success = report.failed.empty();
    return emit_response("test", success, success ? std::vector<agent2d::Diagnostic>{}
        : std::vector<agent2d::Diagnostic>{cli_diagnostic("self_test_failed", "One or more engine self-tests failed.")},
        {{"passed", std::move(passed)}, {"failed", std::move(failed)}},
        success ? 0 : 1);
}

void print_usage_error(std::string_view command, const CliError& error, int exit_code = 2) {
    const std::vector<agent2d::Diagnostic> diagnostics{cli_diagnostic(error.code, error.message)};
    static_cast<void>(emit_response(command, false, diagnostics, Json::object(), exit_code));
}

} // namespace

int main(int argc, char** argv) {
    SDL_SetMainReady();
    if (argc < 2) {
        print_usage_error("", {"usage", "Commands: validate --project <file>, test, run [--headless] [--project <file>] [--frames <count>] [--seed <n>]."});
        return 2;
    }

    const std::string_view command(argv[1]);
    if (command == "validate") {
        if (argc != 4 || std::string_view(argv[2]) != "--project" || std::string_view(argv[3]).empty()) {
            print_usage_error(command, {"usage", "Usage: agent2d validate --project <project.json>."});
            return 2;
        }
        return validate_project(argv[3]);
    }
    if (command == "test") {
        if (argc != 2) {
            print_usage_error(command, {"usage", "Usage: agent2d test."});
            return 2;
        }
        return run_tests();
    }
    if (command == "run") {
        RunOptions options;
        CliError error;
        if (!parse_run_options(argc, argv, 2, true, options, error)) {
            print_usage_error(command, error);
            return 2;
        }
        try {
            return options.headless ? run_headless(options) : run_windowed(options);
        } catch (const std::exception& error) {
            print_usage_error(command, {"runtime_error", error.what()}, 1);
            return 1;
        }
    }

    print_usage_error(command, {"unknown_command", "Expected one of: validate, test, run."});
    return 2;
}
