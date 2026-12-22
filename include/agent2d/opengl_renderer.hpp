#pragma once

#include "agent2d/project.hpp"

#include <SDL3/SDL_opengl.h>

#include <vector>

namespace agent2d {

class OpenGLRenderer {
public:
    OpenGLRenderer();
    void draw(const std::vector<SceneObject>& objects, int width, int height) const;

private:
    using ViewportFunction = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
    using ClearColorFunction = void(APIENTRY*)(GLfloat, GLfloat, GLfloat, GLfloat);
    using ClearFunction = void(APIENTRY*)(GLbitfield);
    using BeginFunction = void(APIENTRY*)(GLenum);
    using EndFunction = void(APIENTRY*)();
    using ColorFunction = void(APIENTRY*)(GLdouble, GLdouble, GLdouble);
    using VertexFunction = void(APIENTRY*)(GLdouble, GLdouble);

    ViewportFunction viewport_{};
    ClearColorFunction clear_color_{};
    ClearFunction clear_{};
    BeginFunction begin_{};
    EndFunction end_{};
    ColorFunction color_{};
    VertexFunction vertex_{};
};

} // namespace agent2d
