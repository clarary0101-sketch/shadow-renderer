#include "host/host.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

#include <cstdio>
#include <cstring>

namespace shadow {

namespace {

const char* kWindowTitle = "Shadow Renderer";

void* egl_proc(const char* name) {
    return (void*)eglGetProcAddress(name);
}

Key xkey_to_key(int ksym) {
    switch (ksym) {
        case XK_Left:  return KEY_LEFT;
        case XK_Right: return KEY_RIGHT;
        case XK_Up:    return KEY_UP;
        case XK_Down:  return KEY_DOWN;
        case XK_w: case XK_W: return KEY_W;
        case XK_a: case XK_A: return KEY_A;
        case XK_s: case XK_S: return KEY_S;
        case XK_d: case XK_D: return KEY_D;
        case XK_space: return KEY_SPACE;
        case XK_Shift_L: case XK_Shift_R: return KEY_SHIFT;
        case XK_Escape: return KEY_ESC;
        case XK_plus: case XK_equal: return KEY_PLUS;
        case XK_minus: return KEY_MINUS;
        default: return KEY_COUNT;
    }
}

} // namespace

class EglHost : public Host {
public:
    ~EglHost() override { shutdown(); }

    bool init(int width, int height, bool headless,
              void* userdata, const HostCallbacks& cb) override {
        width_ = width; height_ = height; headless_ = headless;
        userdata_ = userdata; cb_ = cb;

        dpy_ = XOpenDisplay(nullptr);

        // Order: X11 window (if available) → surfaceless offscreen.
        if (!headless_ && dpy_) {
            if (!init_x11()) return false;
        } else {
            if (!init_offscreen()) return false;
        }
        return true;
    }

    bool poll() override {
        if (!dpy_) return true;
        while (XPending(dpy_)) {
            XEvent ev;
            XNextEvent(dpy_, &ev);
            switch (ev.type) {
                case KeyPress: case KeyRelease: {
                    const bool down = ev.type == KeyPress;
                    const KeySym ks = XLookupKeysym(&ev.xkey, 0);
                    const Key k = xkey_to_key((int)ks);
                    if (k != KEY_COUNT && cb_.key && down) {
                        cb_.key(userdata_, k, true);
                    } else if (k != KEY_COUNT && cb_.key) {
                        cb_.key(userdata_, k, false);
                    }
                    break;
                }
                case ClientMessage:
                    if ((Atom)ev.xclient.data.l[0] == wm_delete_) return false;
                    break;
                case DestroyNotify:
                    return false;
                default:
                    break;
            }
        }
        return true;
    }

    bool swap() override {
        if (headless_) return true;
        return eglSwapBuffers(edpy_, esurf_) == EGL_TRUE;
    }

    void* get_proc(const char* name) override {
        return (void*)eglGetProcAddress(name);
    }

    void shutdown() override {
        if (ectx_) eglDestroyContext(edpy_, ectx_);
        if (esurf_) eglDestroySurface(edpy_, esurf_);
        if (edpy_) eglTerminate(edpy_);
        if (win_) XDestroyWindow(dpy_, win_);
        if (dpy_) XCloseDisplay(dpy_);
        ectx_ = esurf_ = edpy_ = 0; win_ = 0; dpy_ = nullptr;
    }

private:
    bool init_common(EGLDisplay display, EGLConfig config, EGLSurface surface) {
        edpy_ = display; esurf_ = surface;
        if (eglBindAPI(EGL_OPENGL_API) != EGL_TRUE) {
            std::fprintf(stderr, "[shadow] EGL bind API failed\n");
            return false;
        }
        const EGLint ctx_attribs[] = {
            EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
            EGL_CONTEXT_MINOR_VERSION_KHR, 3,
            EGL_CONTEXT_OPENGL_PROFILE_MASK_KHR, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT_KHR,
            EGL_NONE
        };
        ectx_ = eglCreateContext(edpy_, config, EGL_NO_CONTEXT, ctx_attribs);
        if (!ectx_) {
            std::fprintf(stderr, "[shadow] EGL context creation failed (err 0x%x)\n",
                         eglGetError());
            return false;
        }
        if (eglMakeCurrent(edpy_, esurf_, esurf_, ectx_) != EGL_TRUE) {
            std::fprintf(stderr, "[shadow] EGL make current failed (err 0x%x)\n",
                         eglGetError());
            return false;
        }
        return true;
    }

    bool pick_config(EGLDisplay display, EGLConfig* out, bool window) {
        const EGLint surface_type = window ? EGL_WINDOW_BIT : EGL_PBUFFER_BIT;
        const EGLint attribs[] = {
            EGL_SURFACE_TYPE, surface_type,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
            EGL_DEPTH_SIZE, 24,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
            EGL_NONE
        };
        EGLint n = 0;
        if (!eglChooseConfig(display, attribs, out, 1, &n) || n == 0) {
            std::fprintf(stderr, "[shadow] EGL choose config failed\n");
            return false;
        }
        return true;
    }

    bool init_x11() {
        int screen = DefaultScreen(dpy_);
        Window root = RootWindow(dpy_, screen);
        XSetWindowAttributes attrs{};
        attrs.event_mask = KeyPressMask | KeyReleaseMask |
                           StructureNotifyMask | ExposureMask;
        win_ = XCreateWindow(dpy_, root, 0, 0, width_, height_, 0,
                             CopyFromParent, InputOutput, CopyFromParent,
                             CWEventMask, &attrs);
        XStoreName(dpy_, win_, kWindowTitle);
        XMapWindow(dpy_, win_);
        XFlush(dpy_);
        wm_delete_ = XInternAtom(dpy_, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(dpy_, win_, &wm_delete_, 1);

        PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display =
            (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
        if (!get_platform_display) {
            std::fprintf(stderr, "[shadow] eglGetPlatformDisplayEXT unavailable\n");
            return false;
        }
        EGLDisplay display = get_platform_display(EGL_PLATFORM_X11_EXT,
                                                  (void*)dpy_, nullptr);
        if (display == EGL_NO_DISPLAY) {
            std::fprintf(stderr, "[shadow] EGL X11 display failed\n");
            return false;
        }
        if (eglInitialize(display, nullptr, nullptr) != EGL_TRUE) return false;

        EGLConfig config;
        if (!pick_config(display, &config, true)) return false;

        PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC create_win_surface =
            (PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC)eglGetProcAddress(
                "eglCreatePlatformWindowSurfaceEXT");
        if (!create_win_surface) return false;
        EGLSurface surface = create_win_surface(display, config, (void*)win_, nullptr);
        if (surface == EGL_NO_SURFACE) {
            std::fprintf(stderr, "[shadow] EGL surface creation failed (err 0x%x)\n",
                         eglGetError());
            return false;
        }
        return init_common(display, config, surface);
    }

    bool init_offscreen() {
        PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display =
            (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
        if (!get_platform_display) {
            std::fprintf(stderr, "[shadow] eglGetPlatformDisplayEXT unavailable\n");
            return false;
        }
        EGLDisplay display = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA,
                                                  EGL_DEFAULT_DISPLAY, nullptr);
        if (display == EGL_NO_DISPLAY) {
            std::fprintf(stderr, "[shadow] EGL surfaceless display unavailable\n");
            return false;
        }
        if (eglInitialize(display, nullptr, nullptr) != EGL_TRUE) return false;

        EGLConfig config;
        if (!pick_config(display, &config, false)) return false;

        const EGLint pb_attribs[] = {
            EGL_WIDTH, width_, EGL_HEIGHT, height_,
            EGL_NONE
        };
        EGLSurface surface = eglCreatePbufferSurface(display, config, pb_attribs);
        if (surface == EGL_NO_SURFACE) {
            std::fprintf(stderr, "[shadow] EGL pbuffer failed (err 0x%x)\n",
                         eglGetError());
            return false;
        }
        return init_common(display, config, surface);
    }

    Display* dpy_ = nullptr;
    Window win_ = 0;
    Atom wm_delete_ = 0;
    EGLDisplay edpy_ = EGL_NO_DISPLAY;
    EGLSurface esurf_ = EGL_NO_SURFACE;
    EGLContext ectx_ = EGL_NO_CONTEXT;
    int width_ = 0, height_ = 0;
    bool headless_ = false;
    void* userdata_ = nullptr;
    HostCallbacks cb_{};
};

Host* create_host() {
    return new EglHost();
}

} // namespace shadow
