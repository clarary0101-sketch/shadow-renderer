// Windows host (WGL). Compiled only on _WIN32 — this is what GitHub
// Actions builds for you, so the same Shadow Renderer runs on Windows
// machines (which is where most i3-2120 setups live).

#include "host/host.h"

#ifndef _WIN32
#error "win32_host.cpp is Windows-only"
#endif

#include <windows.h>
#include <cstdio>

namespace shadow {

namespace {

// WGL function pointer types we need.
typedef HDC(WINAPI* PFNWGLGETCURRENTDC)(void);
typedef HGLRC(WINAPI* PFNWGLCREATECONTEXT)(HDC);
typedef BOOL(WINAPI* PFNWGLMAKECURRENT)(HDC, HGLRC);
typedef PROC(WINAPI* PFNWGLGETPROCADDRESS)(LPCSTR);
typedef BOOL(WINAPI* PFNWGLDELETECONTEXT)(HGLRC);
typedef BOOL(WINAPI* PFNWGLSWAPLAYERBUFFERS)(HDC, UINT);

PFNWGLGETCURRENTDC wglGetCurrentDC_;
PFNWGLCREATECONTEXT wglCreateContext_;
PFNWGLMAKECURRENT wglMakeCurrent_;
PFNWGLGETPROCADDRESS wglGetProcAddress_;
PFNWGLDELETECONTEXT wglDeleteContext_;
PFNWGLSWAPLAYERBUFFERS wglSwapLayerBuffers_;

void* wgl_proc(const char* name) {
    if (wglGetProcAddress_) {
        void* p = (void*)wglGetProcAddress_(name);
        if (p) return p;
    }
    // OpenGL 1.1 functions are exported by opengl32.dll directly.
    HMODULE gl = GetModuleHandleA("opengl32.dll");
    if (gl) return (void*)GetProcAddress(gl, name);
    return nullptr;
}

Key vk_to_key(int vk) {
    switch (vk) {
        case VK_LEFT:  return KEY_LEFT;
        case VK_RIGHT: return KEY_RIGHT;
        case VK_UP:    return KEY_UP;
        case VK_DOWN:  return KEY_DOWN;
        case 'W': return KEY_W;
        case 'A': return KEY_A;
        case 'S': return KEY_S;
        case 'D': return KEY_D;
        case VK_SPACE: return KEY_SPACE;
        case VK_SHIFT: return KEY_SHIFT;
        case VK_ESCAPE: return KEY_ESC;
        case VK_OEM_PLUS: case VK_ADD: return KEY_PLUS;
        case VK_OEM_MINUS: case VK_SUBTRACT: return KEY_MINUS;
        default: return KEY_COUNT;
    }
}

} // namespace

class Win32Host : public Host {
public:
    ~Win32Host() override { shutdown(); }

    bool init(int width, int height, bool headless,
              void* userdata, const HostCallbacks& cb) override {
        if (headless) {
            std::fprintf(stderr, "[shadow] headless mode is not supported on Windows; run with a window.\n");
            return false;
        }
        width_ = width; height_ = height;
        userdata_ = userdata; cb_ = cb;

        WNDCLASSA wc{};
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = &Win32Host::wnd_proc_static;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.lpszClassName = "ShadowRendererWindow";
        if (!RegisterClassA(&wc)) return false;

        hwnd_ = CreateWindowExA(0, wc.lpszClassName, "Shadow Renderer",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                width, height, nullptr, nullptr, wc.hInstance, this);
        if (!hwnd_) return false;

        hdc_ = GetDC(hwnd_);
        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 24;
        pfd.cDepthBits = 24;
        pfd.iLayerType = PFD_MAIN_PLANE;
        const int pf = ChoosePixelFormat(hdc_, &pfd);
        if (!pf || !SetPixelFormat(hdc_, pf, &pfd)) {
            std::fprintf(stderr, "[shadow] pixel format failed\n");
            return false;
        }

        wglCreateContext_ = (PFNWGLCREATECONTEXT)GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglCreateContext");
        wglMakeCurrent_ = (PFNWGLMAKECURRENT)GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglMakeCurrent");
        wglGetProcAddress_ = (PFNWGLGETPROCADDRESS)GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetProcAddress");
        wglDeleteContext_ = (PFNWGLDELETECONTEXT)GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglDeleteContext");
        wglSwapLayerBuffers_ = (PFNWGLSWAPLAYERBUFFERS)GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglSwapLayerBuffers");
        wglGetCurrentDC_ = (PFNWGLGETCURRENTDC)GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetCurrentDC");

        if (!wglCreateContext_ || !wglMakeCurrent_) return false;
        hglrc_ = wglCreateContext_(hdc_);
        if (!hglrc_) return false;
        if (!wglMakeCurrent_(hdc_, hglrc_)) return false;

        ShowWindow(hwnd_, SW_SHOW);
        return true;
    }

    bool poll() override {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return false;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        return running_;
    }

    bool swap() override {
        return wglSwapLayerBuffers_ && wglSwapLayerBuffers_(hdc_, 1);
    }

    void* get_proc(const char* name) override {
        return wgl_proc(name);
    }

    void shutdown() override {
        if (wglMakeCurrent_) wglMakeCurrent_(nullptr, nullptr);
        if (hglrc_ && wglDeleteContext_) wglDeleteContext_(hglrc_);
        if (hwnd_ && hdc_) ReleaseDC(hwnd_, hdc_);
        if (hwnd_) DestroyWindow(hwnd_);
        hglrc_ = nullptr; hwnd_ = nullptr; hdc_ = nullptr;
    }

private:
    static LRESULT CALLBACK wnd_proc_static(HWND hwnd, UINT msg,
                                            WPARAM wparam, LPARAM lparam) {
        Win32Host* self = nullptr;
        if (msg == WM_NCCREATE) {
            self = (Win32Host*)((CREATESTRUCTA*)lparam)->lpCreateParams;
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        } else {
            self = (Win32Host*)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
        }
        if (!self) return DefWindowProcA(hwnd, msg, wparam, lparam);
        return self->wnd_proc(hwnd, msg, wparam, lparam);
    }

    LRESULT wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
        switch (msg) {
            case WM_KEYDOWN: {
                const Key k = vk_to_key((int)wparam);
                if (k != KEY_COUNT && cb_.key) cb_.key(userdata_, k, true);
                return 0;
            }
            case WM_KEYUP: {
                const Key k = vk_to_key((int)wparam);
                if (k != KEY_COUNT && cb_.key) cb_.key(userdata_, k, false);
                return 0;
            }
            case WM_DESTROY:
                running_ = false;
                PostQuitMessage(0);
                return 0;
            case WM_CLOSE:
                running_ = false;
                DestroyWindow(hwnd);
                return 0;
            default:
                return DefWindowProcA(hwnd, msg, wparam, lparam);
        }
    }

    HWND hwnd_ = nullptr;
    HDC hdc_ = nullptr;
    HGLRC hglrc_ = nullptr;
    bool running_ = true;
    int width_ = 0, height_ = 0;
    void* userdata_ = nullptr;
    HostCallbacks cb_{};
};

Host* create_host() {
    return new Win32Host();
}

} // namespace shadow
