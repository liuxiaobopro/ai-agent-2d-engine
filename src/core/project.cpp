#include "agent2d/project.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <limits>
#include <set>
#include <system_error>

namespace agent2d {
namespace {

using Json = nlohmann::json;

constexpr std::uintmax_t max_json_bytes = 1024U * 1024U;
constexpr std::uintmax_t max_asset_bytes = 16U * 1024U * 1024U;
constexpr std::uintmax_t max_total_asset_bytes = 64U * 1024U * 1024U;
constexpr std::size_t max_scene_objects = 10000;
constexpr std::size_t max_scene_assets = 1024;

void add_error(std::vector<Diagnostic>& diagnostics, std::string code, std::string message, const std::filesystem::path& path) {
    diagnostics.push_back(Diagnostic{"error", std::move(code), std::move(message), path.string()});
}

bool read_text_file(const std::filesystem::path& path, std::uintmax_t limit, std::string& contents, std::vector<Diagnostic>& diagnostics) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || !std::filesystem::is_regular_file(path, error)) {
        add_error(diagnostics, "file_not_found", "File does not exist or is not a regular file.", path);
        return false;
    }
    if (size > limit) {
        add_error(diagnostics, "file_too_large", "File exceeds the configured size limit.", path);
        return false;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        add_error(diagnostics, "file_read_failed", "File could not be opened for reading.", path);
        return false;
    }
    contents.resize(static_cast<std::size_t>(size));
    if (size != 0U) {
        input.read(contents.data(), static_cast<std::streamsize>(size));
    }
    if (!input || input.peek() != std::char_traits<char>::eof()) {
        add_error(diagnostics, "file_read_failed", "File could not be read completely.", path);
        return false;
    }
    return true;
}

std::optional<Json> parse_json_file(const std::filesystem::path& path, std::vector<Diagnostic>& diagnostics) {
    std::string text;
    if (!read_text_file(path, max_json_bytes, text, diagnostics)) {
        return std::nullopt;
    }
    try {
        return Json::parse(text);
    } catch (const Json::parse_error& error) {
        add_error(diagnostics, "invalid_json", error.what(), path);
        return std::nullopt;
    }
}

bool is_within(const std::filesystem::path& root, const std::filesystem::path& candidate) {
    auto root_part = root.begin();
    auto candidate_part = candidate.begin();
    for (; root_part != root.end(); ++root_part, ++candidate_part) {
        if (candidate_part == candidate.end() || *root_part != *candidate_part) {
            return false;
        }
    }
    return true;
}

std::optional<std::filesystem::path> resolve_file(
    const std::filesystem::path& root,
    const std::string& relative_path,
    std::vector<Diagnostic>& diagnostics,
    const std::filesystem::path& diagnostic_path) {
    const std::filesystem::path relative(relative_path);
    if (relative.empty() || relative.is_absolute()) {
        add_error(diagnostics, "invalid_path", "Referenced paths must be non-empty and relative.", diagnostic_path);
        return std::nullopt;
    }

    std::error_code error;
    const auto candidate = std::filesystem::canonical(root / relative, error);
    if (error) {
        add_error(diagnostics, "file_not_found", "Referenced file does not exist.", diagnostic_path);
        return std::nullopt;
    }
    if (!is_within(root, candidate)) {
        add_error(diagnostics, "path_outside_project", "Referenced file resolves outside its project directory.", diagnostic_path);
        return std::nullopt;
    }
    if (!std::filesystem::is_regular_file(candidate, error) || error) {
        add_error(diagnostics, "file_not_found", "Referenced path is not a regular file.", diagnostic_path);
        return std::nullopt;
    }
    return candidate;
}

bool read_required_string(
    const Json& object,
    const char* key,
    const std::filesystem::path& file,
    std::string& value,
    std::vector<Diagnostic>& diagnostics) {
    const auto found = object.find(key);
    const auto field_path = file.string() + "#/" + key;
    if (found == object.end() || !found->is_string()) {
        add_error(diagnostics, "invalid_field", std::string("'") + key + "' must be a string.", field_path);
        return false;
    }
    value = found->get<std::string>();
    if (value.empty()) {
        add_error(diagnostics, "invalid_field", std::string("'") + key + "' must not be empty.", field_path);
        return false;
    }
    return true;
}

bool read_number(
    const Json& object,
    const char* key,
    const std::filesystem::path& file,
    double& value,
    std::vector<Diagnostic>& diagnostics,
    double default_value,
    bool required) {
    const auto found = object.find(key);
    if (found == object.end() && !required) {
        value = default_value;
        return true;
    }
    const auto field_path = file.string() + "#/" + key;
    if (found == object.end() || !found->is_number()) {
        add_error(diagnostics, "invalid_field", std::string("'") + key + "' must be a number.", field_path);
        return false;
    }
    value = found->get<double>();
    if (!std::isfinite(value)) {
        add_error(diagnostics, "invalid_field", std::string("'") + key + "' must be finite.", field_path);
        return false;
    }
    return true;
}

bool read_version(const Json& json, const std::filesystem::path& file, std::vector<Diagnostic>& diagnostics) {
    const auto found = json.find("version");
    if (found == json.end() || !found->is_number_integer() || *found != Json(1)) {
        add_error(diagnostics, "unsupported_version", "The document must declare integer version 1.", file.string() + "#/version");
        return false;
    }
    return true;
}

std::optional<Scene> load_scene(
    const std::filesystem::path& scene_path,
    std::vector<Diagnostic>& diagnostics) {
    const auto json = parse_json_file(scene_path, diagnostics);
    if (!json) {
        return std::nullopt;
    }
    if (!json->is_object()) {
        add_error(diagnostics, "invalid_document", "Scene document must be a JSON object.", scene_path);
        return std::nullopt;
    }
    if (!read_version(*json, scene_path, diagnostics)) {
        return std::nullopt;
    }

    const auto objects = json->find("objects");
    if (objects == json->end() || !objects->is_array()) {
        add_error(diagnostics, "invalid_field", "'objects' must be an array.", scene_path.string() + "#/objects");
        return std::nullopt;
    }
    if (objects->size() > max_scene_objects) {
        add_error(diagnostics, "too_many_objects", "Scene exceeds the 10000 object limit.", scene_path.string() + "#/objects");
        return std::nullopt;
    }

    Scene scene;
    scene.path = scene_path;
    std::set<std::string> ids;
    for (std::size_t index = 0; index < objects->size(); ++index) {
        const auto& item = (*objects)[index];
        const auto item_path = scene_path.string() + "#/objects/" + std::to_string(index);
        if (!item.is_object()) {
            add_error(diagnostics, "invalid_object", "Each scene object must be a JSON object.", item_path);
            return std::nullopt;
        }
        SceneObject object;
        if (!read_required_string(item, "id", item_path, object.id, diagnostics)) {
            return std::nullopt;
        }
        if (!ids.insert(object.id).second) {
            add_error(diagnostics, "duplicate_object_id", "Scene object ids must be unique.", item_path + "/id");
            return std::nullopt;
        }
        if (!read_number(item, "x", item_path, object.x, diagnostics, 0.0, true)
            || !read_number(item, "y", item_path, object.y, diagnostics, 0.0, true)
            || !read_number(item, "width", item_path, object.width, diagnostics, 0.25, false)
            || !read_number(item, "height", item_path, object.height, diagnostics, 0.25, false)
            || !read_number(item, "velocityX", item_path, object.velocity_x, diagnostics, 0.0, false)
            || !read_number(item, "velocityY", item_path, object.velocity_y, diagnostics, 0.0, false)) {
            return std::nullopt;
        }
        if (object.x < -1.0 || object.x > 1.0 || object.y < -1.0 || object.y > 1.0
            || object.velocity_x < -1000.0 || object.velocity_x > 1000.0
            || object.velocity_y < -1000.0 || object.velocity_y > 1000.0) {
            add_error(diagnostics, "invalid_bounds",
                "Object position must be within [-1, 1] and velocity within [-1000, 1000].",
                item_path);
            return std::nullopt;
        }
        if (object.width <= 0.0 || object.width > 2.0 || object.height <= 0.0 || object.height > 2.0) {
            add_error(diagnostics, "invalid_bounds", "Object width and height must be greater than 0 and at most 2.", item_path);
            return std::nullopt;
        }

        const auto color = item.find("color");
        if (color != item.end()) {
            if (!color->is_array() || color->size() != object.color.size()) {
                add_error(diagnostics, "invalid_color", "Color must be an array of three numbers.", item_path + "/color");
                return std::nullopt;
            }
            for (std::size_t component = 0; component < object.color.size(); ++component) {
                if (!(*color)[component].is_number()) {
                    add_error(diagnostics, "invalid_color", "Color components must be numbers from 0 to 1.", item_path + "/color");
                    return std::nullopt;
                }
                const double value = (*color)[component].get<double>();
                if (!std::isfinite(value) || value < 0.0 || value > 1.0) {
                    add_error(diagnostics, "invalid_color", "Color components must be finite numbers from 0 to 1.", item_path + "/color");
                    return std::nullopt;
                }
                object.color[component] = value;
            }
        }
        scene.objects.push_back(std::move(object));
    }

    const auto assets = json->find("assets");
    if (assets != json->end()) {
        if (!assets->is_array() || assets->size() > max_scene_assets) {
            add_error(diagnostics, "invalid_assets", "'assets' must be an array containing at most 1024 paths.", scene_path.string() + "#/assets");
            return std::nullopt;
        }
        std::uintmax_t total_asset_bytes = 0U;
        for (std::size_t index = 0; index < assets->size(); ++index) {
            if (!(*assets)[index].is_string()) {
                add_error(diagnostics, "invalid_asset_path", "Asset references must be strings.", scene_path.string() + "#/assets/" + std::to_string(index));
                return std::nullopt;
            }
            const auto reference = (*assets)[index].get<std::string>();
            const auto asset_path = resolve_file(
                scene_path.parent_path(),
                reference,
                diagnostics,
                scene_path.string() + "#/assets/" + std::to_string(index));
            if (!asset_path) {
                return std::nullopt;
            }

            std::error_code error;
            const auto size = std::filesystem::file_size(*asset_path, error);
            if (error || size > max_asset_bytes) {
                add_error(diagnostics, error ? "file_read_failed" : "asset_too_large",
                    error ? "Asset size could not be read." : "Asset exceeds the 16 MiB limit.",
                    *asset_path);
                return std::nullopt;
            }
            if (size > max_total_asset_bytes - total_asset_bytes) {
                add_error(diagnostics, "assets_too_large", "Combined assets exceed the 64 MiB limit.", scene_path);
                return std::nullopt;
            }
            total_asset_bytes += size;
            std::ifstream input(*asset_path, std::ios::binary);
            Asset asset;
            asset.path = *asset_path;
            asset.contents.resize(static_cast<std::size_t>(size));
            if (!input || (size != 0U && !input.read(reinterpret_cast<char*>(asset.contents.data(), static_cast<std::streamsize>(size))))) {
                add_error(diagnostics, "file_read_failed", "Asset could not be read completely.", *asset_path);
                return std::nullopt;
            }
            scene.assets.push_back(std::move(asset));
        }
    }
    return scene;
}

} // namespace

bool ProjectLoadResult::ok() const noexcept {
    return project.has_value() && diagnostics.empty();
}

ProjectLoadResult load_project(const std::filesystem::path& project_path) {
    ProjectLoadResult result;
    std::error_code error;
    const auto absolute_project_path = std::filesystem::canonical(project_path, error);
    if (error || !std::filesystem::is_regular_file(absolute_project_path, error) || error) {
        add_error(result.diagnostics, "file_not_found", "Project file does not exist or is not a regular file.", project_path);
        return result;
    }
    const auto project_root = absolute_project_path.parent_path();
    const auto json = parse_json_file(absolute_project_path, result.diagnostics);
    if (!json) {
        return result;
    }
    if (!json->is_object()) {
        add_error(result.diagnostics, "invalid_document", "Project document must be a JSON object.", absolute_project_path);
        return result;
    }
    if (!read_version(*json, absolute_project_path, result.diagnostics)) {
        return result;
    }

    Project project;
    project.path = absolute_project_path;
    if (!read_required_string(*json, "name", absolute_project_path, project.name, result.diagnostics)) {
        return result;
    }
    if (project.name.size() > 128U) {
        add_error(result.diagnostics, "invalid_name", "Project name must not exceed 128 bytes.", absolute_project_path.string() + "#/name");
        return result;
    }
    std::string scene_reference;
    if (!read_required_string(*json, "scene", absolute_project_path, scene_reference, result.diagnostics)) {
        return result;
    }
    const auto scene_path = resolve_file(project_root, scene_reference, result.diagnostics, absolute_project_path.string() + "#/scene");
    if (!scene_path) {
        return result;
    }
    auto scene = load_scene(*scene_path, result.diagnostics);
    if (!scene) {
        return result;
    }
    project.scene = std::move(*scene);
    result.project = std::move(project);
    return result;
}

} // namespace agent2d
