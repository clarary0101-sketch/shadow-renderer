#include "core/gl_core.h"

#define SHADOW_GL_FUNC(ret, name, args) name##Fn name = nullptr;
#include "gl_func_list.inc"
#undef SHADOW_GL_FUNC

namespace shadow {

static bool g_loaded = false;

bool gl_load_all(void* (*get_proc)(const char*)) {
    if (!get_proc) return false;
    bool ok = true;
#define SHADOW_GL_FUNC(ret, name, args) \
    name = (name##Fn)get_proc(#name); \
    if (!name) ok = false;
#include "gl_func_list.inc"
#undef SHADOW_GL_FUNC
    g_loaded = ok;
    return ok;
}

bool gl_loaded() { return g_loaded; }

} // namespace shadow
