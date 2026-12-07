#pragma once

#include <string>

namespace shadow {

// Compiles and links a GLSL 3.30 program with error reporting.
class Shader {
public:
    Shader() = default;
    Shader(const std::string& vertex_src, const std::string& fragment_src);

    bool valid() const { return program_ != 0; }
    void use() const;
    int uniform_location(const char* name) const;
    void set_int(const char* name, int v);
    void set_float(const char* name, float v);
    void set_vec3(const char* name, float x, float y, float z);
    void set_mat4(const char* name, const float* values);
    void destroy();

private:
    unsigned int program_ = 0;
};

} // namespace shadow
