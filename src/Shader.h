#pragma once

#include <string>
#include <unordered_map>

#include <glad/glad.h>
#include <glm/glm.hpp>

// Programa de shader (vertex + fragment).
// Todos os métodos que tocam OpenGL exigem um contexto ativo, inclusive o
// destrutor: o shader deve ser destruído antes da janela.
class Shader
{
public:
    Shader() = default;
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Transfere a posse do programa; a origem fica vazia.
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    // Compilam e linkam o programa, substituindo o anterior (se houver).
    // Em caso de erro, o log é escrito em stderr e o shader fica vazio.
    bool CreateFromString(const char* vertexCode, const char* fragmentCode);
    bool CreateFromFile(const char* vertexPath, const char* fragmentPath);

    void Use() const;
    void Clear();

    bool IsValid() const { return programId != 0; }
    GLuint GetId() const { return programId; }

    // Retorna -1 se o uniform não existir (ou tiver sido removido pelo
    // compilador por não ser usado). O resultado é cacheado por nome.
    GLint GetUniformLocation(const std::string& name) const;

    // Os setters atuam sobre o programa em uso: chame Use() antes.
    // Uniforms inexistentes são ignorados silenciosamente (comportamento do OpenGL para -1).
    void SetInt(const std::string& name, int value) const;
    void SetFloat(const std::string& name, float value) const;
    void SetVec2(const std::string& name, const glm::vec2& value) const;
    void SetVec3(const std::string& name, const glm::vec3& value) const;
    void SetVec4(const std::string& name, const glm::vec4& value) const;
    void SetMat4(const std::string& name, const glm::mat4& value) const;

private:
    GLuint programId = 0;
    mutable std::unordered_map<std::string, GLint> uniformCache;

    static bool ReadFile(const char* path, std::string& out);
    static GLuint CompileStage(GLenum type, const char* code);
    bool Compile(const char* vertexCode, const char* fragmentCode);
};
