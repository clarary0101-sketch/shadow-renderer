#include "core/shader.h"

#include <cstdio>
#include <vector>

#include "core/gl_core.h"

namespace shadow {

static unsigned int compile_stage(GLenum type, const std::string& src, const char* label) {
    unsigned int s = glCreateShader(type);
    const char* cstr = src.c_str();
    glShaderSource(s, 1, &cstr, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 1 ? len : 1);
        glGetShaderInfoLog(s, (GLsizei)log.size(), nullptr, log.data());
        std::fprintf(stderr, "[shadow] %s compile failed:\n%s\n", label, log.data());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

Shader::Shader(const std::string& vertex_src, const std::string& fragment_src) {
    unsigned int vs = compile_stage(GL_VERTEX_SHADER, vertex_src, "vertex");
    unsigned int fs = compile_stage(GL_FRAGMENT_SHADER, fragment_src, "fragment");
    if (!vs || !fs) return;

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);

    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 1 ? len : 1);
        glGetProgramInfoLog(program_, (GLsizei)log.size(), nullptr, log.data());
        std::fprintf(stderr, "[shadow] link failed:\n%s\n", log.data());
        glDeleteProgram(program_);
        program_ = 0;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
}

void Shader::use() const {
    glUseProgram(program_);
}

int Shader::uniform_location(const char* name) const {
    return glGetUniformLocation(program_, name);
}

void Shader::set_int(const char* name, int v) {
    glUniform1i(uniform_location(name), v);
}

void Shader::set_float(const char* name, float v) {
    glUniform1f(uniform_location(name), v);
}

void Shader::set_vec3(const char* name, float x, float y, float z) {
    glUniform3f(uniform_location(name), x, y, z);
}

void Shader::set_mat4(const char* name, const float* values) {
    glUniformMatrix4fv(uniform_location(name), 1, GL_FALSE, values);
}

void Shader::destroy() {
    if (program_) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

} // namespace shadow
