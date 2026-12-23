#define GLAD_GL_IMPLEMENTATION
#include "render/gl.h"

#include <GLFW/glfw3.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <sstream>

#include "core/files.h"
#include "core/log.h"

namespace bc::gl {
namespace fs = std::filesystem;

bool init(bool verbose) {
    const int version = gladLoadGL(glfwGetProcAddress);
    if (!version) return false;
    auto text = [](GLenum what) { const GLubyte* s = glGetString(what); return s ? reinterpret_cast<const char*>(s) : "?"; };
    logf("OpenGL %s on %s, %s", text(GL_VERSION), text(GL_RENDERER), text(GL_VENDOR));
    if (version < GLAD_MAKE_VERSION(4, 5)) return false;
    glEnable(GL_DEBUG_OUTPUT);
    if (verbose) glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback([](GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* message, const void*) {
        static std::atomic<int> left{100};   // the same complaint may come with every frame
        if (severity != GL_DEBUG_SEVERITY_NOTIFICATION && type != GL_DEBUG_TYPE_PERFORMANCE && type != GL_DEBUG_TYPE_OTHER && left-- > 0) logf("GL: %s", message);
    }, nullptr);
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);         // needed for reversed depth
    glDisable(GL_FRAMEBUFFER_SRGB);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    return true;
}

const fs::path& assets() {
    static const fs::path path = [] {
        std::error_code ec;
        for (const fs::path& p : {executableDir() / "assets", fs::current_path() / "assets", fs::path(BC_SOURCE_ASSETS)})
            if (fs::is_directory(p / "shaders", ec)) return p;
        return fs::path("assets");
    }();
    return path;
}

// --- textures and targets --------------------------------------------------------------------------------------------

void Texture::parameters(GLenum filter, GLenum wrap, int levels) {
    const GLenum min = levels > 1 ? (filter == GL_LINEAR ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR) : filter;
    glTextureParameteri(id_, GL_TEXTURE_MIN_FILTER, GLint(min));
    glTextureParameteri(id_, GL_TEXTURE_MAG_FILTER, GLint(filter));
    for (const GLenum axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTextureParameteri(id_, axis, GLint(wrap));
}
void Texture::make2D(GLenum format, int w, int h, int levels, GLenum filter, GLenum wrap) {
    reset();
    glCreateTextures(GL_TEXTURE_2D, 1, &id_);
    glTextureStorage2D(id_, levels, format, w, h);
    width = w; height = h;
    parameters(filter, wrap, levels);
}
void Texture::make3D(GLenum format, int w, int h, int d, GLenum filter, GLenum wrap) {
    reset();
    glCreateTextures(GL_TEXTURE_3D, 1, &id_);
    glTextureStorage3D(id_, 1, format, w, h, d);
    width = w; height = h;
    parameters(filter, wrap, 1);
}
void Texture::makeArray(GLenum format, int w, int h, int layers, int levels, GLenum filter, GLenum wrap) {
    reset();
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id_);
    glTextureStorage3D(id_, levels, format, w, h, layers);
    width = w; height = h;
    parameters(filter, wrap, levels);
}

void Target::attach(const std::vector<const Texture*>& colours, const Texture* depth, int layer) {
    if (!id_) create();
    std::vector<GLenum> draw;
    for (size_t i = 0; i < colours.size(); ++i) {
        const auto point = GLenum(GL_COLOR_ATTACHMENT0 + i);
        glNamedFramebufferTexture(id_, point, colours[i]->id(), 0);
        draw.push_back(point);
    }
    if (draw.empty()) glNamedFramebufferDrawBuffer(id_, GL_NONE);
    else glNamedFramebufferDrawBuffers(id_, GLsizei(draw.size()), draw.data());
    if (depth) {
        if (layer >= 0) glNamedFramebufferTextureLayer(id_, GL_DEPTH_ATTACHMENT, depth->id(), 0, layer);
        else glNamedFramebufferTexture(id_, GL_DEPTH_ATTACHMENT, depth->id(), 0);
    }
    const GLenum status = glCheckNamedFramebufferStatus(id_, GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) logf("Incomplete framebuffer: 0x%X", status);
}

// --- shaders ---------------------------------------------------------------------------------------------------------

namespace {

int broken = 0;

std::string readShader(const std::string& name, int depth = 0) {
    std::ifstream f(assets() / "shaders" / name);
    if (!f || depth > 8) { logf("Shader file missing: %s", name.c_str()); return {}; }
    std::string line, out;
    int number = 0;
    while (std::getline(f, line)) {
        ++number;
        if (line.rfind("#include", 0) == 0) {
            const size_t a = line.find('"'), b = line.rfind('"');
            out += readShader(line.substr(a + 1, b - a - 1), depth + 1) + "#line " + std::to_string(number + 1) + "\n";
        } else out += line + "\n";
    }
    return out;
}

GLuint compile(GLenum type, const std::string& name, const std::vector<std::string>& defines) {
    std::string head = "#version 450 core\n";
    for (const std::string& d : defines) head += "#define " + d + "\n";
    if (type == GL_VERTEX_SHADER) head += "#define VERTEX\n";
    const std::string body = readShader(name);
    const char* parts[] = {head.c_str(), "#line 1\n", body.c_str()};
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 3, parts, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char text[4096];
        glGetShaderInfoLog(s, sizeof text, nullptr, text);
        logf("%s does not compile:\n%s", name.c_str(), text);
    }
    return s;
}

}  // namespace

int brokenShaders() { return broken; }

Shader::Shader(const std::string& vertex, const std::string& fragment, std::vector<std::string> defines) {
    link(vertex + " + " + fragment, compile(GL_VERTEX_SHADER, vertex, defines), fragment.empty() ? 0 : compile(GL_FRAGMENT_SHADER, fragment, defines));
}

Shader Shader::compute(const std::string& file) {
    Shader s;
    s.link(file, compile(GL_COMPUTE_SHADER, file, {}), 0);
    return s;
}

void Shader::link(const std::string& name, GLuint first, GLuint second) {
    id_ = glCreateProgram();
    for (const GLuint s : {first, second}) if (s) glAttachShader(id_, s);
    glLinkProgram(id_);
    GLint ok = 0;
    glGetProgramiv(id_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char text[4096];
        glGetProgramInfoLog(id_, sizeof text, nullptr, text);
        logf("%s: does not link:\n%s", name.c_str(), text);
        ++broken;
    }
    for (const GLuint s : {first, second}) if (s) glDeleteShader(s);
}

GLint Shader::at(const char* name) const {
    const auto it = uniforms_.find(name);
    if (it != uniforms_.end()) return it->second;
    return uniforms_[name] = glGetUniformLocation(id_, name);
}

// --- streaming -------------------------------------------------------------------------------------------------------

void Stream::create(size_t bytesPerFrame) {
    size_ = bytesPerFrame;
    constexpr GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    buffer_.storage(size_ * 3, nullptr, flags);
    map_ = static_cast<uint8_t*>(glMapNamedBufferRange(buffer_.id(), 0, GLsizeiptr(size_ * 3), flags));
}
void Stream::beginFrame() {
    if (GLsync& f = fences_[size_t(frame_)]) {
        glClientWaitSync(f, GL_SYNC_FLUSH_COMMANDS_BIT, 1'000'000'000);
        glDeleteSync(f);
        f = nullptr;
    }
    used_ = 0;
}
void Stream::endFrame() {
    fences_[size_t(frame_)] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    frame_ = (frame_ + 1) % 3;
}
Stream::Slice Stream::take(size_t bytes, size_t align) {
    const size_t at = (used_ + align - 1) / align * align;
    if (at + bytes > size_) return {nullptr, 0};
    used_ = at + bytes;
    const size_t offset = size_t(frame_) * size_ + at;
    return {map_ + offset, offset};
}

// --- timing ----------------------------------------------------------------------------------------------------------

void Timer::begin(const char* name) {
    if (!enabled) return;
    Query q{0, 0, name};
    if (pool_.empty()) {
        glCreateQueries(GL_TIME_ELAPSED, 1, &q.time);
        glCreateQueries(GL_PRIMITIVES_GENERATED, 1, &q.triangles);
    } else {
        q.time = pool_.back().first;
        q.triangles = pool_.back().second;
        pool_.pop_back();
    }
    glBeginQuery(GL_TIME_ELAPSED, q.time);
    glBeginQuery(GL_PRIMITIVES_GENERATED, q.triangles);
    frames_[size_t(frame_)].push_back(q);
    running_ = true;
}
void Timer::end() {
    if (!running_) return;
    glEndQuery(GL_TIME_ELAPSED);
    glEndQuery(GL_PRIMITIVES_GENERATED);
    running_ = false;
}
void Timer::nextFrame() {
    frame_ = (frame_ + 1) % 4;
    for (const Query& q : frames_[size_t(frame_)]) {
        GLuint64 ns = 0, triangles = 0;
        glGetQueryObjectui64v(q.time, GL_QUERY_RESULT, &ns);
        glGetQueryObjectui64v(q.triangles, GL_QUERY_RESULT, &triangles);
        Mean& m = results_[q.name];
        m.count = std::min(m.count + 1, 30);
        m.ms += (float(double(ns) * 1e-6) - m.ms) / float(m.count);
        m.triangles += (float(triangles) - m.triangles) / float(m.count);
        pool_.push_back({q.time, q.triangles});
    }
    frames_[size_t(frame_)].clear();
}

void drawFullscreen() {
    static const VertexArray& empty = *[] { auto* v = new VertexArray; v->create(); return v; }();   // outlives the context on purpose
    glBindVertexArray(empty.id());
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

const Buffer& quadIndices() {
    static const Buffer& buffer = *[] {
        std::vector<uint32_t> index(size_t(kQuadsPerDraw) * 6);
        for (uint32_t q = 0; q < kQuadsPerDraw; ++q) {
            const uint32_t v = q * 4, k[6] = {v, v + 1, v + 2, v, v + 2, v + 3};
            std::copy(k, k + 6, &index[size_t(q) * 6]);
        }
        auto* b = new Buffer;
        b->storage(index.size() * 4, index.data());
        return b;
    }();
    return buffer;
}

}  // namespace bc::gl
