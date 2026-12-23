// A thin layer over OpenGL 4.5: objects that clean up after themselves, shaders with #include, streaming buffers.
#pragma once
#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/math.h"

namespace bc::gl {

bool init(bool verbose);                                  // loads the functions of the current context
int brokenShaders();                                      // programs the driver has refused so far; the log says why
const std::filesystem::path& assets();                    // the assets folder

enum class Kind { Buffer, VertexArray, Texture, Target };

template <Kind K>
class Object {
public:
    Object() = default;
    ~Object() { reset(); }
    Object(Object&& o) noexcept : id_(std::exchange(o.id_, 0)) {}
    Object& operator=(Object&& o) noexcept { std::swap(id_, o.id_); return *this; }
    GLuint id() const { return id_; }
    explicit operator bool() const { return id_ != 0; }
    void create() {
        reset();
        if constexpr (K == Kind::Buffer) glCreateBuffers(1, &id_);
        if constexpr (K == Kind::VertexArray) glCreateVertexArrays(1, &id_);
        if constexpr (K == Kind::Target) glCreateFramebuffers(1, &id_);
    }
    void reset() {
        if (!id_) return;
        if constexpr (K == Kind::Buffer) glDeleteBuffers(1, &id_);
        if constexpr (K == Kind::VertexArray) glDeleteVertexArrays(1, &id_);
        if constexpr (K == Kind::Texture) glDeleteTextures(1, &id_);
        if constexpr (K == Kind::Target) glDeleteFramebuffers(1, &id_);
        id_ = 0;
    }

protected:
    GLuint id_ = 0;
};

using VertexArray = Object<Kind::VertexArray>;

class Buffer : public Object<Kind::Buffer> {
public:
    void storage(size_t bytes, const void* data = nullptr, GLbitfield flags = 0) { create(); glNamedBufferStorage(id_, GLsizeiptr(std::max<size_t>(bytes, 16)), bytes ? data : nullptr, flags); }
    void bind(GLenum target, GLuint slot) const { glBindBufferBase(target, slot, id_); }
};

class Texture : public Object<Kind::Texture> {
public:
    void make2D(GLenum format, int w, int h, int levels = 1, GLenum filter = GL_LINEAR, GLenum wrap = GL_CLAMP_TO_EDGE);
    void make3D(GLenum format, int w, int h, int d, GLenum filter = GL_LINEAR, GLenum wrap = GL_REPEAT);
    void makeArray(GLenum format, int w, int h, int layers, int levels = 1, GLenum filter = GL_LINEAR, GLenum wrap = GL_CLAMP_TO_EDGE);
    void bind(int unit) const { glBindTextureUnit(GLuint(unit), id_); }
    int width = 0, height = 0;

private:
    void parameters(GLenum filter, GLenum wrap, int levels);
};

class Target : public Object<Kind::Target> {
public:
    void attach(const std::vector<const Texture*>& colours, const Texture* depth = nullptr, int layer = -1);
    void bind(int w, int h) const { glBindFramebuffer(GL_FRAMEBUFFER, id_); glViewport(0, 0, w, h); }
};

class Shader {
public:
    Shader() = default;
    // Files in assets/shaders; an empty fragment name makes a depth-only program.
    Shader(const std::string& vertex, const std::string& fragment, std::vector<std::string> defines = {});
    static Shader compute(const std::string& file);
    ~Shader() { if (id_) glDeleteProgram(id_); }
    Shader(Shader&& o) noexcept { *this = std::move(o); }
    Shader& operator=(Shader&& o) noexcept { std::swap(id_, o.id_); std::swap(uniforms_, o.uniforms_); return *this; }

    GLuint id() const { return id_; }
    const Shader& use() const { glUseProgram(id_); return *this; }
    explicit operator bool() const { return id_ != 0; }
    const Shader& set(const char* n, int v) const { glProgramUniform1i(id_, at(n), v); return *this; }
    const Shader& set(const char* n, float v) const { glProgramUniform1f(id_, at(n), v); return *this; }
    const Shader& set(const char* n, Vec2 v) const { glProgramUniform2f(id_, at(n), v.x, v.y); return *this; }
    const Shader& set(const char* n, Vec3 v) const { glProgramUniform3f(id_, at(n), v.x, v.y, v.z); return *this; }
    const Shader& set(const char* n, Vec4 v) const { glProgramUniform4f(id_, at(n), v.x, v.y, v.z, v.w); return *this; }
    const Shader& set(const char* n, const Mat4& v) const { glProgramUniformMatrix4fv(id_, at(n), 1, GL_FALSE, v.m); return *this; }

private:
    void link(const std::string& name, GLuint first, GLuint second);
    GLint at(const char* name) const;
    GLuint id_ = 0;
    mutable std::unordered_map<std::string, GLint> uniforms_;
};

// A buffer written every frame. Three frames' worth of memory stay mapped, so neither side waits for the other.
class Stream {
public:
    void create(size_t bytesPerFrame);
    void beginFrame();                                    // waits only if the GPU is three frames behind
    void endFrame();
    struct Slice { void* data; size_t offset; };
    Slice take(size_t bytes, size_t align = 256);         // data == nullptr when this frame's share is used up
    template <class T> size_t write(const T* v, size_t n, size_t align = 256) {
        const Slice s = take(n * sizeof(T), align);
        if (!s.data) return SIZE_MAX;
        std::memcpy(s.data, v, n * sizeof(T));
        return s.offset;
    }
    GLuint id() const { return buffer_.id(); }
    size_t left() const { return size_ - used_; }

private:
    Buffer buffer_;
    uint8_t* map_ = nullptr;
    size_t size_ = 0, used_ = 0;
    int frame_ = 0;
    std::array<GLsync, 3> fences_{};
};

// What the GPU does in named stretches of a frame, a few frames late.
class Timer {
public:
    void begin(const char* name);
    void end();
    void nextFrame();
    void restart() { results_.clear(); }
    struct Mean { float ms = 0, triangles = 0; int count = 0; };
    const std::map<std::string, Mean>& results() const { return results_; }   // over the last 30 frames or so
    bool enabled = false;

private:
    struct Query { GLuint time, triangles; std::string name; };
    std::array<std::vector<Query>, 4> frames_;
    std::vector<std::pair<GLuint, GLuint>> pool_;
    std::map<std::string, Mean> results_;
    int frame_ = 0;
    bool running_ = false;
};

void drawFullscreen();                                    // one triangle that covers the viewport

// Indices for quads of four vertices each: 0 1 2, 0 2 3. Shared by everything that draws quads.
constexpr uint32_t kQuadsPerDraw = 1u << 16;
const Buffer& quadIndices();
struct DrawCommand { uint32_t count, instances, first; int32_t base; uint32_t baseInstance; };   // as glMultiDrawElementsIndirect wants it

}  // namespace bc::gl
