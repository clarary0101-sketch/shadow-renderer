#pragma once

namespace shadow {

// Key codes shared by all hosts (normalized).
enum Key {
    KEY_LEFT = 0, KEY_RIGHT, KEY_UP, KEY_DOWN,
    KEY_W, KEY_A, KEY_S, KEY_D,
    KEY_SPACE, KEY_SHIFT, KEY_ESC,
    KEY_PLUS, KEY_MINUS,
    KEY_COUNT
};

struct HostCallbacks {
    void* userdata = nullptr;
    // Return true if the key press was consumed.
    bool (*key)(void* userdata, Key key, bool down) = nullptr;
};

// Thin windowing / context abstraction. A renderer never talks to a
// specific platform directly — this keeps the core reusable inside a
// future Minecraft mod (which already owns a GL context).
class Host {
public:
    virtual ~Host() = default;

    // Creates the GL context. `headless` = offscreen (no window).
    virtual bool init(int width, int height, bool headless,
                      void* userdata, const HostCallbacks& cb) = 0;

    // Process input events. Returns false when the user wants to quit.
    virtual bool poll() = 0;

    // Resolves a GL function name to a function pointer (context-agnostic).
    virtual void* get_proc(const char* name) = 0;

    // Present the frame (no-op in headless mode).
    virtual bool swap() = 0;

    virtual void shutdown() = 0;
};

// Creates the best available host for this platform.
Host* create_host();

} // namespace shadow
