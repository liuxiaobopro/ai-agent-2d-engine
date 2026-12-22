#include "agent2d/opengl_renderer.hpp"

#include <stdexcept>
#include <string>

namespace agent2d {
namespace {

template <typename Function>
Function load_gl_function(const char* name) {
    auto* const address = SDL_GL_GetProcAddress(name);
    if (address == nullptr) {
        throw std::runtime_error(std::string("Required OpenGL function is unavailable: ") + name);
    }
    return reinterpret_cast<Function>(address);
}

} // namespace

OpenGLRenderer::OpenGLRenderer()
    : viewport_(load_gl_function<ViewportFunction>("glViewport")),
      clear_color_(load_gl_function<ClearColorFunction>("glClearColor")),
      clear_(load_gl_function<ClearFunction>("glClear")),
      begin_(load_gl_function<BeginFunction>("glBegin")),
      end_(load_gl_function<EndFunction>("glEnd")),
      color_(load_gl_function<ColorFunction>("glColor3d")),
      vertex_(load_gl_function<VertexFunction>("glVertex2d")) {}

void OpenGLRenderer::draw(const std::vector<SceneObject>& objects, int width, int height) const {
    viewport_(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    clear_color_(0.07F, 0.08F, 0.11F, 1.0F);
    clear_(GL_COLOR_BUFFER_BIT);
    begin_(GL_QUADS);
    for (const auto& object : objects) {
        color_(object.color[0], object.color[1], object.color[2]);
        const double half_width = object.width * 0.5;
        const double half_height = object.height * 0.5;
        vertex_(object.x - half_width, object.y - half_height);
        vertex_(object.x + half_width, object.y - half_height);
        vertex_(object.x + half_width, object.y + half_height);
        vertex_(object.x - half_width, object.y + half_height);
    }
    end_();
}

} // namespace agent2d
