// SPDX-License-Identifier: GPL-2.0-or-later
// The renderer as Yesterdesk sees it: its calls go to a thread of their own, so a
// second processor does the work of the driver while the program goes on. What
// a call reads is copied, or read before the call is over; what the program
// wants to read is waited for. With one processor each call is done at once.
#pragma once
#include "host_block_sum.h"
#include "host_work_queue.h"
#include "host_opengl_fixed.h"
#include "host_opengl_texture.h"
#include <atomic>
#include <chrono>
#include <map>
#include <unistd.h>
#include <unordered_map>
#include <vector>
namespace HostOpenGL
{
template <class Renderer> class Front final : public Gpu::Backend
{
    using Bytes = const unsigned char *;
    Renderer &inner;
    std::unique_ptr<WorkQueue> queue;
    template <class Task> void Post(Task task) { if (queue) queue->Post(std::move(task)); else task(); }
    template <class Task> void Do(Task task) { Post(std::move(task)); if (queue) queue->Wait(); }

    // The pictures on the card, chosen as Renderer::SelectColor does.
    struct Held
    {
        Gpu::Surface surface;
        bool invalid = true;
        unsigned long long used = 0;
    } held[Renderer::Pictures];
    unsigned long long clock = 0;
    bool active = false, attached = false;
    // Every target and depth buffer so far, and whether the card may have more of it than its bytes.
    std::unordered_map<Bytes, bool> drawn;
    bool *target_newer = nullptr, *depth_newer = nullptr;   // of this Begin
    void Touch()
    {
        *target_newer = true;
        if (depth_newer) *depth_newer = true;
        last_shown = nullptr;
    }
    // The textures the card has, by their bytes.
    std::unordered_map<Bytes, Gpu::Surface> textures;
    Gpu::Surface set[8];         // of the stages, and the batch they were set in
    unsigned set_in[8] = {};
    void Select(const Gpu::Surface &s)
    {
        Held *to = nullptr;
        for (auto &h : held)
        {
            const auto &o = h.surface;
            const bool same = o.bits == s.bits && o.owner == s.owner && o.handle == s.handle;
            if (same && o.width == s.width && o.height == s.height) to = &h;
            else if (o.bits == s.bits) h.invalid = true;
        }
        if (!to) to = std::min_element(std::begin(held), std::end(held), [](const Held &a, const Held &b) { return a.used < b.used; });
        to->surface = s;
        to->invalid = false;
        to->used = ++clock;
        target_newer = &drawn[s.bits];
        depth_newer = nullptr;
        Touch();
    }
    const Held *Holds(Bytes bits) const
    {
        for (const auto &h : held) if (bits && !h.invalid && h.surface.bits == bits) return &h;
        return nullptr;
    }

    // The vertex buffers of the program that stay as they are, on the card. A
    // program changes one without a word, so what a draw uses is looked
    // at first: a read, where a draw from memory is copied.
    struct Kept
    {
        unsigned card = 0;
        std::vector<unsigned char> bytes;   // as the card has them
        std::vector<unsigned> known;        // the batch each block was last looked at in, 0: the card has none
        std::vector<BlockSum> sums;
        unsigned draws = 0, changes = 0;
        unsigned long long used = 0;
    };
    static constexpr unsigned Block = 4096, MostKept = 48u << 20;
    std::unordered_map<Bytes, Kept> kept;
    size_t kept_bytes = 0;
    unsigned cards = 0;
    unsigned long long draw_began = 0;
    unsigned batch = 0;   // Begin to End lies within one call of the program, which writes nothing meanwhile
    void Drop(Kept &k)
    {
        if (!k.card) return;
        kept_bytes -= k.bytes.size();
        // The bytes go when the draws before this are done.
        Post([this, card = k.card, bytes = std::move(k.bytes)] { inner.DropBuffer(card); });
        k.card = 0;
        k.bytes = {};
        k.known = {};
        k.sums = {};
    }
    // The copy of a buffer a draw uses `size` bytes of from `from` on, if it is worth one.
    Kept *Keep(Bytes buffer, size_t buffer_bytes, Bytes from, size_t size)
    {
        if (!buffer || from < buffer || size_t(from - buffer) + size > buffer_bytes || buffer_bytes > MostKept / 4) return nullptr;
        Kept &k = kept[buffer];
        k.used = ++clock;
        // One that keeps changing goes along with its draws, and is looked at again later.
        if (++k.draws < 4) return nullptr;
        if (k.draws > 1000) k.draws = 4, k.changes = 0;
        if (k.changes * 4 > k.draws + 16) { Drop(k); return nullptr; }
        if (k.bytes.size() < buffer_bytes)
        {
            Drop(k);
            while (kept_bytes + buffer_bytes > MostKept)
            {
                Kept *oldest = nullptr;
                for (auto &[at, other] : kept) if (other.card && (!oldest || other.used < oldest->used)) oldest = &other;
                if (!oldest || oldest->used > draw_began) return nullptr;   // this draw reads it
                Drop(*oldest);
            }
            k.bytes.resize(buffer_bytes);
            k.known.assign((buffer_bytes + Block - 1) / Block, 0);
            k.sums.resize(k.known.size());
            kept_bytes += k.bytes.size();
            k.card = ++cards;
            Post([this, card = k.card, buffer_bytes] { inner.MakeBuffer(card, buffer_bytes); });
        }
        const size_t start = size_t(from - buffer);
        for (size_t block = start / Block; block * Block < start + size; ++block)
        {
            const size_t at = block * Block, length = std::min<size_t>(Block, buffer_bytes - at);
            const unsigned before = std::exchange(k.known[block], batch);
            if (before == batch) continue;
            const BlockSum sum(buffer + at, length);
            if (before && sum == k.sums[block]) continue;
            k.sums[block] = sum;
            k.changes += before != 0;
            memcpy(k.bytes.data() + at, buffer + at, length);
            Bytes data = k.bytes.data() + at;
            if (queue) data = static_cast<Bytes>(memcpy(queue->Room(length), data, length));
            Post([this, card = k.card, at, data, length] { inner.WriteBuffer(card, at, data, length); });
        }
        return &k;
    }

    // The state as the other thread has it, sent in the parts that changed.
    Gpu::State sent, theirs;
    std::map<unsigned long long, std::vector<unsigned>> tokens;
    Gpu::Shader Shader(const Gpu::Shader &s)
    {
        if (!s.tokens) return s;
        auto &own = tokens[s.key];   // the key is new for every shader
        if (own.empty()) own.assign(s.tokens, s.tokens + s.count);
        return {own.data(), s.count, s.key};
    }
    struct Part { size_t offset, size; Bytes data; };
    struct Parts { Part part[8]; unsigned count = 0; size_t bytes = 0; };
    void Compare(Parts &parts, const Gpu::State &state, size_t offset, size_t size)
    {
        auto *now = reinterpret_cast<Bytes>(&state) + offset;
        auto *last = reinterpret_cast<unsigned char *>(&sent) + offset;
        if (!memcmp(now, last, size)) return;
        memcpy(last, now, size);
        parts.part[parts.count++] = {offset, size, now};
        parts.bytes += size;
    }
    // One range of bytes a draw reads, and how far its copy lies from it.
    struct Range { Bytes from = nullptr; size_t size = 0; ptrdiff_t moved = 0; };
    bool stream_there = false;
    ptrdiff_t stream_moved = 0;

    // The screen another picture stands for (ShowAs).
    struct Stand
    {
        Bytes screen = nullptr, picture = nullptr;
        float gamma = 1;
        void (*read)(void *) = nullptr;
        void *context = nullptr;
    } stand;
    Bytes Shown(Bytes bits) const { return bits && bits == stand.screen ? stand.picture : bits; }
    // What the monitor shows, to leave a picture that is there already.
    Bytes last_shown = nullptr;
    float last_gamma = 1;
    int shown_width = 0, shown_height = 0;
    std::chrono::steady_clock::time_point last_shown_at;
    std::atomic<unsigned> newest{0};
    unsigned long long pictures[2] = {};   // where the program's last two end in the queue

    static size_t TextureBytes(const Gpu::Surface &s)
    {
        const bool blocks = (s.fourcc & 0xffffff) == 0x545844;
        const int rows = (blocks ? (s.height + 3) / 4 : s.height) * std::max(s.slices, 1);
        const size_t row = blocks ? size_t(s.pitch) : std::min(size_t(s.pitch), (size_t(s.width) * s.bit_count + 7) / 8);
        return rows > 0 && s.pitch > 0 && s.bits ? size_t(rows - 1) * s.pitch + row : 0;
    }

  public:
    explicit Front(Renderer &renderer) : inner(renderer)
    {
        const char *wanted = getenv("NEO98_GPU_THREAD");
        if (wanted ? *wanted != '0' : sysconf(_SC_NPROCESSORS_ONLN) > 1) queue = std::make_unique<WorkQueue>();
    }
    bool Open()
    {
        bool open = false;
        Do([&] { open = inner.Open(); });
        return open;
    }
    void Settle() { if (queue) queue->Wait(); }
    bool Attach(unsigned long parent)
    {
        Do([&] { attached = inner.Attach(parent); });
        return attached;
    }
    void Detach() { attached = false; last_shown = nullptr; Do([this] { inner.Detach(); }); }
    void Hide() { last_shown = nullptr; Do([this] { inner.Hide(); }); }
    float screen_gamma = 1;
    bool CanScanout(Bytes bits) const override
    {
        const Held *h = attached ? Holds(Shown(bits)) : nullptr;
        return h && ((h->surface.bit_count == 16 && h->surface.g_mask != 0xf0) || (h->surface.bit_count == 32 && h->surface.r_mask == 0xff0000));
    }
    bool ShowAs(Bytes screen, const Gpu::Surface *picture, float gamma, void (*read)(void *), void *context) override
    {
        if (picture) stand = {screen, picture->bits, gamma, read, context};
        if (picture && CanScanout(screen)) return true;
        if (stand.screen == screen) stand = {};
        return false;
    }
    void ReadScanout(Bytes bits)
    {
        if (bits && bits == stand.screen) { stand.read(stand.context); return; }
        CpuAccess(bits, false);
    }
    // The picture at `bits` over the whole window, or as large as its shape
    // allows; `whole`: at whole multiples of its size only; `again`: also when
    // it is there already. A program is looked at many times before it draws
    // the next picture, and each time would cost the card a whole screen.
    bool Present(Bytes bits, int w, int h, bool whole, bool again)
    {
        if (!CanScanout(bits) || w <= 0 || h <= 0) return false;
        Gather();
        const float gamma = screen_gamma * (bits == stand.screen ? stand.gamma : 1);
        bits = Shown(bits);
        const auto now = std::chrono::steady_clock::now();
        if (!again && bits == last_shown && gamma == last_gamma && w == shown_width && h == shown_height &&
            now - last_shown_at < std::chrono::seconds(1)) return true;
        last_shown = bits;
        last_gamma = gamma;
        last_shown_at = now;
        shown_width = w;
        shown_height = h;
        // The program does not wait for the monitor: a picture with a newer one behind it is left out.
        Post([this, bits, w, h, whole, gamma, number = ++newest] { if (number == newest) inner.Present(bits, w, h, whole, gamma); });
        if (queue) queue->Kick();
        return true;
    }
    // The program is two pictures ahead of the card, not more: what the mouse does shows soon.
    void Picture() override
    {
        if (!queue) return;
        queue->Wait(pictures[0]);
        pictures[0] = std::exchange(pictures[1], queue->Posted());
        queue->Kick();
    }
    bool Compiles(const unsigned *code, unsigned count, bool pixel, unsigned kind)
    {
        bool taken = false;
        Do([&] { taken = inner.Compiles(code, count, pixel, kind); });
        return taken;
    }

    const char *Name() const override { return inner.Name(); }
    unsigned Limit(Capability kind, unsigned value) const override { return inner.Limit(kind, value); }
    bool CompressedTextures() const override { return inner.CompressedTextures(); }
    bool SignedByteTextures() const override { return inner.SignedByteTextures(); }
    bool TransformAndLight() const override { return inner.TransformAndLight(); }
    bool DriverModel8() const override { return inner.DriverModel8(); }
    bool DriverModel9() const override { return inner.DriverModel9(); }
    bool PixelShaders() const override { return inner.PixelShaders(); }
    bool ReadsInputs(unsigned type) const override { return inner.ReadsInputs(type); }
    bool VertexShaders() const override { return inner.VertexShaders(); }
    bool Glide() const override { return inner.Glide(); }

    bool Begin(const Gpu::Surface &surface, const Gpu::Surface *z) override
    {
        if (active || !Texture::Drawable(surface, z)) return false;
        if (!queue && !inner.Begin(surface, z)) return false;
        Select(surface);
        if (z) *(depth_newer = &drawn[z->bits]) = true;
        stream_there = false;
        if (!++batch) { for (auto &[at, k] : kept) k.known.assign(k.known.size(), 0); batch = 1; }
        // The bytes it takes in stay until somebody asks to write them (Sync).
        if (queue) queue->Post([this, surface, depth = z ? *z : Gpu::Surface(), has = z != nullptr] { inner.Begin(surface, has ? &depth : nullptr); });
        return active = true;
    }
    void Clear(unsigned flags, unsigned color, float depth, unsigned stencil, const int *rects, unsigned count, const Gpu::State &state) override
    {
        if (!active) return;
        Gather();
        Touch();
        const int view[4] = {state.viewport_x, state.viewport_y, state.viewport_width, state.viewport_height};
        const size_t bytes = rects ? size_t(count) * 16 : 0;
        if (queue && bytes)
        {
            auto *room = queue->Room(bytes);
            if (!room) { Do([&] { inner.Clear(flags, color, depth, stencil, rects, count, state); }); return; }
            rects = static_cast<const int *>(memcpy(room, rects, bytes));
        }
        Post([=, this] {
            theirs.viewport_x = view[0], theirs.viewport_y = view[1], theirs.viewport_width = view[2], theirs.viewport_height = view[3];
            inner.Clear(flags, color, depth, stencil, rects, count, theirs);
        });
        // `theirs` has another viewport than `sent` says.
        sent.viewport_x = view[0], sent.viewport_y = view[1], sent.viewport_width = view[2], sent.viewport_height = view[3];
    }
    void SetTexture(unsigned stage, const Gpu::Surface *s) override
    {
        if (stage >= 8) return;
        // The same one again within a batch, as before nearly every draw: no picture in it can have changed.
        const bool again = std::exchange(set_in[stage], batch) == batch;
        if (!s && again && !set[stage].bits) return;
        if (s && again && s->bits == set[stage].bits && textures.count(s->bits) && !memcmp(&set[stage], s, sizeof *s)) return;
        Gather();
        set[stage] = s ? *s : Gpu::Surface();
        if (!queue) { inner.SetTexture(stage, s); if (s) textures[s->bits] = *s; return; }
        if (!s) { queue->Post([this, stage] { inner.SetTexture(stage, nullptr); }); return; }
        const unsigned faces = s->faces ? 6 : 1, levels = std::min(s->level_count, Gpu::Surface::MaxLevels);
        auto &o = textures[s->bits];
        const auto on_card = drawn.find(s->bits);
        const bool known = o.bits && o.owner == s->owner && o.handle == s->handle && o.generation == s->generation && o.width == s->width &&
                           o.height == s->height && o.slices == s->slices && o.level_count == s->level_count && bool(o.faces) == bool(s->faces) &&
                           o.color_key == s->color_key && o.key_low == s->key_low && o.key_high == s->key_high;
        // A picture that was only drawn is copied on the card.
        const bool there = known || (!levels && faces == 1 && on_card != drawn.end() && on_card->second);
        if (!known) o = *s;
        // The texels go along if they are few, and are waited for otherwise.
        size_t texels = 0;
        const auto each = [&](auto &&use) {
            for (unsigned f = 0; f < faces; ++f)
                for (unsigned l = 0; l <= std::min((s->faces ? s->faces[f] : *s).level_count, levels); ++l)
                {
                    Gpu::Surface image = s->faces ? s->faces[f] : *s;
                    if (l) { const auto &v = image.levels[l - 1]; image.bits = v.bits; image.width = v.width; image.height = v.height; image.pitch = v.pitch; image.slices = v.slices; }
                    use(image);
                }
        };
        unsigned images = 0;
        if (!there) each([&](const Gpu::Surface &image) { texels += (TextureBytes(image) + 15) & ~size_t(15); ++images; });
        const size_t surfaces = s->faces ? sizeof(Gpu::Surface) * 6 : 0, list = images * sizeof(typename Renderer::Moved),
                     palette = !there && s->palette ? 1024 : 0;
        const bool along = !there && texels <= WorkQueue::Most / 2;
        auto *room = queue->Room(surfaces + (along ? list + palette + texels : 0));
        Gpu::Surface copy = *s;
        if (s->faces) copy.faces = static_cast<Gpu::Surface *>(memcpy(room, s->faces, surfaces)), room += surfaces;
        const auto *moved = reinterpret_cast<typename Renderer::Moved *>(room);
        if (along)
        {
            auto *entry = reinterpret_cast<typename Renderer::Moved *>(room);
            room += list;
            if (palette) copy.palette = static_cast<unsigned *>(memcpy(room, s->palette, palette)), room += palette;
            each([&](const Gpu::Surface &image) {
                const size_t bytes = TextureBytes(image);
                if (bytes) memcpy(room, image.bits, bytes);
                *entry++ = {image.bits, room};
                room += (bytes + 15) & ~size_t(15);
            });
        }
        queue->Post([this, stage, copy, there, moved, count = along ? images : 0] {
            inner.SetTexture(stage, &copy);
            if (!there) inner.Prepare(stage, moved, count);
        });
        if (!there && !along) queue->Wait();
    }
    void Draw(const Gpu::Draw &given, const Gpu::State &state) override
    {
        const bool programmed = state.vertex_shader.tokens != nullptr;
        const auto layout = Gpu::VertexLayout::Of(given.fvf);
        if (!active || !given.vertices ||
            (programmed ? !given.shader_inputs || given.stride < 16 || given.stride > 256 || given.stride % 16
                        : given.stride < layout.stride)) return;
        const unsigned count = Fixed::VertexCount(given);
        if (!count || count > 1000000 || given.primitive < Gpu::PointList || given.primitive > Gpu::TriangleFan) return;
        Touch();
        Gpu::Draw draw = given;
        // What it reads: the vertices from the lowest to the highest.
        unsigned low = draw.first_vertex, last = draw.first_vertex + count - 1;
        if (draw.indices)
        {
            if (draw.lowest_index > draw.highest_index)
            {
                draw.lowest_index = ~0u, draw.highest_index = 0;
                for (unsigned i = 0; i < count; ++i)
                    draw.lowest_index = std::min<unsigned>(draw.lowest_index, draw.indices[i]), draw.highest_index = std::max<unsigned>(draw.highest_index, draw.indices[i]);
            }
            if (uint64_t(draw.highest_index) + draw.base_vertex >= draw.vertex_count) return;
            low = draw.lowest_index + draw.base_vertex, last = draw.highest_index + draw.base_vertex;
        }
        // The state first: a draw with the same one as the draw before may join it.
        Parts parts;
        const auto part = [&](size_t from, size_t to) { Compare(parts, state, from, to - from); };
        part(0, offsetof(Gpu::State, stage));
        part(offsetof(Gpu::State, stage), offsetof(Gpu::State, viewport_x));
        part(offsetof(Gpu::State, viewport_x), offsetof(Gpu::State, world));
        // Matrices, lights, material and clip planes, for those who look at them.
        if (!programmed || state.render[152]) part(offsetof(Gpu::State, world), offsetof(Gpu::State, pixel_shader));
        if (state.pixel_shader.tokens) part(offsetof(Gpu::State, ps_constants), offsetof(Gpu::State, vertex_shader));
        if (programmed) part(offsetof(Gpu::State, vs_constants), offsetof(Gpu::State, vs_integers));
        if (programmed || state.pixel_shader.tokens) part(offsetof(Gpu::State, vs_integers), sizeof(Gpu::State));
        const auto other = [](const Gpu::Shader &a, const Gpu::Shader &b) { return !a.tokens != !b.tokens || a.key != b.key; };
        if (parts.count || other(sent.pixel_shader, state.pixel_shader) || other(sent.vertex_shader, state.vertex_shader))
        {
            Gather();
            sent.pixel_shader = state.pixel_shader;
            sent.vertex_shader = state.vertex_shader;
            Tell(parts, state);
        }
        if (Join(draw, low, last)) return;
        Gather();
        const bool keeps = !programmed && inner.CardVertices(draw, state);
        if (!Stays(draw)) { Issue(draw, low, last, programmed, keeps); return; }
        gathered.draw = draw;
        gathered.indices.assign(draw.indices, draw.indices + draw.index_count);
        if (draw.inputs)
        {
            std::copy(draw.inputs, draw.inputs + draw.input_count, gathered.inputs);
            gathered.draw.inputs = gathered.inputs;
        }
        gathered.low = low, gathered.last = last, gathered.programmed = programmed, gathered.keeps = keeps;
        gathered.there = true;
    }
    // Draws of one state that follow each other, as one: the driver takes as
    // long for two triangles as for a thousand.
    struct
    {
        bool there = false, programmed = false, keeps = false;
        unsigned low = 0, last = 0;
        Gpu::Draw draw;
        Gpu::Input inputs[32];
        std::vector<unsigned short> indices;
    } gathered;
    // Whether its vertices are still there when the next draw comes.
    static bool Stays(const Gpu::Draw &d)
    {
        if (d.primitive != Gpu::TriangleList || !d.indices || d.index_count % 3 || d.index_count > 3000 || d.input_count > 32) return false;
        if (!d.inputs) return d.buffer || d.stream;
        return std::all_of(d.inputs, d.inputs + d.input_count, [](const Gpu::Input &i) { return i.buffer != nullptr; });
    }
    bool Join(const Gpu::Draw &d, unsigned low, unsigned last)
    {
        auto &g = gathered;
        if (!g.there || !Stays(d) || d.fvf != g.draw.fvf || d.stride != g.draw.stride || d.buffer != g.draw.buffer || d.stream != g.draw.stream ||
            d.stream_bytes != g.draw.stream_bytes || d.shader_inputs != g.draw.shader_inputs || !d.inputs != !g.draw.inputs || d.input_count != g.draw.input_count) return false;
        // How many vertices later the new one starts.
        ptrdiff_t bytes = d.vertices - g.draw.vertices, stride = d.stride;
        if (d.inputs && d.input_count) bytes = d.inputs[0].data - g.inputs[0].data, stride = d.inputs[0].stride;
        if (stride <= 0 || bytes % stride) return false;
        const ptrdiff_t later = bytes / stride;
        for (unsigned i = 0; d.inputs && i < d.input_count; ++i)
        {
            const auto &a = d.inputs[i], &b = g.inputs[i];
            if (a.reg != b.reg || a.type != b.type || a.stride != b.stride || a.bytes != b.bytes || a.buffer != b.buffer || a.buffer_bytes != b.buffer_bytes ||
                a.data - b.data != later * ptrdiff_t(a.stride)) return false;
        }
        const ptrdiff_t more = later + ptrdiff_t(d.base_vertex) - ptrdiff_t(g.draw.base_vertex);
        const ptrdiff_t from = ptrdiff_t(low) + later, to = ptrdiff_t(last) + later;
        if (ptrdiff_t(d.lowest_index) + more < 0 || ptrdiff_t(d.highest_index) + more > 0xffff || g.indices.size() + d.index_count > 30000) return false;
        // Not what lies between two far parts of a buffer.
        const ptrdiff_t start = std::min<ptrdiff_t>(from, g.low), end = std::max<ptrdiff_t>(to, g.last);
        if (!d.stream && end - start > ptrdiff_t(g.last - g.low) + (to - from) + 64) return false;
        for (unsigned i = 0; i < d.index_count; ++i) g.indices.push_back(static_cast<unsigned short>(d.indices[i] + more));
        g.low = unsigned(start), g.last = unsigned(end);
        g.draw.lowest_index = std::min(g.draw.lowest_index, unsigned(d.lowest_index + more));
        g.draw.highest_index = std::max(g.draw.highest_index, unsigned(d.highest_index + more));
        g.draw.vertex_count = std::max(g.draw.vertex_count, unsigned(end) + 1);
        g.draw.primitive_count += d.primitive_count;
        return true;
    }
    // Everything else that reaches the card comes after the draws before it.
    void Gather()
    {
        if (!std::exchange(gathered.there, false)) return;
        gathered.draw.indices = gathered.indices.data();
        gathered.draw.index_count = unsigned(gathered.indices.size());
        Issue(gathered.draw, gathered.low, gathered.last, gathered.programmed, gathered.keeps);
    }
    void Tell(Parts &parts, const Gpu::State &state)
    {
        if (queue)
        {
            auto *room = queue->Room(parts.bytes + parts.count * 16);
            for (unsigned i = 0; i < parts.count; ++i)
            {
                auto &p = parts.part[i];
                p.data = static_cast<Bytes>(memcpy(room, p.data, p.size));
                room += (p.size + 15) & ~size_t(15);
            }
        }
        Post([this, parts, pixel = Shader(state.pixel_shader), vertex = Shader(state.vertex_shader)] {
            for (unsigned i = 0; i < parts.count; ++i) memcpy(reinterpret_cast<unsigned char *>(&theirs) + parts.part[i].offset, parts.part[i].data, parts.part[i].size);
            theirs.pixel_shader = pixel;
            theirs.vertex_shader = vertex;
        });
    }
    void Issue(Gpu::Draw draw, unsigned low, unsigned last, bool programmed, bool keeps)
    {
        const auto layout = Gpu::VertexLayout::Of(draw.fvf);
        draw_began = clock;
        if (kept.size() > 4096) { for (auto &[at, k] : kept) Drop(k); kept.clear(); }
        Range ranges[33];
        unsigned range_count = 0;
        size_t bytes = 0;
        const auto copy = [&](Bytes from, size_t size) {
            ranges[range_count] = {from, size, 0};
            bytes += (size + 15) & ~size_t(15);
            return range_count++;
        };
        Gpu::Input inputs[32];
        int range_of[32], vertices_range = -1;
        const unsigned input_count = draw.inputs ? std::min(draw.input_count, 32u) : 0;
        const bool streamed = queue && draw.stream && draw.stream_bytes <= WorkQueue::Most;
        if (programmed && draw.inputs)
        {
            for (unsigned i = 0; i < input_count; ++i)
            {
                auto &in = inputs[i] = draw.inputs[i];
                range_of[i] = -1;
                // The registers of one buffer are looked at once.
                Bytes start = in.data, end = in.data + in.bytes;
                int seen = -1;
                for (unsigned j = 0; in.buffer && j < input_count; ++j)
                {
                    const auto &other = draw.inputs[j];
                    if (other.buffer != in.buffer || other.stride != in.stride) continue;
                    if (j < i && seen < 0) seen = int(j);
                    start = std::min(start, other.data);
                    end = std::max(end, other.data + other.bytes);
                }
                if (seen >= 0)
                {
                    range_of[i] = range_of[seen];
                    if ((in.card = inputs[seen].card)) in.data = inputs[seen].buffer + (in.data - in.buffer), in.buffer = inputs[seen].buffer;
                    continue;
                }
                start += size_t(low) * in.stride;
                const size_t size = size_t(last - low) * in.stride + (end - (start - size_t(low) * in.stride));
                if (const Kept *k = Keep(in.buffer, in.buffer_bytes, start, size))
                    in.card = k->card, in.data = k->bytes.data() + (in.data - in.buffer), in.buffer = k->bytes.data();
                else range_of[i] = int(copy(start, size));
            }
            draw.inputs = inputs;
            draw.input_count = input_count;
        }
        else if (!streamed)
        {
            const Bytes start = draw.vertices + size_t(low) * draw.stride;
            const size_t size = size_t(last - low) * draw.stride + (programmed ? draw.stride : layout.stride);
            const Kept *k = draw.buffer && keeps ? Keep(draw.buffer, draw.buffer_bytes, start, size) : nullptr;
            // The card's copy as memory too, for a draw the card turns down.
            if (k) draw.card = k->card, draw.vertices = k->bytes.data() + (draw.vertices - draw.buffer), draw.buffer = k->bytes.data();
            else vertices_range = int(copy(start, size));
        }
        if (!queue) { inner.Draw(draw, theirs); return; }
        if (streamed && !stream_there)
        {
            stream_there = true;
            auto *room = static_cast<Bytes>(memcpy(queue->Room(draw.stream_bytes), draw.stream, draw.stream_bytes));
            queue->Post([this, room, size = draw.stream_bytes] { stream.assign(room, room + size); });
        }
        const size_t index_bytes = draw.indices ? (size_t(draw.index_count) * 2 + 15) & ~size_t(15) : 0, input_bytes = (input_count * sizeof(Gpu::Input) + 15) & ~size_t(15);
        unsigned char *room = queue->Room(bytes + index_bytes + input_bytes);
        if (!room)   // too much to carry
        {
            Do([&] { inner.Draw(draw, theirs); });
            return;
        }
        for (unsigned i = 0; i < range_count; ++i)
        {
            auto &r = ranges[i];
            memcpy(room, r.from, r.size);
            r.moved = room - r.from;
            room += (r.size + 15) & ~size_t(15);
        }
        if (draw.indices)
        {
            draw.indices = static_cast<const unsigned short *>(memcpy(room, draw.indices, size_t(draw.index_count) * 2));
            room += index_bytes;
        }
        if (vertices_range >= 0) draw.vertices += ranges[vertices_range].moved;
        for (unsigned i = 0; i < input_count; ++i) if (range_of[i] >= 0) inputs[i].data += ranges[range_of[i]].moved;
        if (input_count) draw.inputs = static_cast<Gpu::Input *>(memcpy(room, inputs, input_count * sizeof(Gpu::Input)));
        queue->Post([this, draw, streamed]() mutable {
            if (streamed) draw.vertices = stream.data() + (draw.vertices - draw.stream), draw.stream = stream.data();
            inner.Draw(draw, theirs);
        });
    }
    std::vector<unsigned char> stream;   // the other thread's
    void DrawGlide(unsigned primitive, const Gpu::GlideVertex *vertices, unsigned count, const Gpu::GlideState &state) override
    {
        if (!active || !vertices || !count || count > 1000000) return;
        Gather();
        Touch();
        if (queue)
        {
            auto *room = queue->Room(count * sizeof *vertices);
            if (!room) { Do([&] { inner.DrawGlide(primitive, vertices, count, state); }); return; }
            vertices = static_cast<const Gpu::GlideVertex *>(memcpy(room, vertices, count * sizeof *vertices));
        }
        Post([this, primitive, vertices, count, state] { inner.DrawGlide(primitive, vertices, count, state); });
    }
    void End() override { Gather(); active = false; Post([this] { inner.End(); }); }
    void Flush() override { Gather(); Post([this] { inner.Flush(); }); if (queue) queue->Kick(); }
    void Sync(const Gpu::Surface &surface, bool will_write) override
    {
        Gather();
        if (!surface.bits) return;
        const auto found = drawn.find(surface.bits);
        const bool newer = found != drawn.end() && found->second, taken = will_write && textures.erase(surface.bits);
        if (!newer && !taken && !(will_write && found != drawn.end())) return;
        if (will_write) for (auto &h : held) if (h.surface.bits == surface.bits) h.invalid = true;
        const auto sync = [this, surface, will_write] { inner.Sync(surface, will_write); };
        if (!newer) { Post(sync); return; }
        Do(sync);
        found->second = false;
    }
    void CpuAccess(Bytes bits, bool write) override
    {
        Gpu::Surface surface;
        surface.bits = const_cast<unsigned char *>(bits);
        Sync(surface, write);
    }
    bool CopyColor(const Gpu::Surface &from, const Gpu::Surface &to) override
    {
        Gather();
        const Held *source = Holds(from.bits);
        if (from.bits == to.bits || !source || source->surface.width != to.width || source->surface.height != to.height ||
            source->surface.bit_count != 32 || to.bit_count != 32) return false;
        if (!queue && !inner.CopyColor(from, to)) return false;
        Select(to);
        if (queue) queue->Post([this, from, to] { inner.CopyColor(from, to); });
        return true;
    }
    bool FullColor(Bytes bits, int w, int h, int pitch, const unsigned *&full, const unsigned short *&written) const override
    {
        if (queue) queue->Wait();
        return inner.FullColor(bits, w, h, pitch, full, written);
    }
    void SyncDepth(const Gpu::Surface &s) override
    {
        Gather();
        const auto found = drawn.find(s.bits);
        if (found == drawn.end()) return;
        Do([this, &s] { inner.SyncDepth(s); });
        found->second = false;
    }
    void FillDepth(const Gpu::Surface &s, const int *rect, float value) override
    {
        SyncDepth(s);
        Texture::FillDepth(s, rect, value);
    }
    template <class Gone> void Lose(Gone &&gone)
    {
        active = false;
        for (auto &h : held) if (gone(h.surface)) h = {};
        for (auto i = textures.begin(); i != textures.end();) if (gone(i->second)) i = textures.erase(i); else ++i;
    }
    // Their memory may go after this: what is still to be read of it comes first.
    void Forget(unsigned owner, unsigned handle) override
    {
        Gather();
        Lose([&](const Gpu::Surface &s) { return s.owner == owner && s.handle == handle; });
        Do([this, owner, handle] { inner.Forget(owner, handle); });
    }
    void Release(Bytes bits, unsigned long bytes) override
    {
        Gather();
        const auto inside = [&](Bytes p) { return uintptr_t(p) >= uintptr_t(bits) && uintptr_t(p) - uintptr_t(bits) < bytes; };
        if (inside(stand.picture)) stand = {};
        Lose([&](const Gpu::Surface &s) { return inside(s.bits); });
        for (auto i = drawn.begin(); i != drawn.end();) if (inside(i->first)) i = drawn.erase(i); else ++i;
        Do([this, bits, bytes] { inner.Release(bits, bytes); });
    }
};
}
