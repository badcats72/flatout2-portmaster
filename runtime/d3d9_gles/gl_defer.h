#pragma once
// GL thread (FO2_GL_THREAD=0 turns it off): the render thread's GL calls run on a thread of their own.
//
// On the RG34XX-SP under Knulli the render thread is the limit on busy scenes: ~18 us per draw, ~12 of them in
// the Mali driver and ~6 in this layer (translating D3D9 state, choosing programs, filtering redundant state).
// Here the render thread keeps doing the translation but no longer calls the driver: every GL call it makes is
// written into a ring (the function and its arguments, as a small closure), and the "gl" thread, which owns the
// GL context, replays the ring in order. The two halves of a draw then run on two cores at once.
//  - Calls with no result are queued. The bytes they point at (uniform values, buffer and texture data,
//    client-side vertex arrays and indices) are copied into the ring, since the caller may reuse them at once.
//  - Calls that return something or write through a pointer (glGet*, glGen*, glCreate*, glCheckFramebufferStatus,
//    glReadPixels, glFinish ...) wait: the closure runs on the GL thread and the render thread waits for it.
//  - Client-side vertex arrays (UP draws, overlays): glVertexAttribPointer with no array buffer bound is only
//    remembered; each draw copies the vertices it reads and points the attributes at the copy.
// Only the thread that turned recording on (the render thread) records; any other thread (the presenter with
// its own context, the main thread at startup) calls the driver directly.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace gldefer {

struct Rec { void (*run)(Rec*); uint32_t bytes; uint32_t pad; };   // a closure (or payload) follows; nullptr run = wrap marker
static_assert(sizeof(Rec) == 16, "Rec");
constexpr size_t kRingBytes = size_t(16) << 20;
constexpr size_t kBigPayload = size_t(1) << 20;   // larger payloads go to the heap

inline uint8_t* g_ring = nullptr;
inline std::atomic<uint64_t> g_head{0}, g_tail{0};
inline std::atomic<bool> g_sleeping{false}, g_stop{false}, g_on{false};
inline thread_local bool tl_rec = false;
inline std::mutex g_wakeM, g_doneM;
inline std::condition_variable g_wakeCv, g_doneCv;
inline uint64_t g_sinceWake = 0;
// statistics (render thread): records, bytes, synchronous calls, waits for room in the ring and for sync calls
inline uint64_t g_recs = 0, g_bytes = 0, g_syncs = 0, g_fullNs = 0, g_syncNs = 0;
inline std::unordered_map<const char*, uint64_t> g_syncByName;   // synchronous calls by function (render thread)

inline bool recording() { return tl_rec; }
inline uint64_t nowNs() { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }

inline void wake() {
    g_sinceWake = 0;
    if (g_sleeping.load(std::memory_order_seq_cst)) { std::lock_guard<std::mutex> l(g_wakeM); g_wakeCv.notify_one(); }
}

// Room for need bytes (a multiple of 16) at the producer's position; returns where to write and the new head.
inline uint8_t* reserve(size_t need, uint64_t& newHead) {
    uint64_t h = g_head.load(std::memory_order_relaxed);
    size_t pos = size_t(h & (kRingBytes - 1));
    const size_t toEnd = kRingBytes - pos;
    const size_t total = need <= toEnd ? need : need + toEnd;
    if (kRingBytes - (h - g_tail.load(std::memory_order_acquire)) < total + 16) {
        const uint64_t t0 = nowNs();
        while (kRingBytes - (h - g_tail.load(std::memory_order_acquire)) < total + 16) { wake(); std::this_thread::yield(); }
        g_fullNs += nowNs() - t0;
    }
    if (need > toEnd) {   // wrap: a marker covers the end of the ring
        Rec* w = reinterpret_cast<Rec*>(g_ring + pos);
        w->run = nullptr; w->bytes = uint32_t(toEnd);
        h += toEnd; pos = 0;
    }
    newHead = h + need;
    return g_ring + pos;
}
inline void commit(uint64_t newHead, size_t need) {
    g_head.store(newHead, std::memory_order_release);
    ++g_recs; g_bytes += need;
    if (++g_sinceWake >= 32) wake();
}

template <class Fn>
inline void runFn(Rec* r) { Fn* f = reinterpret_cast<Fn*>(r + 1); (*f)(); f->~Fn(); }

// Queue f() for the GL thread.
template <class F>
inline void post(F&& f) {
    using Fn = std::decay_t<F>;
    static_assert(alignof(Fn) <= 16, "closure alignment");
    constexpr size_t need = (sizeof(Rec) + sizeof(Fn) + 15) & ~size_t(15);
    uint64_t nh;
    Rec* r = reinterpret_cast<Rec*>(reserve(need, nh));
    r->run = &runFn<Fn>; r->bytes = uint32_t(need);
    new (r + 1) Fn(std::forward<F>(f));
    commit(nh, need);
}

template <class Fn, size_t FnBytes>
inline void runDataFn(Rec* r) {
    Fn* f = reinterpret_cast<Fn*>(r + 1);
    (*f)(reinterpret_cast<const uint8_t*>(r + 1) + FnBytes);
    f->~Fn();
}
// Queue f(data) with n bytes copied into the ring; fill(dst) writes them (called before the record is published).
template <class Fill, class F>
inline void postFill(size_t n, Fill&& fill, F&& f) {
    using Fn = std::decay_t<F>;
    static_assert(alignof(Fn) <= 16, "closure alignment");
    if (n > kBigPayload) {
        uint8_t* heap = static_cast<uint8_t*>(std::malloc(n));
        fill(heap);
        post([heap, fn = Fn(std::forward<F>(f))]() mutable { fn(heap); std::free(heap); });
        return;
    }
    constexpr size_t fnBytes = (sizeof(Fn) + 15) & ~size_t(15);
    const size_t need = sizeof(Rec) + fnBytes + ((n + 15) & ~size_t(15));
    uint64_t nh;
    Rec* r = reinterpret_cast<Rec*>(reserve(need, nh));
    r->run = &runDataFn<Fn, fnBytes>; r->bytes = uint32_t(need);
    new (r + 1) Fn(std::forward<F>(f));
    fill(reinterpret_cast<uint8_t*>(r + 1) + fnBytes);
    commit(nh, need);
}
// Queue f(copy of src[0..n)) (f gets nullptr when src is null).
template <class F>
inline void postData(const void* src, size_t n, F&& f) {
    if (!src) { post([fn = std::decay_t<F>(std::forward<F>(f))]() mutable { fn(nullptr); }); return; }
    postFill(n, [&](uint8_t* dst) { if (n) std::memcpy(dst, src, n); }, std::forward<F>(f));
}

// Run f() on the GL thread and wait for it (its result is returned).
template <class F>
inline auto call(const char* what, F&& f) -> decltype(f()) {
    using R = decltype(f());
    std::atomic<bool> done{false};
    const uint64_t t0 = nowNs();
    ++g_syncs; ++g_syncByName[what];
    auto waitDone = [&] {
        wake();
        for (int i = 0; i < 200 && !done.load(std::memory_order_acquire); ++i) std::this_thread::yield();
        if (!done.load(std::memory_order_acquire)) {
            std::unique_lock<std::mutex> l(g_doneM);
            while (!done.load(std::memory_order_acquire)) g_doneCv.wait_for(l, std::chrono::milliseconds(2));
        }
        g_syncNs += nowNs() - t0;
    };
    auto notify = [&] { done.store(true, std::memory_order_release); { std::lock_guard<std::mutex> l(g_doneM); } g_doneCv.notify_all(); };
    if constexpr (std::is_void_v<R>) {
        post([&] { f(); notify(); });
        waitDone();
    } else {
        R result{};
        post([&] { result = f(); notify(); });
        waitDone();
        return result;
    }
}
// Wait until the GL thread has run everything queued so far.
inline void finish(const char* what) { if (tl_rec) call(what, [] {}); }

// The GL thread: replays the ring until stop() (makeCurrent runs first; false = could not take the context).
inline void loop() {
    for (;;) {
        const uint64_t t = g_tail.load(std::memory_order_relaxed);
        if (t == g_head.load(std::memory_order_acquire)) {
            std::unique_lock<std::mutex> l(g_wakeM);
            g_sleeping.store(true, std::memory_order_seq_cst);
            if (t == g_head.load(std::memory_order_seq_cst)) {
                if (g_stop.load()) { g_sleeping.store(false); return; }
                g_wakeCv.wait_for(l, std::chrono::milliseconds(1));
            }
            g_sleeping.store(false, std::memory_order_relaxed);
            continue;
        }
        Rec* r = reinterpret_cast<Rec*>(g_ring + (t & (kRingBytes - 1)));
        const uint32_t bytes = r->bytes;
        if (r->run) r->run(r);
        g_tail.store(t + bytes, std::memory_order_release);
    }
}

// ---- client-side vertex arrays (recording side) ----
struct Attrib { bool enabled = false, client = false; GLint size = 4; GLenum type = GL_FLOAT; GLboolean norm = GL_FALSE; GLsizei stride = 0; const void* ptr = nullptr; };
struct Client { GLuint arrayBuffer = 0, elementBuffer = 0; GLint unpackAlign = 4; Attrib a[16]; };
inline Client g_client;
inline size_t typeBytes(GLenum t) {
    switch (t) {
        case GL_BYTE: case GL_UNSIGNED_BYTE: return 1;
        case GL_SHORT: case GL_UNSIGNED_SHORT: case 0x140B /* GL_HALF_FLOAT */: case 0x8D61 /* GL_HALF_FLOAT_OES */: return 2;
        default: return 4;
    }
}
inline bool anyClientArray() {
    for (const Attrib& x : g_client.a) if (x.enabled && x.client) return true;
    return false;
}
// Draw with client arrays: the vertices [first, first + count) of every enabled client attribute (and, for an
// indexed draw, the indices) are copied; on the GL thread the attributes are pointed at the copy, then draw(copy of
// indices or null) runs.
template <class Draw>
inline void clientDraw(GLint first, GLsizei count, const void* indices, size_t indexBytes, Draw&& draw) {
    const uint8_t* lo = nullptr; const uint8_t* hi = nullptr;
    struct Ptr { GLuint index; GLint size; GLenum type; GLboolean norm; GLsizei stride; size_t offset; };
    Ptr ptrs[16]; int n = 0;
    for (GLuint i = 0; i < 16; ++i) {
        const Attrib& x = g_client.a[i];
        if (!x.enabled || !x.client || !x.ptr) continue;
        const size_t elem = size_t(x.size) * typeBytes(x.type), step = x.stride ? size_t(x.stride) : elem;
        const uint8_t* a = static_cast<const uint8_t*>(x.ptr) + size_t(first) * step;
        const uint8_t* b = static_cast<const uint8_t*>(x.ptr) + (size_t(first) + size_t(count ? count - 1 : 0)) * step + elem;
        if (!lo || a < lo) lo = a;
        if (!hi || b > hi) hi = b;
        ptrs[n++] = Ptr{i, x.size, x.type, x.norm, x.stride, 0};
    }
    for (int k = 0; k < n; ++k) ptrs[k].offset = size_t(static_cast<const uint8_t*>(g_client.a[ptrs[k].index].ptr) - lo);
    const size_t vbytes = size_t(hi - lo), ibOff = (vbytes + 15) & ~size_t(15);
    const GLuint bound = g_client.arrayBuffer;
    struct Info { Ptr p[16]; int n; size_t ibOff; size_t indexBytes; GLuint bound; };
    Info info; std::memcpy(info.p, ptrs, sizeof(Ptr) * size_t(n)); info.n = n; info.ibOff = ibOff; info.indexBytes = indexBytes; info.bound = bound;
    postFill(ibOff + indexBytes,
             [&](uint8_t* dst) { std::memcpy(dst, lo, vbytes); if (indexBytes) std::memcpy(dst + ibOff, indices, indexBytes); },
             [info, draw = std::decay_t<Draw>(std::forward<Draw>(draw))](const uint8_t* data) {
                 if (info.bound) glBindBuffer(GL_ARRAY_BUFFER, 0);
                 for (int k = 0; k < info.n; ++k) {
                     const Ptr& p = info.p[k];
                     glVertexAttribPointer(p.index, p.size, p.type, p.norm, p.stride, data + p.offset);
                 }
                 if (info.bound) glBindBuffer(GL_ARRAY_BUFFER, info.bound);
                 draw(data, info.indexBytes ? data + info.ibOff : nullptr);
             });
}
inline size_t indexSize(GLenum t) { return t == GL_UNSIGNED_BYTE ? 1 : t == GL_UNSIGNED_SHORT ? 2 : 4; }
inline uint32_t maxIndex(const void* p, GLsizei n, GLenum t) {
    uint32_t m = 0;
    if (t == GL_UNSIGNED_SHORT) { const uint16_t* s = static_cast<const uint16_t*>(p); for (GLsizei i = 0; i < n; ++i) m = s[i] > m ? s[i] : m; }
    else if (t == GL_UNSIGNED_BYTE) { const uint8_t* s = static_cast<const uint8_t*>(p); for (GLsizei i = 0; i < n; ++i) m = s[i] > m ? s[i] : m; }
    else { const uint32_t* s = static_cast<const uint32_t*>(p); for (GLsizei i = 0; i < n; ++i) m = s[i] > m ? s[i] : m; }
    return m;
}
// bytes glTex(Sub)Image2D reads (0: format not handled here: the call waits instead)
inline size_t imageBytes(GLsizei w, GLsizei h, GLenum format, GLenum type) {
    size_t bpp = 0;
    if (type == GL_UNSIGNED_BYTE) bpp = format == GL_RGBA ? 4 : format == GL_RGB ? 3 : format == GL_LUMINANCE_ALPHA ? 2 : (format == GL_ALPHA || format == GL_LUMINANCE) ? 1 : 0;
    else if (type == GL_UNSIGNED_SHORT_5_6_5 || type == GL_UNSIGNED_SHORT_5_5_5_1 || type == GL_UNSIGNED_SHORT_4_4_4_4) bpp = 2;
    if (!bpp || w <= 0 || h <= 0) return 0;
    const size_t align = size_t(g_client.unpackAlign > 0 ? g_client.unpackAlign : 4);
    const size_t row = size_t(w) * bpp, pitch = (row + align - 1) / align * align;
    return pitch * size_t(h - 1) + row;
}

}  // namespace gldefer

// ---- wrappers: the layer's GL calls (names redirected by the macros at the end) ----
#define GLD_POST(expr) do { if (!::gldefer::tl_rec) { expr; return; } ::gldefer::post([=] { expr; }); } while (0)
#define GLD_SYNC(what, expr) do { if (!::gldefer::tl_rec) return expr; return ::gldefer::call(what, [&] { return expr; }); } while (0)

inline void gld_glActiveTexture(GLenum a) { GLD_POST(glActiveTexture(a)); }
inline void gld_glAttachShader(GLuint p, GLuint s) { GLD_POST(glAttachShader(p, s)); }
inline void gld_glBindAttribLocation(GLuint p, GLuint i, const GLchar* name) {
    if (!gldefer::tl_rec) { glBindAttribLocation(p, i, name); return; }
    gldefer::postData(name, std::strlen(name) + 1, [p, i](const void* n) { glBindAttribLocation(p, i, static_cast<const GLchar*>(n)); });
}
inline void gld_glBindBuffer(GLenum t, GLuint b) {
    if (gldefer::tl_rec) { if (t == GL_ARRAY_BUFFER) gldefer::g_client.arrayBuffer = b; else if (t == GL_ELEMENT_ARRAY_BUFFER) gldefer::g_client.elementBuffer = b; }
    GLD_POST(glBindBuffer(t, b));
}
inline void gld_glBindFramebuffer(GLenum t, GLuint f) { GLD_POST(glBindFramebuffer(t, f)); }
inline void gld_glBindRenderbuffer(GLenum t, GLuint r) { GLD_POST(glBindRenderbuffer(t, r)); }
inline void gld_glBindTexture(GLenum t, GLuint x) { GLD_POST(glBindTexture(t, x)); }
inline void gld_glBlendColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { GLD_POST(glBlendColor(r, g, b, a)); }
inline void gld_glBlendEquation(GLenum m) { GLD_POST(glBlendEquation(m)); }
inline void gld_glBlendEquationSeparate(GLenum a, GLenum b) { GLD_POST(glBlendEquationSeparate(a, b)); }
inline void gld_glBlendFunc(GLenum a, GLenum b) { GLD_POST(glBlendFunc(a, b)); }
inline void gld_glBlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { GLD_POST(glBlendFuncSeparate(a, b, c, d)); }
inline void gld_glBufferData(GLenum t, GLsizeiptr n, const void* d, GLenum u) {
    if (!gldefer::tl_rec) { glBufferData(t, n, d, u); return; }
    gldefer::postData(d, size_t(n), [t, n, u](const void* p) { glBufferData(t, n, p, u); });
}
inline void gld_glBufferSubData(GLenum t, GLintptr o, GLsizeiptr n, const void* d) {
    if (!gldefer::tl_rec) { glBufferSubData(t, o, n, d); return; }
    gldefer::postData(d, size_t(n), [t, o, n](const void* p) { glBufferSubData(t, o, n, p); });
}
inline GLenum gld_glCheckFramebufferStatus(GLenum t) { GLD_SYNC("glCheckFramebufferStatus", glCheckFramebufferStatus(t)); }
inline void gld_glClear(GLbitfield m) { GLD_POST(glClear(m)); }
inline void gld_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { GLD_POST(glClearColor(r, g, b, a)); }
inline void gld_glClearDepthf(GLfloat d) { GLD_POST(glClearDepthf(d)); }
inline void gld_glClearStencil(GLint s) { GLD_POST(glClearStencil(s)); }
inline void gld_glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { GLD_POST(glColorMask(r, g, b, a)); }
inline void gld_glCompileShader(GLuint s) { GLD_POST(glCompileShader(s)); }
inline void gld_glCopyTexSubImage2D(GLenum t, GLint l, GLint xo, GLint yo, GLint x, GLint y, GLsizei w, GLsizei h) { GLD_POST(glCopyTexSubImage2D(t, l, xo, yo, x, y, w, h)); }
inline GLuint gld_glCreateProgram() { GLD_SYNC("glCreateProgram", glCreateProgram()); }
inline GLuint gld_glCreateShader(GLenum t) { GLD_SYNC("glCreateShader", glCreateShader(t)); }
inline void gld_glCullFace(GLenum m) { GLD_POST(glCullFace(m)); }
#define GLD_DELETE(name) inline void gld_##name(GLsizei n, const GLuint* ids) { \
    if (!gldefer::tl_rec) { name(n, ids); return; } \
    gldefer::postData(ids, size_t(n) * sizeof(GLuint), [n](const void* p) { name(n, static_cast<const GLuint*>(p)); }); }
inline void gld_glDeleteBuffers(GLsizei n, const GLuint* ids) {
    if (!gldefer::tl_rec) { glDeleteBuffers(n, ids); return; }
    for (GLsizei i = 0; i < n; ++i) {   // deleting a bound buffer unbinds it
        if (ids[i] == gldefer::g_client.arrayBuffer) gldefer::g_client.arrayBuffer = 0;
        if (ids[i] == gldefer::g_client.elementBuffer) gldefer::g_client.elementBuffer = 0;
    }
    gldefer::postData(ids, size_t(n) * sizeof(GLuint), [n](const void* p) { glDeleteBuffers(n, static_cast<const GLuint*>(p)); });
}
GLD_DELETE(glDeleteFramebuffers)
GLD_DELETE(glDeleteRenderbuffers)
GLD_DELETE(glDeleteTextures)
inline void gld_glDeleteProgram(GLuint p) { GLD_POST(glDeleteProgram(p)); }
inline void gld_glDeleteShader(GLuint s) { GLD_POST(glDeleteShader(s)); }
inline void gld_glDepthFunc(GLenum f) { GLD_POST(glDepthFunc(f)); }
inline void gld_glDepthMask(GLboolean m) { GLD_POST(glDepthMask(m)); }
inline void gld_glDepthRangef(GLfloat n, GLfloat f) { GLD_POST(glDepthRangef(n, f)); }
inline void gld_glDetachShader(GLuint p, GLuint s) { GLD_POST(glDetachShader(p, s)); }
inline void gld_glDisable(GLenum c) { GLD_POST(glDisable(c)); }
inline void gld_glEnable(GLenum c) { GLD_POST(glEnable(c)); }
inline void gld_glDisableVertexAttribArray(GLuint i) {
    if (gldefer::tl_rec && i < 16) gldefer::g_client.a[i].enabled = false;
    GLD_POST(glDisableVertexAttribArray(i));
}
inline void gld_glEnableVertexAttribArray(GLuint i) {
    if (gldefer::tl_rec && i < 16) gldefer::g_client.a[i].enabled = true;
    GLD_POST(glEnableVertexAttribArray(i));
}
inline void gld_glVertexAttribPointer(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* ptr) {
    if (!gldefer::tl_rec) { glVertexAttribPointer(i, size, type, norm, stride, ptr); return; }
    if (i < 16) {
        gldefer::Attrib& a = gldefer::g_client.a[i];
        a.client = gldefer::g_client.arrayBuffer == 0;
        a.size = size; a.type = type; a.norm = norm; a.stride = stride; a.ptr = ptr;
        if (a.client) return;   // set at each draw, pointing at the copy of the vertices
    }
    gldefer::post([=] { glVertexAttribPointer(i, size, type, norm, stride, ptr); });
}
inline void gld_glDrawArrays(GLenum m, GLint first, GLsizei count) {
    if (!gldefer::tl_rec) { glDrawArrays(m, first, count); return; }
    if (!gldefer::anyClientArray()) { gldefer::post([=] { glDrawArrays(m, first, count); }); return; }
    // the vertices from 0 to the last one drawn are copied, so the draw runs unchanged on the copy
    gldefer::clientDraw(0, first + count, nullptr, 0, [=](const uint8_t*, const uint8_t*) { glDrawArrays(m, first, count); });
}
inline void gld_glDrawElements(GLenum m, GLsizei count, GLenum type, const void* indices) {
    if (!gldefer::tl_rec) { glDrawElements(m, count, type, indices); return; }
    const bool clientIdx = gldefer::g_client.elementBuffer == 0;
    if (!gldefer::anyClientArray()) {
        if (!clientIdx) { gldefer::post([=] { glDrawElements(m, count, type, indices); }); return; }
        gldefer::postData(indices, size_t(count) * gldefer::indexSize(type), [=](const void* p) { glDrawElements(m, count, type, p); });
        return;
    }
    if (!clientIdx) {   // client vertices with an index buffer: the vertex range is unknown here, so the draw waits
        gldefer::call("glDrawElements (client vertices, index buffer)", [&] {
            for (GLuint i = 0; i < 16; ++i) {
                const gldefer::Attrib& a = gldefer::g_client.a[i];
                if (a.enabled && a.client) { glBindBuffer(GL_ARRAY_BUFFER, 0); glVertexAttribPointer(i, a.size, a.type, a.norm, a.stride, a.ptr); }
            }
            glBindBuffer(GL_ARRAY_BUFFER, gldefer::g_client.arrayBuffer);
            glDrawElements(m, count, type, indices);
        });
        return;
    }
    const uint32_t top = gldefer::maxIndex(indices, count, type);
    gldefer::clientDraw(0, GLsizei(top + 1), indices, size_t(count) * gldefer::indexSize(type),
                        [=](const uint8_t*, const uint8_t* idx) { glDrawElements(m, count, type, idx); });
}
inline void gld_glFinish() { if (!gldefer::tl_rec) { glFinish(); return; } gldefer::call("glFinish", [] { glFinish(); }); }
inline void gld_glFlush() { GLD_POST(glFlush()); }
inline void gld_glFramebufferRenderbuffer(GLenum t, GLenum a, GLenum rt, GLuint r) { GLD_POST(glFramebufferRenderbuffer(t, a, rt, r)); }
inline void gld_glFramebufferTexture2D(GLenum t, GLenum a, GLenum tt, GLuint x, GLint l) { GLD_POST(glFramebufferTexture2D(t, a, tt, x, l)); }
inline void gld_glFrontFace(GLenum m) { GLD_POST(glFrontFace(m)); }
#define GLD_GEN(name) inline void gld_##name(GLsizei n, GLuint* ids) { \
    if (!gldefer::tl_rec) { name(n, ids); return; } \
    gldefer::call(#name, [&] { name(n, ids); }); }
GLD_GEN(glGenBuffers)
GLD_GEN(glGenFramebuffers)
GLD_GEN(glGenRenderbuffers)
GLD_GEN(glGenTextures)
inline void gld_glGenerateMipmap(GLenum t) { GLD_POST(glGenerateMipmap(t)); }
inline GLenum gld_glGetError() { GLD_SYNC("glGetError", glGetError()); }
inline void gld_glGetIntegerv(GLenum p, GLint* v) { if (!gldefer::tl_rec) { glGetIntegerv(p, v); return; } gldefer::call("glGetIntegerv", [&] { glGetIntegerv(p, v); }); }
inline void gld_glGetProgramiv(GLuint p, GLenum n, GLint* v) { if (!gldefer::tl_rec) { glGetProgramiv(p, n, v); return; } gldefer::call("glGetProgramiv", [&] { glGetProgramiv(p, n, v); }); }
inline void gld_glGetShaderiv(GLuint s, GLenum n, GLint* v) { if (!gldefer::tl_rec) { glGetShaderiv(s, n, v); return; } gldefer::call("glGetShaderiv", [&] { glGetShaderiv(s, n, v); }); }
inline void gld_glGetProgramInfoLog(GLuint p, GLsizei n, GLsizei* l, GLchar* s) { if (!gldefer::tl_rec) { glGetProgramInfoLog(p, n, l, s); return; } gldefer::call("glGetProgramInfoLog", [&] { glGetProgramInfoLog(p, n, l, s); }); }
inline void gld_glGetShaderInfoLog(GLuint p, GLsizei n, GLsizei* l, GLchar* s) { if (!gldefer::tl_rec) { glGetShaderInfoLog(p, n, l, s); return; } gldefer::call("glGetShaderInfoLog", [&] { glGetShaderInfoLog(p, n, l, s); }); }
inline void gld_glGetShaderSource(GLuint p, GLsizei n, GLsizei* l, GLchar* s) { if (!gldefer::tl_rec) { glGetShaderSource(p, n, l, s); return; } gldefer::call("glGetShaderSource", [&] { glGetShaderSource(p, n, l, s); }); }
inline const GLubyte* gld_glGetString(GLenum n) { GLD_SYNC("glGetString", glGetString(n)); }
inline GLint gld_glGetUniformLocation(GLuint p, const GLchar* n) { GLD_SYNC("glGetUniformLocation", glGetUniformLocation(p, n)); }
inline GLboolean gld_glIsEnabled(GLenum c) { GLD_SYNC("glIsEnabled", glIsEnabled(c)); }
inline void gld_glLinkProgram(GLuint p) { GLD_POST(glLinkProgram(p)); }
inline void gld_glPixelStorei(GLenum p, GLint v) {
    if (gldefer::tl_rec && p == GL_UNPACK_ALIGNMENT) gldefer::g_client.unpackAlign = v;
    GLD_POST(glPixelStorei(p, v));
}
inline void gld_glPolygonOffset(GLfloat f, GLfloat u) { GLD_POST(glPolygonOffset(f, u)); }
inline void gld_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void* p) {
    if (!gldefer::tl_rec) { glReadPixels(x, y, w, h, f, t, p); return; }
    gldefer::call("glReadPixels", [&] { glReadPixels(x, y, w, h, f, t, p); });
}
inline void gld_glRenderbufferStorage(GLenum t, GLenum f, GLsizei w, GLsizei h) { GLD_POST(glRenderbufferStorage(t, f, w, h)); }
inline void gld_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { GLD_POST(glScissor(x, y, w, h)); }
inline void gld_glShaderSource(GLuint s, GLsizei n, const GLchar* const* str, const GLint* len) {
    if (!gldefer::tl_rec) { glShaderSource(s, n, str, len); return; }
    gldefer::call("glShaderSource", [&] { glShaderSource(s, n, str, len); });
}
inline void gld_glStencilFuncSeparate(GLenum f, GLenum fn, GLint r, GLuint m) { GLD_POST(glStencilFuncSeparate(f, fn, r, m)); }
inline void gld_glStencilMask(GLuint m) { GLD_POST(glStencilMask(m)); }
inline void gld_glStencilOpSeparate(GLenum f, GLenum a, GLenum b, GLenum c) { GLD_POST(glStencilOpSeparate(f, a, b, c)); }
inline void gld_glTexImage2D(GLenum t, GLint l, GLint inf, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void* p) {
    if (!gldefer::tl_rec) { glTexImage2D(t, l, inf, w, h, b, f, ty, p); return; }
    const size_t n = p ? gldefer::imageBytes(w, h, f, ty) : 0;
    if (p && !n) { gldefer::call("glTexImage2D (format)", [&] { glTexImage2D(t, l, inf, w, h, b, f, ty, p); }); return; }
    gldefer::postData(p, n, [=](const void* d) { glTexImage2D(t, l, inf, w, h, b, f, ty, d); });
}
inline void gld_glTexParameteri(GLenum t, GLenum p, GLint v) { GLD_POST(glTexParameteri(t, p, v)); }
inline void gld_glTexSubImage2D(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void* p) {
    if (!gldefer::tl_rec) { glTexSubImage2D(t, l, x, y, w, h, f, ty, p); return; }
    const size_t n = gldefer::imageBytes(w, h, f, ty);
    if (!n) { gldefer::call("glTexSubImage2D (format)", [&] { glTexSubImage2D(t, l, x, y, w, h, f, ty, p); }); return; }
    gldefer::postData(p, n, [=](const void* d) { glTexSubImage2D(t, l, x, y, w, h, f, ty, d); });
}
inline void gld_glUniform1f(GLint l, GLfloat a) { GLD_POST(glUniform1f(l, a)); }
inline void gld_glUniform1i(GLint l, GLint a) { GLD_POST(glUniform1i(l, a)); }
inline void gld_glUniform2f(GLint l, GLfloat a, GLfloat b) { GLD_POST(glUniform2f(l, a, b)); }
inline void gld_glUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { GLD_POST(glUniform4f(l, a, b, c, d)); }
#define GLD_UNIFORMV(name, T, per) inline void gld_##name(GLint l, GLsizei n, const T* v) { \
    if (!gldefer::tl_rec) { name(l, n, v); return; } \
    gldefer::postData(v, size_t(n) * (per) * sizeof(T), [l, n](const void* p) { name(l, n, static_cast<const T*>(p)); }); }
GLD_UNIFORMV(glUniform1iv, GLint, 1)
GLD_UNIFORMV(glUniform4fv, GLfloat, 4)
GLD_UNIFORMV(glUniform4iv, GLint, 4)
inline void gld_glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) {
    if (!gldefer::tl_rec) { glUniformMatrix4fv(l, n, t, v); return; }
    gldefer::postData(v, size_t(n) * 16 * sizeof(GLfloat), [l, n, t](const void* p) { glUniformMatrix4fv(l, n, t, static_cast<const GLfloat*>(p)); });
}
inline void gld_glUseProgram(GLuint p) { GLD_POST(glUseProgram(p)); }
inline void gld_glVertexAttrib4f(GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { GLD_POST(glVertexAttrib4f(i, x, y, z, w)); }
inline void gld_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { GLD_POST(glViewport(x, y, w, h)); }

// Driver entry points looked up while recording: on the GL thread, which has the context (a lookup may need a current one).
inline void* gldGetProcAddress(const char* name) {
    if (!gldefer::tl_rec) return SDL_GL_GetProcAddress(name);
    return gldefer::call("SDL_GL_GetProcAddress", [&] { return SDL_GL_GetProcAddress(name); });
}
#define SDL_GL_GetProcAddress(name) gldGetProcAddress(name)

// Calls through driver pointers (GLES3 entry points looked up at run time): queued with their scalar arguments.
#define GLD_CALLPTR(fn, ...) do { auto _f = (fn); if (::gldefer::tl_rec) ::gldefer::post([=] { _f(__VA_ARGS__); }); else _f(__VA_ARGS__); } while (0)

#define glActiveTexture gld_glActiveTexture
#define glAttachShader gld_glAttachShader
#define glBindAttribLocation gld_glBindAttribLocation
#define glBindBuffer gld_glBindBuffer
#define glBindFramebuffer gld_glBindFramebuffer
#define glBindRenderbuffer gld_glBindRenderbuffer
#define glBindTexture gld_glBindTexture
#define glBlendColor gld_glBlendColor
#define glBlendEquation gld_glBlendEquation
#define glBlendEquationSeparate gld_glBlendEquationSeparate
#define glBlendFunc gld_glBlendFunc
#define glBlendFuncSeparate gld_glBlendFuncSeparate
#define glBufferData gld_glBufferData
#define glBufferSubData gld_glBufferSubData
#define glCheckFramebufferStatus gld_glCheckFramebufferStatus
#define glClear gld_glClear
#define glClearColor gld_glClearColor
#define glClearDepthf gld_glClearDepthf
#define glClearStencil gld_glClearStencil
#define glColorMask gld_glColorMask
#define glCompileShader gld_glCompileShader
#define glCopyTexSubImage2D gld_glCopyTexSubImage2D
#define glCreateProgram gld_glCreateProgram
#define glCreateShader gld_glCreateShader
#define glCullFace gld_glCullFace
#define glDeleteBuffers gld_glDeleteBuffers
#define glDeleteFramebuffers gld_glDeleteFramebuffers
#define glDeleteRenderbuffers gld_glDeleteRenderbuffers
#define glDeleteTextures gld_glDeleteTextures
#define glDeleteProgram gld_glDeleteProgram
#define glDeleteShader gld_glDeleteShader
#define glDepthFunc gld_glDepthFunc
#define glDepthMask gld_glDepthMask
#define glDepthRangef gld_glDepthRangef
#define glDetachShader gld_glDetachShader
#define glDisable gld_glDisable
#define glEnable gld_glEnable
#define glDisableVertexAttribArray gld_glDisableVertexAttribArray
#define glEnableVertexAttribArray gld_glEnableVertexAttribArray
#define glVertexAttribPointer gld_glVertexAttribPointer
#define glDrawArrays gld_glDrawArrays
#define glDrawElements gld_glDrawElements
#define glFinish gld_glFinish
#define glFlush gld_glFlush
#define glFramebufferRenderbuffer gld_glFramebufferRenderbuffer
#define glFramebufferTexture2D gld_glFramebufferTexture2D
#define glFrontFace gld_glFrontFace
#define glGenBuffers gld_glGenBuffers
#define glGenFramebuffers gld_glGenFramebuffers
#define glGenRenderbuffers gld_glGenRenderbuffers
#define glGenTextures gld_glGenTextures
#define glGenerateMipmap gld_glGenerateMipmap
#define glGetError gld_glGetError
#define glGetIntegerv gld_glGetIntegerv
#define glGetProgramiv gld_glGetProgramiv
#define glGetShaderiv gld_glGetShaderiv
#define glGetProgramInfoLog gld_glGetProgramInfoLog
#define glGetShaderInfoLog gld_glGetShaderInfoLog
#define glGetShaderSource gld_glGetShaderSource
#define glGetString gld_glGetString
#define glGetUniformLocation gld_glGetUniformLocation
#define glIsEnabled gld_glIsEnabled
#define glLinkProgram gld_glLinkProgram
#define glPixelStorei gld_glPixelStorei
#define glPolygonOffset gld_glPolygonOffset
#define glReadPixels gld_glReadPixels
#define glRenderbufferStorage gld_glRenderbufferStorage
#define glScissor gld_glScissor
#define glShaderSource gld_glShaderSource
#define glStencilFuncSeparate gld_glStencilFuncSeparate
#define glStencilMask gld_glStencilMask
#define glStencilOpSeparate gld_glStencilOpSeparate
#define glTexImage2D gld_glTexImage2D
#define glTexParameteri gld_glTexParameteri
#define glTexSubImage2D gld_glTexSubImage2D
#define glUniform1f gld_glUniform1f
#define glUniform1i gld_glUniform1i
#define glUniform2f gld_glUniform2f
#define glUniform4f gld_glUniform4f
#define glUniform1iv gld_glUniform1iv
#define glUniform4fv gld_glUniform4fv
#define glUniform4iv gld_glUniform4iv
#define glUniformMatrix4fv gld_glUniformMatrix4fv
#define glUseProgram gld_glUseProgram
#define glVertexAttrib4f gld_glVertexAttrib4f
#define glViewport gld_glViewport
