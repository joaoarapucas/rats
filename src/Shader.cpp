#include "Shader.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <utility>

#include <glm/gtc/type_ptr.hpp>

Shader::~Shader()
{
    Clear();
}

Shader::Shader(Shader&& other) noexcept
    : programId(std::exchange(other.programId, 0)),
      uniformCache(std::move(other.uniformCache))
{
    other.uniformCache.clear();
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    if (this != &other) {
        Clear();
        programId = std::exchange(other.programId, 0);
        uniformCache = std::move(other.uniformCache);
        other.uniformCache.clear();
    }
    return *this;
}

bool Shader::CreateFromString(const char* vertexCode, const char* fragmentCode)
{
    if (!vertexCode || !fragmentCode) {
        Clear();
        return false;
    }
    return Compile(vertexCode, fragmentCode);
}

bool Shader::CreateFromFile(const char* vertexPath, const char* fragmentPath)
{
    std::string vertexCode, fragmentCode;
    if (!ReadFile(vertexPath, vertexCode) || !ReadFile(fragmentPath, fragmentCode)) {
        Clear();
        return false;
    }
    return Compile(vertexCode.c_str(), fragmentCode.c_str());
}

bool Shader::ReadFile(const char* path, std::string& out)
{
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        std::fprintf(stderr, "Shader: arquivo nao encontrado (%s)\n", path);
        return false;
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    out = ss.str();
    return true;
}

GLuint Shader::CompileStage(GLenum type, const char* code)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &code, nullptr);
    glCompileShader(shader);

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        std::fprintf(stderr, "Shader: erro de compilacao (%s)\n%s\n",
                     type == GL_VERTEX_SHADER ? "vertex" : "fragment", infoLog);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool Shader::Compile(const char* vertexCode, const char* fragmentCode)
{
    Clear();

    GLuint vShader = CompileStage(GL_VERTEX_SHADER, vertexCode);
    GLuint fShader = CompileStage(GL_FRAGMENT_SHADER, fragmentCode);
    if (!vShader || !fShader) {
        if (vShader) glDeleteShader(vShader);
        if (fShader) glDeleteShader(fShader);
        return false;
    }

    programId = glCreateProgram();
    glAttachShader(programId, vShader);
    glAttachShader(programId, fShader);
    glLinkProgram(programId);

    // Após o link os objetos de shader não são mais necessários
    glDetachShader(programId, vShader);
    glDetachShader(programId, fShader);
    glDeleteShader(vShader);
    glDeleteShader(fShader);

    GLint success = 0;
    glGetProgramiv(programId, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetProgramInfoLog(programId, sizeof(infoLog), nullptr, infoLog);
        std::fprintf(stderr, "Shader: erro de link\n%s\n", infoLog);
        Clear();
        return false;
    }
    return true;
}

void Shader::Use() const
{
    glUseProgram(programId);
}

void Shader::Clear()
{
    if (programId) glDeleteProgram(programId);
    programId = 0;
    uniformCache.clear();
}

GLint Shader::GetUniformLocation(const std::string& name) const
{
    if (!programId) return -1;

    auto it = uniformCache.find(name);
    if (it != uniformCache.end()) return it->second;

    GLint location = glGetUniformLocation(programId, name.c_str());
    uniformCache.emplace(name, location);
    return location;
}

void Shader::SetInt(const std::string& name, int value) const
{
    glUniform1i(GetUniformLocation(name), value);
}

void Shader::SetFloat(const std::string& name, float value) const
{
    glUniform1f(GetUniformLocation(name), value);
}

void Shader::SetVec2(const std::string& name, const glm::vec2& value) const
{
    glUniform2fv(GetUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::SetVec3(const std::string& name, const glm::vec3& value) const
{
    glUniform3fv(GetUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::SetVec4(const std::string& name, const glm::vec4& value) const
{
    glUniform4fv(GetUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::SetMat4(const std::string& name, const glm::mat4& value) const
{
    glUniformMatrix4fv(GetUniformLocation(name), 1, GL_FALSE, glm::value_ptr(value));
}
