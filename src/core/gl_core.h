// Shadow Renderer — minimal OpenGL 3.3 core loader
// Loads function pointers dynamically at runtime (works with EGL, WGL and
// any other context provider). No GLEW/glad dependency.

#pragma once

#ifdef _WIN32
// Keep windows.h min/max macros from breaking std::min/std::max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include <GL/glcorearb.h>
#include <KHR/khrplatform.h>

#ifdef _WIN32
#define SHADOW_GLAPIENTRY __stdcall
#else
#define SHADOW_GLAPIENTRY
#endif

#define SHADOW_GL_FUNC(ret, name, args) \
    using name##Fn = ret(SHADOW_GLAPIENTRY*) args; \
    extern name##Fn name;

#include "gl_func_list.inc"

#undef SHADOW_GL_FUNC

namespace shadow {

// Loads every core function we use. `get_proc` must return a function
// pointer for a given GL name, or nullptr.
bool gl_load_all(void* (*get_proc)(const char*));

// True once gl_load_all succeeded.
bool gl_loaded();

} // namespace shadow
