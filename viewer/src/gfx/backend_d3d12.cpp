// v23.1: backend Direct3D 12 da frente grafica (so Windows).
// - d3d12.dll, dxgi.dll e d3dcompiler_47.dll abertas na hora (vem com o Windows 10/11): sem biblioteca extra para ligar; se faltar
//   algo o jogo volta para o OpenGL;
// - shaders HLSL (shaders_hlsl.h) compilados pelo D3DCompile na abertura (vs_5_0 / ps_5_0);
// - assinatura raiz SO com tabelas (sem CBV direto nem amostrador fixo: cabe no vkd3d com lavapipe, que tem no maximo 8 conjuntos do
//   Vulkan e ja gasta 7 com os heaps): tabela 0 = b0 (uniformes do desenho), b1 (do quadro), t0/t1 (texturas das unidades), t2 (mapa de
//   sombra) - 5 descritores escritos por desenho num anel da vaga no heap visivel; tabela 1 = s0/s1 (amostradores) + s2 (comparacao),
//   uma por trio diferente. Os descritores das texturas e amostradores ficam em heaps so da CPU (origem das copias);
// - o jogo desenha numa imagem PROPRIA (cor + profundidade, MSAA opcional); present() resolve e copia para o buffer da swapchain
//   (modelo FLIP_DISCARD); 3 vagas de execucao, cada uma com um buffer de subida (vertices, indices, uniformes, texturas);
// - o deslocamento de profundidade (glPolygonOffset) e fixo no objeto de pipeline no D3D12: entra na chave do cache.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX   // v23.3: sem isso o windows.h do MSVC define as macros min/max e quebra std::min/std::max (erro C2589)
#endif
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "gfx.h"
#include "shaders_hlsl.h"

namespace gfx {
namespace {

typedef HRESULT(WINAPI* PFN_CreateDXGIFactory1)(REFIID, void**);
typedef HRESULT(WINAPI* PFN_D3DCompile_)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);

template <class T> void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }
std::string hr_text(HRESULT h) { char b[32]; std::snprintf(b, sizeof b, "0x%08lX", static_cast<unsigned long>(h)); return b; }

D3D12_BLEND dx_blend(int f) {
    static const D3D12_BLEND t[] = {D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_SRC_ALPHA,
                                    D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_DEST_COLOR, D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_DEST_ALPHA, D3D12_BLEND_INV_DEST_ALPHA};
    return f >= 0 && f < 10 ? t[f] : D3D12_BLEND_ONE;
}
D3D12_BLEND dx_blend_alpha(int f) {           // no canal alfa os fatores "_COLOR" nao valem: o equivalente de alfa
    switch (f) {
        case BF_SRC_COLOR: return D3D12_BLEND_SRC_ALPHA;
        case BF_ONE_MINUS_SRC_COLOR: return D3D12_BLEND_INV_SRC_ALPHA;
        case BF_DST_COLOR: return D3D12_BLEND_DEST_ALPHA;
        case BF_ONE_MINUS_DST_COLOR: return D3D12_BLEND_INV_DEST_ALPHA;
        default: return dx_blend(f);
    }
}
D3D12_COMPARISON_FUNC dx_cmp(int f) {
    static const D3D12_COMPARISON_FUNC t[] = {D3D12_COMPARISON_FUNC_LESS, D3D12_COMPARISON_FUNC_LESS_EQUAL, D3D12_COMPARISON_FUNC_EQUAL,
                                              D3D12_COMPARISON_FUNC_GREATER, D3D12_COMPARISON_FUNC_ALWAYS, D3D12_COMPARISON_FUNC_GREATER_EQUAL,
                                              D3D12_COMPARISON_FUNC_NEVER, D3D12_COMPARISON_FUNC_NOT_EQUAL};
    return f >= 0 && f < 8 ? t[f] : D3D12_COMPARISON_FUNC_LESS;
}

struct TexDX {
    ID3D12Resource* res = nullptr;
    int w = 0, h = 0, levels = 1, max_level = -1;
    int format = 0;                                 // v23.3: TexFormat
    UINT srv = 0;                                   // posicao no heap de SRV
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COPY_DEST;
    bool has_data = false;
    std::uint64_t sampler_key = ~0ull;
    UINT sampler = 0;                               // posicao no heap de amostradores
};

struct SlotDX {
    ID3D12CommandAllocator* alloc = nullptr;
    UINT64 fence_value = 0;
    ID3D12Resource* up = nullptr;
    std::size_t up_size = 0;
    std::uint8_t* map = nullptr;
};
constexpr int kSlots = 3;
constexpr UINT kSrvCap = 16384, kSamplerCap = 2048, kBackBuffers = 3;
constexpr UINT kBlits = 8;                     // v24.1: tabelas da ampliacao da cena (RenderScale), em rodizio
constexpr UINT kRing = 5 * 16384;              // descritores por vaga no heap visivel (5 por desenho)

class D3D12Backend : public Backend {
public:
    ~D3D12Backend() override { shutdown(); }

    bool init(const InitParams& p, std::string& err) override {
        P_ = p; scale_ = std::clamp(p.render_scale, 0.4f, 1.f);
        w_ = std::max(1, p.width); h_ = std::max(1, p.height);
        vsync_ = p.vsync;
        if (!load(err)) return false;
        if (!create_device(err)) return false;
        if (!create_common(err)) return false;
        if (!compile_shaders(err)) return false;
        if (!create_swapchain(err)) return false;
        if (!create_targets(err)) return false;
        if (!ensure_shadow(16, err)) return false;
        ok_ = true;
        return true;
    }
    void shutdown() override {
        if (!dev_) { unload(); return; }
        wait_idle();
        collect(~0ull);
        for (auto& kv : statics_) rel(kv.second);
        statics_.clear();
        for (auto& kv : psos_) rel(kv.second);
        psos_.clear(); rel(blit_pso_);
        destroy_targets();
        rel(shadow_);
        rel(white_.res);
        for (UINT i = 0; i < kBackBuffers; ++i) rel(back_[i]);
        rel(swap_);
        for (SlotDX& s : slots_) { if (s.up) s.up->Unmap(0, nullptr); rel(s.up); rel(s.alloc); }
        rel(list_);
        rel(one_alloc_); rel(one_list_);
        rel(fence_);
        if (fence_event_) CloseHandle(fence_event_);
        fence_event_ = nullptr;
        for (ID3DBlob*& b : blobs_) rel(b);
        rel(root_);
        rel(rtv_heap_); rel(dsv_heap_); rel(srv_heap_); rel(smp_heap_); rel(store_heap_); rel(smp_store_);
        rel(queue_);
        rel(dev_);
        rel(factory_);
        rel(adapter_);
        unload();
        ok_ = false;
    }
    void resize(int w, int h) override {
        if (w <= 0 || h <= 0) return;
        if (w != w_ || h != h_) { w_ = w; h_ = h; need_resize_ = true; }
    }
    void create_texture(Texture& t) override {
        TexDX* x = new TexDX;
        t.backend_data = x;
        x->w = std::max(1, t.w); x->h = std::max(1, t.h); x->levels = std::max(1, t.levels);
        // v23.3: BC1/BC3 (o jogo so manda BC com largura e altura multiplas de 4, que o D3D12 exige no nivel 0); sem ASTC no D3D12
        x->format = t.format == TF_BC1 || t.format == TF_BC3 ? t.format : TF_RGBA8;
        const DXGI_FORMAT df = dxgi(x->format);
        D3D12_RESOURCE_DESC d = tex_desc(static_cast<UINT>(x->w), static_cast<UINT>(x->h), static_cast<UINT16>(x->levels), df, 1,
                                         D3D12_RESOURCE_FLAG_NONE);
        D3D12_HEAP_PROPERTIES hp = heap(D3D12_HEAP_TYPE_DEFAULT);
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&x->res)))) {
            x->res = nullptr;
            return;
        }
        x->srv = alloc_srv();
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = df; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = static_cast<UINT>(x->levels);
        dev_->CreateShaderResourceView(x->res, &sv, store_cpu(x->srv));
        t.params_dirty = true;
    }
    void destroy_texture(Texture& t) override {
        TexDX* x = static_cast<TexDX*>(t.backend_data);
        t.backend_data = nullptr;
        if (!x) return;
        ID3D12Resource* r = x->res;
        const UINT slot = x->srv;
        delete x;
        later([this, r, slot]() mutable { rel(r); if (slot) free_srv_.push_back(slot); });
    }
    std::uint64_t create_static(const void* data, std::size_t bytes, bool) override {
        if (!ok_ || !bytes) return 0;
        ID3D12Resource* b = buffer(bytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST);
        ID3D12Resource* up = buffer(bytes, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
        if (!b || !up) { rel(b); rel(up); return 0; }
        void* m = nullptr;
        D3D12_RANGE none{0, 0};
        up->Map(0, &none, &m);
        std::memcpy(m, data, bytes);
        up->Unmap(0, nullptr);
        one_shot([&](ID3D12GraphicsCommandList* c) {
            c->CopyBufferRegion(b, 0, up, 0, bytes);
            transition(c, b, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);
        });
        rel(up);
        const std::uint64_t h = ++next_static_;
        statics_[h] = b;
        return h;
    }
    void destroy_static(std::uint64_t h) override {
        auto it = statics_.find(h);
        if (it == statics_.end()) return;
        ID3D12Resource* b = it->second;
        statics_.erase(it);
        later([b]() mutable { rel(b); });
    }

    void execute(Frame& f, std::vector<Texture*>& texs) override {
        if (!ok_) return;
        if (need_resize_ && !do_resize()) return;
        const UINT slot_index = static_cast<UINT>(slot_);
        SlotDX& s = slots_[slot_];
        slot_ = (slot_ + 1) % kSlots;
        wait_value(s.fence_value);
        UINT ring_used = 0;                                     // o anel da vaga e reusado (a placa ja terminou com ele)
        std::unordered_map<std::uint32_t, Texture*> by;
        by.reserve(texs.size() * 2);
        for (Texture* t : texs) by[t->id] = t;

        // ---- buffer de subida da vaga: vertices | indices | uniformes (256) | quadro | texturas (512, linhas de 256)
        auto al = [](std::size_t v, std::size_t a) { return (v + a - 1) / a * a; };
        const std::size_t vb = al(std::max<std::size_t>(64, f.verts.size() * sizeof(Vtx)), 256);
        const std::size_t ib = al(std::max<std::size_t>(64, f.indices.size() * 4), 256);
        const std::size_t cb = al(std::max<std::size_t>(1, f.draws.size()) * kCbStride, 256);
        const std::size_t fb = al(sizeof(FrameUniforms), 256);
        std::size_t tb = 0;
        for (const TexUpload& u : f.uploads) {
            if (u.format == TF_RGBA8) tb += al(al(static_cast<std::size_t>(u.w) * 4, 256) * static_cast<std::size_t>(u.h), 512) + 512;
            else tb += al(al(static_cast<std::size_t>((u.w + 3) / 4) * (u.format == TF_BC1 ? 8u : 16u), 256) * static_cast<std::size_t>((u.h + 3) / 4), 512) + 512;
        }
        const std::size_t kb = f.skins.size() * kSkinStride;
        const std::size_t total = vb + ib + cb + fb + kb + tb + 512;
        if (!grow(s, total)) { log_once("D3D12: sem memoria para o buffer de subida"); return; }
        std::uint8_t* m = s.map;
        const D3D12_GPU_VIRTUAL_ADDRESS va = s.up->GetGPUVirtualAddress();
        const std::size_t o_v = 0, o_i = vb, o_c = vb + ib, o_f = o_c + cb;
        const std::size_t o_k = o_f + fb;                       // ossos (v24.1), alinhado a 256
        std::size_t o_t = al(o_k + kb, 512);
        skin_va_ = va + o_k;
        for (std::size_t i = 0; i < f.skins.size(); ++i) std::memcpy(m + o_k + i * kSkinStride, &f.skins[i], sizeof(SkinBlock));
        if (!f.verts.empty()) std::memcpy(m + o_v, f.verts.data(), f.verts.size() * sizeof(Vtx));
        if (!f.indices.empty()) std::memcpy(m + o_i, f.indices.data(), f.indices.size() * 4);
        for (std::size_t i = 0; i < f.draws.size(); ++i) std::memcpy(m + o_c + i * kCbStride, &f.draws[i], sizeof(DrawUniforms));
        std::memcpy(m + o_f, &f.light, sizeof(FrameUniforms));

        s.alloc->Reset();
        list_->Reset(s.alloc, nullptr);
        ID3D12GraphicsCommandList* c = list_;
        ID3D12DescriptorHeap* heaps[2] = {srv_heap_, smp_heap_};
        c->SetDescriptorHeaps(2, heaps);

        // ---- texturas
        std::vector<TexDX*> touched;
        for (const TexUpload& u : f.uploads) {
            auto it = by.find(u.tex);
            if (it == by.end() || !it->second->backend_data) continue;
            Texture& t = *it->second;
            TexDX& x = *static_cast<TexDX*>(t.backend_data);
            if (!x.res || u.level >= x.levels) continue;
            const int lw = std::max(1, x.w >> u.level), lh = std::max(1, x.h >> u.level);
            if (u.format != x.format || u.x < 0 || u.y < 0 || u.x + u.w > lw || u.y + u.h > lh || u.rgba.size() < tex_format_bytes(u.format, u.w, u.h)) continue;
            // v23.3: comprimida = linhas de BLOCOS (4 pixels de altura); a pegada e alinhada em 4 pixels, como o D3D12 pede
            const bool cmp = u.format != TF_RGBA8;
            const std::size_t row_bytes = cmp ? static_cast<std::size_t>((u.w + 3) / 4) * (u.format == TF_BC1 ? 8u : 16u) : static_cast<std::size_t>(u.w) * 4;
            const int rows = cmp ? (u.h + 3) / 4 : u.h;
            const std::size_t pitch = al(row_bytes, 256);
            for (int r = 0; r < rows; ++r)
                std::memcpy(m + o_t + static_cast<std::size_t>(r) * pitch, u.rgba.data() + static_cast<std::size_t>(r) * row_bytes, row_bytes);
            if (x.state != D3D12_RESOURCE_STATE_COPY_DEST) { transition(c, x.res, x.state, D3D12_RESOURCE_STATE_COPY_DEST); x.state = D3D12_RESOURCE_STATE_COPY_DEST; }
            if (std::find(touched.begin(), touched.end(), &x) == touched.end()) touched.push_back(&x);
            D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
            dst.pResource = x.res; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = static_cast<UINT>(u.level);
            src.pResource = s.up; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            src.PlacedFootprint.Offset = o_t;
            const UINT fw = cmp ? static_cast<UINT>((u.w + 3) / 4 * 4) : static_cast<UINT>(u.w), fh = cmp ? static_cast<UINT>((u.h + 3) / 4 * 4) : static_cast<UINT>(u.h);
            src.PlacedFootprint.Footprint = {dxgi(u.format), fw, fh, 1, static_cast<UINT>(pitch)};
            // (niveis menores que um bloco, 2x2 e 1x1: a pegada fica com 4x4, que e o tamanho em blocos do proprio nivel)
            c->CopyTextureRegion(&dst, static_cast<UINT>(u.x), static_cast<UINT>(u.y), 0, &src, nullptr);
            o_t = al(o_t + pitch * static_cast<std::size_t>(rows), 512);
            x.has_data = true;
            if (u.full && u.level > x.max_level) { x.max_level = u.level; t.params_dirty = true; }
        }
        for (Texture* t : texs) {
            TexDX* x = static_cast<TexDX*>(t->backend_data);
            if (!x || !x->res) continue;
            if (x->state != D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) {
                transition(c, x->res, x->state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                x->state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            }
            if (t->params_dirty) { const std::uint64_t k = sampler_key(*t, x->max_level); if (k != x->sampler_key) { x->sampler = sampler_for(*t, x->max_level); x->sampler_key = k; } t->params_dirty = false; }
        }
        std::string serr;
        if (f.shadows && !ensure_shadow(std::clamp(f.shadow_size, 256, 8192), serr)) log_once(("D3D12: sombra: " + serr).c_str());

        c->SetGraphicsRootSignature(root_);
        D3D12_VERTEX_BUFFER_VIEW arena_vb{va + o_v, static_cast<UINT>(vb), sizeof(Vtx)};
        D3D12_INDEX_BUFFER_VIEW arena_ib{va + o_i, static_cast<UINT>(ib), DXGI_FORMAT_R32_UINT};

        // ---- passada de sombra
        if (f.shadows && shadow_) {
            if (shadow_state_ != D3D12_RESOURCE_STATE_DEPTH_WRITE) { transition(c, shadow_, shadow_state_, D3D12_RESOURCE_STATE_DEPTH_WRITE); shadow_state_ = D3D12_RESOURCE_STATE_DEPTH_WRITE; }
            D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsv_cpu(1);
            c->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
            c->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
            D3D12_VIEWPORT vp{0, 0, static_cast<float>(shadow_size_), static_cast<float>(shadow_size_), 0.f, 1.f};
            D3D12_RECT sc{0, 0, shadow_size_, shadow_size_};
            c->RSSetViewports(1, &vp);
            c->RSSetScissorRects(1, &sc);
            c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            St st; st.ring_base = slot_index * kRing; st.ring_used = ring_used; st.frame_cb = va + o_f;
            for (const Cmd& cm : f.cmds) {
                if (cm.type != CMD_DRAW || !cm.casts_shadow || cm.key.topology != 0) continue;
                PipeKey k{};
                k.depth_test = 1; k.depth_write = 1; k.depth_func = 1; k.offset = 1; k.color_write = 0; k.skin = cm.key.skin;
                draw(c, cm, k, true, 2.f, 4.f, by, st, va + o_c, arena_vb, arena_ib);
            }
            ring_used = st.ring_used;
            transition(c, shadow_, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            shadow_state_ = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        }

        // ---- passada normal
        {
            if (f.first) phase_ui_ = scene_open_ = false;
            bool scene = !scaled_ || !phase_ui_;                        // v24.1: false = ja na imagem final (interface), na resolucao da tela
            if (scaled_ && scene && !scene_open_) {                     // quadro so de interface (menus 2D, Tactics): direto na imagem final
                bool any = false; for (const Cmd& cm : f.cmds) { if (cm.type != CMD_DRAW) continue; if (cm.kind == KIND_UI || cm.kind == KIND_OVERLAY) break; any = true; break; }
                bool ui = false; for (const Cmd& cm : f.cmds) ui |= cm.type == CMD_DRAW && (cm.kind == KIND_UI || cm.kind == KIND_OVERLAY);
                if (!any && ui) { scene = false; phase_ui_ = true; }
            }
            D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtv_cpu(scene ? 0 : 1), dsv = dsv_cpu(scene ? 0 : 2);
            c->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
            St st; st.ring_base = slot_index * kRing; st.ring_used = ring_used; st.frame_cb = va + o_f;
            int vp_cur[4] = {-1, -1, -1, -1};
            int topo = -1;
            for (const Cmd& cm : f.cmds) {
                if (cm.type == CMD_DRAW && !cm.main) continue;            // v24: so sombra
                if (scaled_ && scene) {
                    if (cm.type == CMD_DRAW && (cm.kind == KIND_UI || cm.kind == KIND_OVERLAY)) {      // comecou a interface: amplia a cena e troca de alvo
                        upscale(c, va + o_c); scene = false; phase_ui_ = true; rtv = rtv_cpu(1); dsv = dsv_cpu(2);
                        const UINT used = st.ring_used, rbase = st.ring_base; const D3D12_GPU_VIRTUAL_ADDRESS fcb = st.frame_cb; st = St{}; st.ring_used = used; st.ring_base = rbase; st.frame_cb = fcb; vp_cur[0] = vp_cur[2] = -1; topo = -1;
                    } else scene_open_ = true;
                }
                if (std::memcmp(vp_cur, cm.viewport, sizeof vp_cur) != 0) {
                    std::memcpy(vp_cur, cm.viewport, sizeof vp_cur);
                    const float kx = scene && scaled_ ? static_cast<float>(sw_) / static_cast<float>(tw_) : 1.f, ky = scene && scaled_ ? static_cast<float>(sh_) / static_cast<float>(th_) : 1.f;
                    D3D12_VIEWPORT vp{static_cast<float>(cm.viewport[0]) * kx, static_cast<float>(th_ - cm.viewport[1] - cm.viewport[3]) * ky,
                                      std::max(1.f, static_cast<float>(cm.viewport[2]) * kx), std::max(1.f, static_cast<float>(cm.viewport[3]) * ky), 0.f, 1.f};
                    c->RSSetViewports(1, &vp);
                }
                int sr[4];
                if (cm.scissor_on) std::memcpy(sr, cm.scissor, sizeof sr); else { sr[0] = 0; sr[1] = 0; sr[2] = tw_; sr[3] = th_; }
                const D3D12_RECT rc = rect(sr, scene);
                c->RSSetScissorRects(1, &rc);
                if (cm.type == CMD_CLEAR) {
                    if (rc.right <= rc.left || rc.bottom <= rc.top) continue;
                    if (cm.clear_color) c->ClearRenderTargetView(rtv, cm.clear_rgba, 1, &rc);
                    if (cm.clear_depth) c->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 1, &rc);
                    continue;
                }
                if (cm.key.topology != topo) {
                    topo = cm.key.topology;
                    c->IASetPrimitiveTopology(topo == 1 ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                }
                one_ms_ = scaled_ && !scene;
                draw(c, cm, cm.key, false, cm.depth_bias[0], cm.depth_bias[1], by, st, va + o_c, arena_vb, arena_ib);
            }
            one_ms_ = false;
            if (scaled_ && scene && f.last) { upscale(c, va + o_c); phase_ui_ = true; }       // quadro sem interface
        }
        c->Close();
        ID3D12CommandList* lists[1] = {c};
        queue_->ExecuteCommandLists(1, lists);
        s.fence_value = signal();
        note_pipelines(psos_.size());
    }

    bool read_pixels(int x, int y, int w, int h, std::uint8_t* rgba) override {
        if (!ok_ || w <= 0 || h <= 0) return false;
        x = std::clamp(x, 0, tw_ - 1); y = std::clamp(y, 0, th_ - 1);
        w = std::min(w, tw_ - x); h = std::min(h, th_ - y);
        const std::size_t pitch = (static_cast<std::size_t>(w) * 4 + 255) / 256 * 256;
        ID3D12Resource* rb = buffer(pitch * static_cast<std::size_t>(h), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
        if (!rb) return false;
        one_shot([&](ID3D12GraphicsCommandList* c) {
            if (scaled_ && scene_open_ && !phase_ui_) for (const SlotDX& q : slots_) if (q.up) { upscale(c, q.up->GetGPUVirtualAddress()); break; }      // foto da cena antes da interface
            ID3D12Resource* src = resolve(c);
            D3D12_TEXTURE_COPY_LOCATION dst{}, s{};
            dst.pResource = rb; dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, static_cast<UINT>(w), static_cast<UINT>(h), 1, static_cast<UINT>(pitch)};
            s.pResource = src; s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; s.SubresourceIndex = 0;
            D3D12_BOX box{static_cast<UINT>(x), static_cast<UINT>(th_ - y - h), 0, static_cast<UINT>(x + w), static_cast<UINT>(th_ - y), 1};
            c->CopyTextureRegion(&dst, 0, 0, 0, &s, &box);
            unresolve(c);
        });
        void* m = nullptr;
        D3D12_RANGE rr{0, pitch * static_cast<std::size_t>(h)};
        rb->Map(0, &rr, &m);
        const std::uint8_t* p = static_cast<const std::uint8_t*>(m);
        for (int r = 0; r < h; ++r) std::memcpy(rgba + static_cast<std::size_t>(r) * static_cast<std::size_t>(w) * 4, p + static_cast<std::size_t>(h - 1 - r) * pitch, static_cast<std::size_t>(w) * 4);
        D3D12_RANGE none{0, 0};
        rb->Unmap(0, &none);
        rel(rb);
        return true;
    }

    void present() override {
        if (!ok_) return;
        if (need_resize_ && !do_resize()) return;
        const UINT bi = swap_->GetCurrentBackBufferIndex();
        wait_value(back_fence_[bi]);
        pres_alloc_[bi]->Reset();
        pres_list_->Reset(pres_alloc_[bi], nullptr);
        ID3D12GraphicsCommandList* c = pres_list_;
        ID3D12Resource* src = resolve(c);
        transition(c, back_[bi], D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
        c->CopyResource(back_[bi], src);
        transition(c, back_[bi], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
        unresolve(c);
        c->Close();
        ID3D12CommandList* lists[1] = {c};
        queue_->ExecuteCommandLists(1, lists);
        const HRESULT hr = swap_->Present(vsync_ ? 1 : 0, 0);
        back_fence_[bi] = signal();
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            log_once(("D3D12: a placa saiu (" + hr_text(dev_->GetDeviceRemovedReason()) + ")").c_str());
            ok_ = false;
            return;
        }
        collect(fence_->GetCompletedValue());
    }
    void set_vsync(bool on) override { vsync_ = on; }
    void set_render_scale(float v) override { v = std::clamp(v, 0.4f, 1.f); if (std::fabs(v - scale_) > 0.004f) { scale_ = v; need_resize_ = true; } }
    float render_scale() const override { return scale_; }
    float max_anisotropy() const override { return 16.f; }
    int msaa() const override { return samples_ > 1 ? samples_ : 0; }
    std::string info() const override { return vendor_ + " | " + adapter_name_ + " | " + version_; }
    const char* name() const override { return "Direct3D 12"; }
    bool supports_shadows() const override { return true; }
    bool supports_format(int fmt) const override { return fmt == TF_RGBA8 || fmt == TF_BC1 || fmt == TF_BC3; }   // BC1/BC3: todo D3D12 tem
    static DXGI_FORMAT dxgi(int fmt) { return fmt == TF_BC1 ? DXGI_FORMAT_BC1_UNORM : fmt == TF_BC3 ? DXGI_FORMAT_BC3_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM; }

private:
    static constexpr std::size_t kCbStride = 512;     // DrawUniforms (400) em CBV de 256 em 256

    // ------------------------------------------------------------------------------------------------ DLLs
    bool load(std::string& err) {
        d3d12_ = LoadLibraryA("d3d12.dll");
        dxgi_ = LoadLibraryA("dxgi.dll");
        compiler_ = LoadLibraryA("d3dcompiler_47.dll");
        if (!d3d12_) { err = "d3d12.dll nao encontrada (Windows 10 ou mais novo)"; return false; }
        if (!dxgi_) { err = "dxgi.dll nao encontrada"; return false; }
        if (!compiler_) { err = "d3dcompiler_47.dll nao encontrada"; return false; }
        create_device_ = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void*>(GetProcAddress(d3d12_, "D3D12CreateDevice")));
        serialize_ = reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(reinterpret_cast<void*>(GetProcAddress(d3d12_, "D3D12SerializeRootSignature")));
        debug_ = reinterpret_cast<PFN_D3D12_GET_DEBUG_INTERFACE>(reinterpret_cast<void*>(GetProcAddress(d3d12_, "D3D12GetDebugInterface")));
        factory1_ = reinterpret_cast<PFN_CreateDXGIFactory1>(reinterpret_cast<void*>(GetProcAddress(dxgi_, "CreateDXGIFactory1")));
        compile_ = reinterpret_cast<PFN_D3DCompile_>(reinterpret_cast<void*>(GetProcAddress(compiler_, "D3DCompile")));
        if (!create_device_ || !serialize_ || !factory1_ || !compile_) { err = "funcoes do D3D12/DXGI/D3DCompiler faltando"; return false; }
        return true;
    }
    void unload() {
        if (compiler_) FreeLibrary(compiler_);
        if (dxgi_) FreeLibrary(dxgi_);
        if (d3d12_) FreeLibrary(d3d12_);
        compiler_ = dxgi_ = d3d12_ = nullptr;
    }
    bool create_device(std::string& err) {
        if (P_.validation && debug_) {
            ID3D12Debug* d = nullptr;
            if (SUCCEEDED(debug_(IID_PPV_ARGS(&d))) && d) { d->EnableDebugLayer(); d->Release(); validation_on_ = true; }
        }
        HRESULT hr = factory1_(IID_PPV_ARGS(&factory_));
        if (FAILED(hr) || !factory_) { err = "CreateDXGIFactory1 " + hr_text(hr); return false; }
        // a placa com mais memoria de video que aceite D3D12 (nivel 11_0); a de software (WARP) so se nao houver outra
        IDXGIAdapter1* best = nullptr;
        SIZE_T best_mem = 0;
        bool best_soft = true;
        for (UINT i = 0;; ++i) {
            IDXGIAdapter1* a = nullptr;
            if (factory_->EnumAdapters1(i, &a) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_ADAPTER_DESC1 d; a->GetDesc1(&d);
            const bool soft = (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
            if (SUCCEEDED(create_device_(a, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr)) &&
                (!best || (best_soft && !soft) || (soft == best_soft && d.DedicatedVideoMemory > best_mem))) {
                rel(best);
                best = a; best_mem = d.DedicatedVideoMemory; best_soft = soft;
                continue;
            }
            a->Release();
        }
        if (!best) { err = "nenhuma placa com Direct3D 12 (nivel 11_0)"; return false; }
        adapter_ = best;
        hr = create_device_(adapter_, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev_));
        if (FAILED(hr)) { err = "D3D12CreateDevice " + hr_text(hr); return false; }
        DXGI_ADAPTER_DESC1 d; adapter_->GetDesc1(&d);
        char name[256] = {0};
        WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof name - 1, nullptr, nullptr);
        adapter_name_ = name;
        vendor_ = d.VendorId == 0x10DE ? "NVIDIA" : d.VendorId == 0x1002 ? "AMD" : d.VendorId == 0x8086 ? "Intel" : d.VendorId == 0x1414 ? "Microsoft" : "fabricante";
        D3D_FEATURE_LEVEL lv[] = {D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        D3D12_FEATURE_DATA_FEATURE_LEVELS fl{};
        fl.NumFeatureLevels = 5; fl.pFeatureLevelsRequested = lv;
        const char* lname = "11_0";
        if (SUCCEEDED(dev_->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &fl, sizeof fl))) {
            switch (fl.MaxSupportedFeatureLevel) {
                case D3D_FEATURE_LEVEL_12_2: lname = "12_2"; break;
                case D3D_FEATURE_LEVEL_12_1: lname = "12_1"; break;
                case D3D_FEATURE_LEVEL_12_0: lname = "12_0"; break;
                case D3D_FEATURE_LEVEL_11_1: lname = "11_1"; break;
                default: break;
            }
        }
        version_ = std::string("Direct3D 12, nivel ") + lname + (best_soft ? " (WARP, software)" : "") + (validation_on_ ? " | camada de depuracao LIGADA" : "");
        D3D12_COMMAND_QUEUE_DESC qd{};
        qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        hr = dev_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_));
        if (FAILED(hr)) { err = "CreateCommandQueue " + hr_text(hr); return false; }
        return true;
    }

    // ------------------------------------------------------------------------------------------------ objetos fixos
    static D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE t) { D3D12_HEAP_PROPERTIES h{}; h.Type = t; h.CreationNodeMask = 1; h.VisibleNodeMask = 1; return h; }
    static D3D12_RESOURCE_DESC tex_desc(UINT w, UINT h, UINT16 levels, DXGI_FORMAT f, UINT samples, D3D12_RESOURCE_FLAGS fl) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = levels; d.Format = f;
        d.SampleDesc.Count = samples; d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN; d.Flags = fl;
        return d;
    }
    ID3D12Resource* buffer(std::size_t bytes, D3D12_HEAP_TYPE t, D3D12_RESOURCE_STATES st) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.Format = DXGI_FORMAT_UNKNOWN; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES hp = heap(t);
        ID3D12Resource* r = nullptr;
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r)))) return nullptr;
        return r;
    }
    void transition(ID3D12GraphicsCommandList* c, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        if (from == to) return;
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = r; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = from; b.Transition.StateAfter = to;
        c->ResourceBarrier(1, &b);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE rtv_cpu(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = rtv_heap_->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * rtv_inc_; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE dsv_cpu(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = dsv_heap_->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * dsv_inc_; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE srv_cpu(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = srv_heap_->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * srv_inc_; return h; }
    D3D12_GPU_DESCRIPTOR_HANDLE srv_gpu(UINT i) { D3D12_GPU_DESCRIPTOR_HANDLE h = srv_heap_->GetGPUDescriptorHandleForHeapStart(); h.ptr += static_cast<UINT64>(i) * srv_inc_; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE smp_cpu(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = smp_heap_->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * smp_inc_; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE store_cpu(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = store_heap_->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * srv_inc_; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE smp_store_cpu(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = smp_store_->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * smp_inc_; return h; }
    // tabela de 2 amostradores (s0, s1) no heap visivel: uma por par diferente, feita uma vez
    UINT sampler_pair(UINT a, UINT b) {                    // s0, s1 + o de comparacao (s2)
        const std::uint32_t k = (a << 16) | b;
        auto it = smp_pairs_.find(k);
        if (it != smp_pairs_.end()) return it->second;
        if (next_pair_ + 3 > kSamplerCap) { log_once("D3D12: acabaram as tabelas de amostradores"); return 0; }
        const UINT base = next_pair_;
        next_pair_ += 3;
        dev_->CopyDescriptorsSimple(1, smp_cpu(base), smp_store_cpu(a), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        dev_->CopyDescriptorsSimple(1, smp_cpu(base + 1), smp_store_cpu(b), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        dev_->CopyDescriptorsSimple(1, smp_cpu(base + 2), smp_store_cpu(cmp_sampler_), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        smp_pairs_[k] = base;
        return base;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE smp_gpu(UINT i) { D3D12_GPU_DESCRIPTOR_HANDLE h = smp_heap_->GetGPUDescriptorHandleForHeapStart(); h.ptr += static_cast<UINT64>(i) * smp_inc_; return h; }
    UINT alloc_srv() {
        if (!free_srv_.empty()) { const UINT v = free_srv_.back(); free_srv_.pop_back(); return v; }
        if (next_srv_ >= kSrvCap) { log_once("D3D12: acabaram os descritores de textura"); return 0; }
        return next_srv_++;
    }
    bool create_common(std::string& err) {
        auto mkheap = [&](D3D12_DESCRIPTOR_HEAP_TYPE t, UINT n, bool vis, ID3D12DescriptorHeap** out) {
            D3D12_DESCRIPTOR_HEAP_DESC d{};
            d.Type = t; d.NumDescriptors = n; d.Flags = vis ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
            return SUCCEEDED(dev_->CreateDescriptorHeap(&d, IID_PPV_ARGS(out)));
        };
        if (!mkheap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3, false, &rtv_heap_) || !mkheap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 3, false, &dsv_heap_) ||
            !mkheap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSlots * kRing + 5 * kBlits, true, &srv_heap_) || !mkheap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, kSamplerCap, true, &smp_heap_) ||
            !mkheap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSrvCap, false, &store_heap_) || !mkheap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, kSamplerCap, false, &smp_store_)) {
            err = "heaps de descritores"; return false;
        }
        rtv_inc_ = dev_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        dsv_inc_ = dev_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        srv_inc_ = dev_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        smp_inc_ = dev_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        next_srv_ = 2;                                         // 0 = branca, 1 = sombra
        if (FAILED(dev_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)))) { err = "CreateFence"; return false; }
        fence_event_ = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        for (SlotDX& s : slots_)
            if (FAILED(dev_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.alloc)))) { err = "CreateCommandAllocator"; return false; }
        for (UINT i = 0; i < kBackBuffers; ++i)
            if (FAILED(dev_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&pres_alloc_[i])))) { err = "CreateCommandAllocator"; return false; }
        if (FAILED(dev_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&one_alloc_)))) { err = "CreateCommandAllocator"; return false; }
        if (FAILED(dev_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, slots_[0].alloc, nullptr, IID_PPV_ARGS(&list_)))) { err = "CreateCommandList"; return false; }
        list_->Close();
        if (FAILED(dev_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, pres_alloc_[0], nullptr, IID_PPV_ARGS(&pres_list_)))) { err = "CreateCommandList"; return false; }
        pres_list_->Close();
        if (FAILED(dev_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, one_alloc_, nullptr, IID_PPV_ARGS(&one_list_)))) { err = "CreateCommandList"; return false; }
        one_list_->Close();
        // assinatura raiz
        D3D12_DESCRIPTOR_RANGE rg[3] = {};
        rg[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_CBV; rg[0].NumDescriptors = 2; rg[0].BaseShaderRegister = 0;        // b0 b1
        rg[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; rg[1].NumDescriptors = 3; rg[1].BaseShaderRegister = 0;        // t0 t1 t2
        rg[1].OffsetInDescriptorsFromTableStart = 2;
        rg[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER; rg[2].NumDescriptors = 3; rg[2].BaseShaderRegister = 0;    // s0 s1 s2
        D3D12_ROOT_PARAMETER rp[3] = {};
        rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[2].Descriptor.ShaderRegister = 2; rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;      // b2: ossos (v24.1)
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[0].DescriptorTable.NumDescriptorRanges = 2; rp[0].DescriptorTable.pDescriptorRanges = &rg[0];
        rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[1].DescriptorTable.NumDescriptorRanges = 1; rp[1].DescriptorTable.pDescriptorRanges = &rg[2];
        rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd{};
        rd.NumParameters = 3; rd.pParameters = rp;
        rd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ID3DBlob* blob = nullptr; ID3DBlob* eb = nullptr;
        HRESULT hr = serialize_(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &eb);
        if (FAILED(hr)) { err = "D3D12SerializeRootSignature " + hr_text(hr) + (eb ? std::string(": ") + static_cast<const char*>(eb->GetBufferPointer()) : ""); rel(eb); return false; }
        hr = dev_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_));
        rel(blob); rel(eb);
        if (FAILED(hr)) { err = "CreateRootSignature " + hr_text(hr); return false; }
        // MSAA: o maior que a placa faz com a cor e a profundidade
        samples_ = 1;
        for (int s = 8; s >= 2; s /= 2) {
            if (P_.msaa < s) continue;
            D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q{DXGI_FORMAT_R8G8B8A8_UNORM, static_cast<UINT>(s), D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE, 0};
            D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS qd{DXGI_FORMAT_D24_UNORM_S8_UINT, static_cast<UINT>(s), D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE, 0};
            if (SUCCEEDED(dev_->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &q, sizeof q)) && q.NumQualityLevels > 0 &&
                SUCCEEDED(dev_->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &qd, sizeof qd)) && qd.NumQualityLevels > 0) { samples_ = s; break; }
        }
        // textura branca (unidade sem textura) no descritor 0
        {
            D3D12_RESOURCE_DESC d = tex_desc(1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, D3D12_RESOURCE_FLAG_NONE);
            D3D12_HEAP_PROPERTIES hp = heap(D3D12_HEAP_TYPE_DEFAULT);
            if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&white_.res)))) { err = "textura branca"; return false; }
            ID3D12Resource* up = buffer(512, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
            void* m = nullptr; D3D12_RANGE none{0, 0};
            up->Map(0, &none, &m); std::memset(m, 0xFF, 4); up->Unmap(0, nullptr);
            one_shot([&](ID3D12GraphicsCommandList* c) {
                D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
                dst.pResource = white_.res; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                src.pResource = up; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                src.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 256};
                c->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
                transition(c, white_.res, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            });
            rel(up);
            D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
            sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
            dev_->CreateShaderResourceView(white_.res, &sv, store_cpu(0));
            white_.srv = 0;
            Texture fake; fake.min_filter = 0; fake.mag_filter = 0;
            white_.sampler = sampler_for(fake, 0);
            D3D12_SAMPLER_DESC cs{};                                  // s2: comparacao do mapa de sombra (PCF)
            cs.Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
            cs.AddressU = cs.AddressV = cs.AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
            cs.BorderColor[0] = cs.BorderColor[1] = cs.BorderColor[2] = cs.BorderColor[3] = 1.f;
            cs.ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; cs.MaxAnisotropy = 1; cs.MaxLOD = 0.f;
            cmp_sampler_ = next_smp_++;
            dev_->CreateSampler(&cs, smp_store_cpu(cmp_sampler_));
        }
        return true;
    }
    bool compile_shaders(std::string& err) {
        const struct { std::string src; const char* target; } jobs[6] = {
            {hlsl_vertex(false), "vs_5_0"}, {hlsl_pixel(false), "ps_5_0"}, {hlsl_vertex(true), "vs_5_0"}, {hlsl_pixel(true), "ps_5_0"}, {hlsl_vertex(false, true), "vs_5_0"}, {hlsl_vertex(true, true), "vs_5_0"}};
        for (int i = 0; i < 6; ++i) {
            ID3DBlob* eb = nullptr;
            const HRESULT hr = compile_(jobs[i].src.data(), jobs[i].src.size(), i < 2 ? "f3vb_main" : "f3vb_shadow", nullptr, nullptr, "main", jobs[i].target,
                                        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blobs_[i], &eb);
            if (FAILED(hr)) {
                err = std::string("D3DCompile (") + (i % 2 ? "pixel" : "vertex") + (i < 2 ? "" : ", sombra") + ") " + hr_text(hr) +
                      (eb ? std::string(": ") + static_cast<const char*>(eb->GetBufferPointer()) : "");
                rel(eb);
                return false;
            }
            rel(eb);
        }
        return true;
    }

    // ------------------------------------------------------------------------------------------------ swapchain e alvos
    bool create_swapchain(std::string& err) {
        IDXGIFactory2* f2 = nullptr;
        if (FAILED(factory_->QueryInterface(IID_PPV_ARGS(&f2)))) { err = "DXGI 1.2 faltando"; return false; }
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = static_cast<UINT>(w_); d.Height = static_cast<UINT>(h_); d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = kBackBuffers; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        d.Scaling = DXGI_SCALING_STRETCH; d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        IDXGISwapChain1* s1 = nullptr;
        HRESULT hr = f2->CreateSwapChainForHwnd(queue_, static_cast<HWND>(P_.hwnd), &d, nullptr, nullptr, &s1);
        if (SUCCEEDED(hr)) f2->MakeWindowAssociation(static_cast<HWND>(P_.hwnd), DXGI_MWA_NO_ALT_ENTER);   // a tela cheia e do jogo
        f2->Release();
        if (FAILED(hr) || !s1) { err = "CreateSwapChainForHwnd " + hr_text(hr); return false; }
        hr = s1->QueryInterface(IID_PPV_ARGS(&swap_));
        s1->Release();
        if (FAILED(hr)) { err = "IDXGISwapChain3 faltando"; return false; }
        return get_back_buffers(err);
    }
    bool get_back_buffers(std::string& err) {
        for (UINT i = 0; i < kBackBuffers; ++i) {
            if (FAILED(swap_->GetBuffer(i, IID_PPV_ARGS(&back_[i])))) { err = "GetBuffer da swapchain"; return false; }
            back_fence_[i] = 0;
        }
        return true;
    }
    bool create_targets(std::string& err) {
        tw_ = w_; th_ = h_; scaled_ = scale_ < 0.995f; scene_open_ = phase_ui_ = false;
        sw_ = scaled_ ? std::max(16, static_cast<int>(std::lround(static_cast<float>(tw_) * scale_))) : tw_;      // v24.1: a cena 3D menor que a tela
        sh_ = scaled_ ? std::max(16, static_cast<int>(std::lround(static_cast<float>(th_) * scale_))) : th_;
        const UINT w = static_cast<UINT>(sw_), h = static_cast<UINT>(sh_);
        D3D12_HEAP_PROPERTIES hp = heap(D3D12_HEAP_TYPE_DEFAULT);
        D3D12_CLEAR_VALUE cc{}; cc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; cc.Color[3] = 1.f;
        D3D12_RESOURCE_DESC d = tex_desc(w, h, 1, DXGI_FORMAT_R8G8B8A8_UNORM, static_cast<UINT>(samples_), D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_RENDER_TARGET, &cc, IID_PPV_ARGS(&color_)))) { err = "imagem de cor"; return false; }
        if (samples_ > 1) {
            D3D12_RESOURCE_DESC r = tex_desc(w, h, 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, D3D12_RESOURCE_FLAG_NONE);
            if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr, IID_PPV_ARGS(&resolved_)))) { err = "imagem resolvida"; return false; }
        }
        D3D12_CLEAR_VALUE dc{}; dc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; dc.DepthStencil.Depth = 1.f;
        D3D12_RESOURCE_DESC dd = tex_desc(w, h, 1, DXGI_FORMAT_D24_UNORM_S8_UINT, static_cast<UINT>(samples_), D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, D3D12_RESOURCE_STATE_DEPTH_WRITE, &dc, IID_PPV_ARGS(&depth_)))) { err = "imagem de profundidade"; return false; }
        dev_->CreateRenderTargetView(color_, nullptr, rtv_cpu(0));
        dev_->CreateDepthStencilView(depth_, nullptr, dsv_cpu(0));
        one_shot([&](ID3D12GraphicsCommandList* c) {
            const float black[4] = {0, 0, 0, 1};
            c->ClearRenderTargetView(rtv_cpu(0), black, 0, nullptr);
            c->ClearDepthStencilView(dsv_cpu(0), D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
        });
        return !scaled_ || create_final(cc, dc, err);
    }
    // RenderScale < 100%: a imagem final (tamanho da tela, sem MSAA) onde a cena ampliada e a interface sao desenhadas, e a leitura da cena
    bool create_final(const D3D12_CLEAR_VALUE& cc, const D3D12_CLEAR_VALUE& dc, std::string& err) {
        const UINT w = static_cast<UINT>(tw_), h = static_cast<UINT>(th_); D3D12_HEAP_PROPERTIES hp = heap(D3D12_HEAP_TYPE_DEFAULT);
        D3D12_RESOURCE_DESC d = tex_desc(w, h, 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        D3D12_RESOURCE_DESC z = tex_desc(w, h, 1, DXGI_FORMAT_D24_UNORM_S8_UINT, 1, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_RENDER_TARGET, &cc, IID_PPV_ARGS(&final_)))) { err = "imagem final"; return false; }
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &z, D3D12_RESOURCE_STATE_DEPTH_WRITE, &dc, IID_PPV_ARGS(&depth_full_)))) { err = "profundidade final"; return false; }
        dev_->CreateRenderTargetView(final_, nullptr, rtv_cpu(1)); dev_->CreateDepthStencilView(depth_full_, nullptr, dsv_cpu(2));
        if (blit_pso_) return true;
        static const char kVs[] = "struct O { float4 p : SV_Position; float2 t : TEXCOORD0; }; O main(uint i : SV_VertexID) { O o; o.t = float2((i << 1) & 2, i & 2); o.p = float4(o.t.x * 2 - 1, 1 - o.t.y * 2, 0, 1); return o; }";
        static const char kPs[] = "Texture2D t0 : register(t0); SamplerState s0 : register(s0); float4 main(float4 p : SV_Position, float2 t : TEXCOORD0) : SV_Target { return float4(t0.SampleLevel(s0, t, 0).rgb, 1); }";
        ID3DBlob *v = nullptr, *p = nullptr, *eb = nullptr;
        HRESULT hr = compile_(kVs, sizeof kVs - 1, "f3vb_blit", nullptr, nullptr, "main", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &v, &eb); rel(eb);
        if (SUCCEEDED(hr)) { hr = compile_(kPs, sizeof kPs - 1, "f3vb_blit", nullptr, nullptr, "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &p, &eb); rel(eb); }
        if (SUCCEEDED(hr)) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC q{}; q.pRootSignature = root_; q.VS = {v->GetBufferPointer(), v->GetBufferSize()}; q.PS = {p->GetBufferPointer(), p->GetBufferSize()};
            D3D12_RENDER_TARGET_BLEND_DESC& b = q.BlendState.RenderTarget[0]; b.SrcBlend = b.SrcBlendAlpha = D3D12_BLEND_ONE; b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_ZERO; b.BlendOp = b.BlendOpAlpha = D3D12_BLEND_OP_ADD; b.LogicOp = D3D12_LOGIC_OP_NOOP; b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            q.SampleMask = 0xFFFFFFFFu; q.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; q.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; q.RasterizerState.DepthClipEnable = TRUE;
            q.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; q.NumRenderTargets = 1; q.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; q.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT; q.SampleDesc.Count = 1;
            hr = dev_->CreateGraphicsPipelineState(&q, IID_PPV_ARGS(&blit_pso_));
        }
        rel(v); rel(p);
        if (FAILED(hr)) { err = "ampliacao da cena " + hr_text(hr); return false; }
        Texture lin; lin.min_filter = 1; lin.mag_filter = 1; lin.wrap_s = lin.wrap_t = 0; lin.mipmapped = false; lin.aniso = 1; blit_smp_ = sampler_for(lin, 0);
        return true;
    }
    // amplia a cena para a imagem final e limpa a profundidade dela
    void upscale(ID3D12GraphicsCommandList* c, D3D12_GPU_VIRTUAL_ADDRESS cb) {
        ID3D12Resource* src = samples_ > 1 ? resolved_ : color_;
        if (samples_ > 1) {
            transition(c, color_, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); transition(c, resolved_, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST);
            c->ResolveSubresource(resolved_, 0, color_, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
            transition(c, color_, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); transition(c, resolved_, D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        } else transition(c, color_, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const UINT base = kSlots * kRing + 5 * (blit_n_++ % kBlits);
        D3D12_CONSTANT_BUFFER_VIEW_DESC cv{cb, 256}; dev_->CreateConstantBufferView(&cv, srv_cpu(base)); dev_->CreateConstantBufferView(&cv, srv_cpu(base + 1));
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
        for (UINT i = 2; i < 5; ++i) dev_->CreateShaderResourceView(src, &sv, srv_cpu(base + i));
        ID3D12DescriptorHeap* heaps[2] = {srv_heap_, smp_heap_}; c->SetDescriptorHeaps(2, heaps); c->SetGraphicsRootSignature(root_);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtv_cpu(1), dsv = dsv_cpu(2); c->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        D3D12_VIEWPORT vp{0, 0, static_cast<float>(tw_), static_cast<float>(th_), 0.f, 1.f}; D3D12_RECT rc{0, 0, tw_, th_}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &rc);
        c->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
        c->SetPipelineState(blit_pso_); c->SetGraphicsRootDescriptorTable(0, srv_gpu(base)); c->SetGraphicsRootDescriptorTable(1, smp_gpu(sampler_pair(blit_smp_, blit_smp_)));
        c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->DrawInstanced(3, 1, 0, 0);
        transition(c, src, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, samples_ > 1 ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_RENDER_TARGET);
    }
    void destroy_targets() { rel(color_); rel(resolved_); rel(depth_); rel(final_); rel(depth_full_); }
    bool do_resize() {
        need_resize_ = false;
        wait_idle();
        collect(~0ull);
        for (UINT i = 0; i < kBackBuffers; ++i) rel(back_[i]);
        const HRESULT hr = swap_->ResizeBuffers(kBackBuffers, static_cast<UINT>(w_), static_cast<UINT>(h_), DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        std::string e;
        if (FAILED(hr) || !get_back_buffers(e)) { log_once(("D3D12: ResizeBuffers " + hr_text(hr)).c_str()); ok_ = false; return false; }
        destroy_targets();
        if (!create_targets(e)) { log_once(("D3D12: " + e).c_str()); ok_ = false; return false; }
        return true;
    }
    // a imagem para copiar (resolvida se houver MSAA) em COPY_SOURCE; unresolve() volta a cor para RENDER_TARGET
    ID3D12Resource* resolve(ID3D12GraphicsCommandList* c) {
        if (scaled_) { transition(c, final_, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); return final_; }
        if (samples_ > 1) {
            transition(c, color_, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
            transition(c, resolved_, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST);
            c->ResolveSubresource(resolved_, 0, color_, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
            transition(c, resolved_, D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
            return resolved_;
        }
        transition(c, color_, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        return color_;
    }
    void unresolve(ID3D12GraphicsCommandList* c) {
        if (scaled_) { transition(c, final_, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); return; }
        transition(c, color_, samples_ > 1 ? D3D12_RESOURCE_STATE_RESOLVE_SOURCE : D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    }
    bool ensure_shadow(int size, std::string& err) {
        if (shadow_ && shadow_size_ == size) return true;
        if (shadow_) { wait_idle(); rel(shadow_); }             // raro (so muda com a qualidade da sombra): espera e troca o descritor 1
        D3D12_HEAP_PROPERTIES hp = heap(D3D12_HEAP_TYPE_DEFAULT);
        D3D12_CLEAR_VALUE dc{}; dc.Format = DXGI_FORMAT_D32_FLOAT; dc.DepthStencil.Depth = 1.f;
        D3D12_RESOURCE_DESC d = tex_desc(static_cast<UINT>(size), static_cast<UINT>(size), 1, DXGI_FORMAT_R32_TYPELESS, 1, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_DEPTH_WRITE, &dc, IID_PPV_ARGS(&shadow_)))) { err = "imagem de sombra"; return false; }
        D3D12_DEPTH_STENCIL_VIEW_DESC dv{};
        dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        dev_->CreateDepthStencilView(shadow_, &dv, dsv_cpu(1));
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = DXGI_FORMAT_R32_FLOAT; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
        dev_->CreateShaderResourceView(shadow_, &sv, store_cpu(1));
        one_shot([&](ID3D12GraphicsCommandList* c) {
            c->ClearDepthStencilView(dsv_cpu(1), D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
            transition(c, shadow_, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        });
        shadow_state_ = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        shadow_size_ = size;
        return true;
    }

    // ------------------------------------------------------------------------------------------------ amostradores e pipelines
    std::uint64_t sampler_key(const Texture& t, int max_level) const {
        const bool mips = t.mipmapped && max_level > 0;
        const int an = std::clamp(static_cast<int>(t.aniso), 1, 16);
        return static_cast<std::uint64_t>(t.min_filter & 1) | (static_cast<std::uint64_t>(t.mag_filter & 1) << 1) | (static_cast<std::uint64_t>(t.mip_linear) << 2) |
               (static_cast<std::uint64_t>(mips) << 3) | (static_cast<std::uint64_t>(t.wrap_s) << 4) | (static_cast<std::uint64_t>(t.wrap_t) << 5) |
               (static_cast<std::uint64_t>(an) << 6) | (static_cast<std::uint64_t>(mips ? max_level : 0) << 12);
    }
    UINT sampler_for(const Texture& t, int max_level) {
        const std::uint64_t k = sampler_key(t, max_level);
        auto it = samplers_.find(k);
        if (it != samplers_.end()) return it->second;
        if (next_smp_ >= kSamplerCap) return 0;
        const bool mips = t.mipmapped && max_level > 0;
        const int an = std::clamp(static_cast<int>(t.aniso), 1, 16);
        D3D12_SAMPLER_DESC d{};
        if (an > 1 && t.min_filter && t.mag_filter) d.Filter = D3D12_FILTER_ANISOTROPIC;
        else {
            const int mn = t.min_filter ? 1 : 0, mg = t.mag_filter ? 1 : 0, mp = (mips && t.mip_linear) ? 1 : 0;
            d.Filter = static_cast<D3D12_FILTER>((mn << 4) | (mg << 2) | mp);    // D3D12_ENCODE_BASIC_FILTER
        }
        d.AddressU = t.wrap_s ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        d.AddressV = t.wrap_t ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        d.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        d.MaxAnisotropy = static_cast<UINT>(an); d.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        d.MinLOD = 0.f; d.MaxLOD = mips ? static_cast<float>(max_level) : 0.f;
        const UINT slot = next_smp_++;
        dev_->CreateSampler(&d, smp_store_cpu(slot));
        samplers_[k] = slot;
        return slot;
    }
    ID3D12PipelineState* pso(const PipeKey& k, bool shadow, float bias_factor, float bias_units) {
        PipeKey kn = k; kn.shader = 0; kn.atest = 1;                             // v24: aqui ha um shader so
        std::uint64_t key = kn.value() * 2 + (shadow ? 1 : 0); const int ms = one_ms_ ? 1 : samples_; if (one_ms_ && samples_ > 1) key ^= 0x5DEECE66D3C4B1A9ull;
        if (k.offset) {
            std::uint32_t a, b; std::memcpy(&a, &bias_factor, 4); std::memcpy(&b, &bias_units, 4);
            key ^= (static_cast<std::uint64_t>(a) * 0x9E3779B97F4A7C15ull) ^ (static_cast<std::uint64_t>(b) * 0xC2B2AE3D27D4EB4Full + 0x165667B19E3779F9ull);
        }
        auto it = psos_.find(key);
        if (it != psos_.end()) return it->second;
        static const D3D12_INPUT_ELEMENT_DESC il[5] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vtx, pos), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vtx, nrm), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vtx, uv0), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vtx, uv1), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Vtx, col), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature = root_;
        ID3DBlob* vs = blobs_[k.skin ? (shadow ? 5 : 4) : shadow ? 2 : 0];
        ID3DBlob* ps = blobs_[shadow ? 3 : 1];
        d.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        d.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
        b.BlendEnable = k.blend ? TRUE : FALSE;
        b.SrcBlend = dx_blend(k.src); b.DestBlend = dx_blend(k.dst);
        b.SrcBlendAlpha = dx_blend_alpha(k.src); b.DestBlendAlpha = dx_blend_alpha(k.dst);
        b.BlendOp = b.BlendOpAlpha = k.eq == 1 ? D3D12_BLEND_OP_REV_SUBTRACT : k.eq == 2 ? D3D12_BLEND_OP_SUBTRACT : D3D12_BLEND_OP_ADD;
        b.LogicOp = D3D12_LOGIC_OP_NOOP;
        b.RenderTargetWriteMask = (k.color_write && !shadow) ? D3D12_COLOR_WRITE_ENABLE_ALL : 0;
        d.SampleMask = 0xFFFFFFFFu;
        D3D12_RASTERIZER_DESC& r = d.RasterizerState;
        r.FillMode = (k.wire && !shadow) ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
        r.CullMode = shadow ? D3D12_CULL_MODE_NONE : k.cull == 1 ? D3D12_CULL_MODE_BACK : k.cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
        r.FrontCounterClockwise = k.front_cw ? FALSE : TRUE;        // o Y do D3D e o mesmo do GL: o sentido do GL vale direto
        r.DepthBias = k.offset ? static_cast<INT>(bias_units) : 0;
        r.SlopeScaledDepthBias = k.offset ? bias_factor : 0.f;
        r.DepthClipEnable = TRUE;
        r.MultisampleEnable = (!shadow && ms > 1) ? TRUE : FALSE;
        r.AntialiasedLineEnable = FALSE;
        D3D12_DEPTH_STENCIL_DESC& z = d.DepthStencilState;
        z.DepthEnable = k.depth_test ? TRUE : FALSE;
        z.DepthWriteMask = (k.depth_test && k.depth_write) ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        z.DepthFunc = dx_cmp(k.depth_func);
        d.InputLayout = {il, 5};
        d.PrimitiveTopologyType = k.topology == 1 ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.NumRenderTargets = shadow ? 0 : 1;
        if (!shadow) d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.DSVFormat = shadow ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_D24_UNORM_S8_UINT;
        d.SampleDesc.Count = shadow ? 1 : static_cast<UINT>(ms);
        ID3D12PipelineState* p = nullptr;
        const HRESULT hr = dev_->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&p));
        if (FAILED(hr)) { log_once(("D3D12: CreateGraphicsPipelineState " + hr_text(hr)).c_str()); p = nullptr; }
        psos_[key] = p;
        return p;
    }
    struct St {
        ID3D12PipelineState* p = nullptr;
        UINT t0 = ~0u, t1 = ~0u, t2 = ~0u, s0 = ~0u, s1 = ~0u;
        D3D12_GPU_VIRTUAL_ADDRESS vb = 0, ib = 0;
        UINT ring_base = 0, ring_used = 0;     // anel de descritores desta vaga
        UINT uni = ~0u;
        D3D12_GPU_VIRTUAL_ADDRESS frame_cb = 0;
    };
    D3D12_RECT rect(const int r[4], bool scene) const {
        D3D12_RECT o;
        o.left = std::clamp(r[0], 0, tw_); o.right = std::clamp(r[0] + std::max(0, r[2]), 0, tw_);
        o.top = std::clamp(th_ - (r[1] + std::max(0, r[3])), 0, th_); o.bottom = std::clamp(th_ - r[1], 0, th_);
        if (scene && scaled_) { o.left = o.left * sw_ / tw_; o.right = (o.right * sw_ + tw_ - 1) / tw_; o.top = o.top * sh_ / th_; o.bottom = (o.bottom * sh_ + th_ - 1) / th_; }
        return o;
    }
    void tex_of(std::uint32_t id, const std::unordered_map<std::uint32_t, Texture*>& by, UINT& srv, UINT& smp) {
        srv = white_.srv; smp = white_.sampler;
        if (!id) return;
        auto it = by.find(id);
        if (it == by.end() || !it->second->backend_data) return;
        const TexDX* x = static_cast<const TexDX*>(it->second->backend_data);
        if (!x->res || !x->srv) return;
        srv = x->srv; smp = x->sampler;
    }
    void draw(ID3D12GraphicsCommandList* c, const Cmd& cm, const PipeKey& k, bool shadow, float bf, float bu, const std::unordered_map<std::uint32_t, Texture*>& by,
              St& st, D3D12_GPU_VIRTUAL_ADDRESS cb, const D3D12_VERTEX_BUFFER_VIEW& avb, const D3D12_INDEX_BUFFER_VIEW& aib) {
        if (!cm.index_count) return;
        D3D12_VERTEX_BUFFER_VIEW vbv = avb;
        D3D12_INDEX_BUFFER_VIEW ibv = aib;
        if (cm.vbuf) {
            auto it = statics_.find(cm.vbuf);
            if (it == statics_.end()) return;
            vbv.BufferLocation = it->second->GetGPUVirtualAddress(); vbv.SizeInBytes = static_cast<UINT>(it->second->GetDesc().Width);
        }
        if (cm.ibuf) {
            auto it = statics_.find(cm.ibuf);
            if (it == statics_.end()) return;
            ibv.BufferLocation = it->second->GetGPUVirtualAddress(); ibv.SizeInBytes = static_cast<UINT>(it->second->GetDesc().Width);
        }
        ID3D12PipelineState* p = pso(k, shadow, bf, bu);
        if (!p) return;
        if (p != st.p) { c->SetPipelineState(p); st.p = p; }
        UINT t0, s0, t1, s1;
        tex_of(cm.tex[0], by, t0, s0);
        if (shadow) { t1 = white_.srv; s1 = white_.sampler; } else tex_of(cm.tex[1], by, t1, s1);
        const UINT t2 = shadow ? white_.srv : 1u;                         // a passada de sombra nao le a propria imagem
        if (cm.uni != st.uni || t0 != st.t0 || t1 != st.t1 || t2 != st.t2) {
            // tabela 0 deste desenho: b0 b1 t0 t1 t2 no anel da vaga
            if (st.ring_used + 5 > kRing) { log_once("D3D12: anel de descritores cheio neste quadro"); return; }
            const UINT base = st.ring_base + st.ring_used;
            st.ring_used += 5;
            D3D12_CONSTANT_BUFFER_VIEW_DESC cv{cb + static_cast<UINT64>(cm.uni) * kCbStride, static_cast<UINT>(kCbStride)};
            dev_->CreateConstantBufferView(&cv, srv_cpu(base));
            D3D12_CONSTANT_BUFFER_VIEW_DESC fv{st.frame_cb, static_cast<UINT>((sizeof(FrameUniforms) + 255) / 256 * 256)};
            dev_->CreateConstantBufferView(&fv, srv_cpu(base + 1));
            dev_->CopyDescriptorsSimple(1, srv_cpu(base + 2), store_cpu(t0), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            dev_->CopyDescriptorsSimple(1, srv_cpu(base + 3), store_cpu(t1), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            dev_->CopyDescriptorsSimple(1, srv_cpu(base + 4), store_cpu(t2), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            c->SetGraphicsRootDescriptorTable(0, srv_gpu(base));
            st.uni = cm.uni; st.t0 = t0; st.t1 = t1; st.t2 = t2;
        }
        if (s0 != st.s0 || s1 != st.s1) { c->SetGraphicsRootDescriptorTable(1, smp_gpu(sampler_pair(s0, s1))); st.s0 = s0; st.s1 = s1; }
        if (vbv.BufferLocation != st.vb) { c->IASetVertexBuffers(0, 1, &vbv); st.vb = vbv.BufferLocation; }
        if (ibv.BufferLocation != st.ib) { c->IASetIndexBuffer(&ibv); st.ib = ibv.BufferLocation; }
        if (k.skin) c->SetGraphicsRootConstantBufferView(2, skin_va_ + static_cast<UINT64>(cm.skin) * kSkinStride);
        c->DrawIndexedInstanced(cm.index_count, 1, cm.first_index, cm.base_vertex, 0);
    }

    // ------------------------------------------------------------------------------------------------ sincronia
    UINT64 signal() { const UINT64 v = ++fence_value_; queue_->Signal(fence_, v); return v; }
    void wait_value(UINT64 v) {
        if (!v || fence_->GetCompletedValue() >= v) return;
        fence_->SetEventOnCompletion(v, fence_event_);
        WaitForSingleObject(fence_event_, INFINITE);
    }
    void wait_idle() { if (queue_ && fence_) wait_value(signal()); }
    void one_shot(const std::function<void(ID3D12GraphicsCommandList*)>& fn) {
        wait_idle();
        one_alloc_->Reset();
        one_list_->Reset(one_alloc_, nullptr);
        fn(one_list_);
        one_list_->Close();
        ID3D12CommandList* l[1] = {one_list_};
        queue_->ExecuteCommandLists(1, l);
        wait_idle();
    }
    bool grow(SlotDX& s, std::size_t bytes) {
        if (s.up && s.up_size >= bytes) return true;
        if (s.up) { s.up->Unmap(0, nullptr); rel(s.up); }        // a vaga ja terminou
        std::size_t n = 1 << 20;
        while (n < bytes) n *= 2;
        s.up = buffer(n, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
        if (!s.up) { s.up_size = 0; s.map = nullptr; return false; }
        void* m = nullptr; D3D12_RANGE none{0, 0};
        s.up->Map(0, &none, &m);
        s.map = static_cast<std::uint8_t*>(m);
        s.up_size = n;
        return true;
    }
    void later(std::function<void()> fn) { garbage_.push_back({fence_value_ + 1, std::move(fn)}); }
    void collect(UINT64 done) {
        std::size_t k = 0;
        for (std::size_t i = 0; i < garbage_.size(); ++i) {
            if (garbage_[i].first <= done) { garbage_[i].second(); continue; }
            if (k != i) garbage_[k] = std::move(garbage_[i]);         // k == i: mover para si mesmo esvaziaria o std::function (libc++)
            ++k;
        }
        garbage_.resize(k);
    }
    void log_once(const char* m) { if (logged_ < 8) { ++logged_; OutputDebugStringA(m); std::fprintf(stderr, "%s\n", m); } }

    InitParams P_;
    HMODULE d3d12_ = nullptr, dxgi_ = nullptr, compiler_ = nullptr;
    PFN_D3D12_CREATE_DEVICE create_device_ = nullptr;
    PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize_ = nullptr;
    PFN_D3D12_GET_DEBUG_INTERFACE debug_ = nullptr;
    PFN_CreateDXGIFactory1 factory1_ = nullptr;
    PFN_D3DCompile_ compile_ = nullptr;
    bool ok_ = false, vsync_ = true, need_resize_ = false, validation_on_ = false;
    IDXGIFactory1* factory_ = nullptr;
    IDXGIAdapter1* adapter_ = nullptr;
    ID3D12Device* dev_ = nullptr;
    ID3D12CommandQueue* queue_ = nullptr;
    ID3D12Fence* fence_ = nullptr;
    HANDLE fence_event_ = nullptr;
    UINT64 fence_value_ = 0;
    ID3D12RootSignature* root_ = nullptr;
    ID3DBlob* blobs_[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};      // vs, ps, vs sombra, ps sombra, v24.1: vs com ossos, vs com ossos da sombra
    ID3D12DescriptorHeap* rtv_heap_ = nullptr; ID3D12DescriptorHeap* dsv_heap_ = nullptr; ID3D12DescriptorHeap* srv_heap_ = nullptr; ID3D12DescriptorHeap* smp_heap_ = nullptr;
    ID3D12DescriptorHeap* store_heap_ = nullptr; ID3D12DescriptorHeap* smp_store_ = nullptr;   // so da CPU (origem das copias)
    std::unordered_map<std::uint32_t, UINT> smp_pairs_;
    UINT next_pair_ = 0, cmp_sampler_ = 0;
    UINT rtv_inc_ = 0, dsv_inc_ = 0, srv_inc_ = 0, smp_inc_ = 0, next_srv_ = 2, next_smp_ = 0;
    std::vector<UINT> free_srv_;
    IDXGISwapChain3* swap_ = nullptr;
    ID3D12Resource* back_[kBackBuffers] = {nullptr, nullptr, nullptr};
    UINT64 back_fence_[kBackBuffers] = {0, 0, 0};
    ID3D12CommandAllocator* pres_alloc_[kBackBuffers] = {nullptr, nullptr, nullptr};
    ID3D12GraphicsCommandList* pres_list_ = nullptr;
    ID3D12CommandAllocator* one_alloc_ = nullptr;
    ID3D12GraphicsCommandList* one_list_ = nullptr;
    ID3D12GraphicsCommandList* list_ = nullptr;
    ID3D12Resource* color_ = nullptr; ID3D12Resource* resolved_ = nullptr; ID3D12Resource* depth_ = nullptr;
    ID3D12Resource* shadow_ = nullptr;
    D3D12_RESOURCE_STATES shadow_state_ = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    int shadow_size_ = 0;
    int samples_ = 1;
    D3D12_GPU_VIRTUAL_ADDRESS skin_va_ = 0;
    float scale_ = 1.f; bool scaled_ = false, scene_open_ = false, phase_ui_ = false, one_ms_ = false; int sw_ = 1, sh_ = 1; UINT blit_n_ = 0, blit_smp_ = 0;      // v24.1: RenderScale
    ID3D12Resource* final_ = nullptr; ID3D12Resource* depth_full_ = nullptr; ID3D12PipelineState* blit_pso_ = nullptr;
    int w_ = 1, h_ = 1, tw_ = 1, th_ = 1;
    TexDX white_;
    SlotDX slots_[kSlots];
    int slot_ = 0;
    std::vector<std::pair<UINT64, std::function<void()>>> garbage_;
    std::unordered_map<std::uint64_t, ID3D12Resource*> statics_;
    std::uint64_t next_static_ = 0;
    std::unordered_map<std::uint64_t, ID3D12PipelineState*> psos_;
    std::unordered_map<std::uint64_t, UINT> samplers_;
    std::string vendor_, adapter_name_, version_;
    int logged_ = 0;
};

}  // namespace

Backend* make_backend_d3d12() { return new D3D12Backend(); }

}  // namespace gfx

#else   // fora do Windows nao existe Direct3D 12
#include "gfx.h"
namespace gfx { Backend* make_backend_d3d12() { return nullptr; } }
#endif
