// v23.1: backend Vulkan da frente grafica (Windows, Linux e Android; Metal fica para depois).
// - libvulkan aberta na hora (vulkan-1.dll / libvulkan.so.1 / libvulkan.so): o jogo abre mesmo sem driver Vulkan e volta para o OpenGL;
// - cabecalhos oficiais em third_party/vulkan-headers (Apache-2.0); SPIR-V em vk_spirv.h (gerado de shaders_glsl.h);
// - o jogo desenha numa imagem PROPRIA (cor + profundidade, + MSAA resolvido a cada passada) que guarda o conteudo entre as execucoes
//   do quadro como o framebuffer do OpenGL; present() copia (blit) para a imagem da swapchain;
// - 3 "vagas" de execucao (cerca, comandos, buffers do quadro, conjunto de descritores 0): o processador grava a proxima enquanto a
//   placa desenha a anterior; o que sai de uso (texturas, buffers) so e destruido quando a placa termina (fila de lixo por numero);
// - a viewport tem altura negativa (VK_KHR_maintenance1 / Vulkan 1.1): o mesmo sentido de Y e de face do OpenGL;
// - passada de sombra: imagem de profundidade vista do sol, lida no shader com comparacao (sampler2DShadow).
#if defined(_WIN32)
#define VK_USE_PLATFORM_WIN32_KHR 1
#ifndef NOMINMAX
#define NOMINMAX   // v23.3: sem isso o windows.h do MSVC define as macros min/max e quebra std::min/std::max (erro C2589)
#endif
#include <windows.h>
#elif defined(__ANDROID__)
#define VK_USE_PLATFORM_ANDROID_KHR 1
#include <dlfcn.h>
#else
#define VK_USE_PLATFORM_XLIB_KHR 1
#include <X11/Xlib.h>
#include <dlfcn.h>
#endif
#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan.h>
#if !defined(_WIN32) && !defined(__ANDROID__)
// v23.6: superficie XCB (VK_KHR_xcb_surface) para os drivers que nao tem a Xlib (ex.: o SwiftShader do autoteste ASTC). A estrutura e a
// do vulkan_xcb.h (ABI estavel do Vulkan 1.0), declarada aqui para nao depender do libxcb-dev; a conexao vem do libX11-xcb (dlopen).
struct F3vXcbSurfaceCreateInfo { VkStructureType sType; const void* pNext; VkFlags flags; void* connection; uint32_t window; };
typedef VkResult(VKAPI_PTR* F3vPfnCreateXcbSurface)(VkInstance, const F3vXcbSurfaceCreateInfo*, const VkAllocationCallbacks*, VkSurfaceKHR*);
static constexpr VkStructureType kXcbSurfaceSType = static_cast<VkStructureType>(1000005000);   // VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "gfx.h"
#include "vk_spirv.h"

// {VK_STRUCTURE_TYPE_...} preenche so o sType: o resto fica zerado pela linguagem (e o jeito normal de usar a API do Vulkan)
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

namespace gfx {
namespace {

// ------------------------------------------------------------------------------------------------ funcoes (carregadas na hora)
#define VK_GLOBAL(X) X(vkCreateInstance) X(vkEnumerateInstanceExtensionProperties) X(vkEnumerateInstanceLayerProperties) X(vkEnumerateInstanceVersion)
#define VK_INSTANCE(X) X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceFeatures) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceFormatProperties) \
    X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) X(vkDestroySurfaceKHR) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)
#define VK_DEVICE(X) X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkQueuePresentKHR) \
    X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) \
    X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) \
    X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkUnmapMemory) \
    X(vkCreateSampler) X(vkDestroySampler) X(vkCreateRenderPass) X(vkDestroyRenderPass) X(vkCreateFramebuffer) X(vkDestroyFramebuffer) \
    X(vkCreateShaderModule) X(vkDestroyShaderModule) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) \
    X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) X(vkCreatePipelineCache) X(vkDestroyPipelineCache) \
    X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) \
    X(vkAllocateDescriptorSets) X(vkFreeDescriptorSets) X(vkUpdateDescriptorSets) \
    X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkFreeCommandBuffers) X(vkResetCommandBuffer) \
    X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) X(vkResetFences) X(vkGetFenceStatus) \
    X(vkCreateSemaphore) X(vkDestroySemaphore) \
    X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers) \
    X(vkCmdBindIndexBuffer) X(vkCmdDrawIndexed) X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetDepthBias) X(vkCmdClearAttachments) \
    X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdCopyBuffer) X(vkCmdBlitImage) X(vkCmdSetLineWidth) X(vkCmdDraw) X(vkCmdPushConstants) X(vkCmdClearColorImage)
#define VK_DECL(n) PFN_##n n = nullptr;
struct Vk { VK_GLOBAL(VK_DECL) VK_INSTANCE(VK_DECL) VK_DEVICE(VK_DECL)
#if defined(_WIN32)
    PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR = nullptr;
#elif defined(__ANDROID__)
    PFN_vkCreateAndroidSurfaceKHR vkCreateAndroidSurfaceKHR = nullptr;
#else
    PFN_vkCreateXlibSurfaceKHR vkCreateXlibSurfaceKHR = nullptr;
    F3vPfnCreateXcbSurface vkCreateXcbSurfaceKHR = nullptr;   // v23.6
#endif
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
};
#undef VK_DECL

const char* vk_result(VkResult r) {
    switch (r) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
        case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
        default: { static char b[32]; std::snprintf(b, sizeof b, "VkResult %d", static_cast<int>(r)); return b; }
    }
}

VkBlendFactor vk_blend(int f) {
    static const VkBlendFactor t[] = {VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
                                      VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_COLOR,
                                      VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA};
    return f >= 0 && f < 10 ? t[f] : VK_BLEND_FACTOR_ONE;
}
VkCompareOp vk_cmp(int f) {
    static const VkCompareOp t[] = {VK_COMPARE_OP_LESS, VK_COMPARE_OP_LESS_OR_EQUAL, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_ALWAYS,
                                    VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_NEVER, VK_COMPARE_OP_NOT_EQUAL};
    return f >= 0 && f < 8 ? t[f] : VK_COMPARE_OP_LESS;
}

struct Buf { VkBuffer b = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE; VkDeviceSize size = 0; void* map = nullptr; };
struct Img { VkImage i = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE; VkImageView v = VK_NULL_HANDLE; };

struct TexVK {
    Img img;
    int w = 0, h = 0, levels = 1, max_level = -1;
    int format = TF_RGBA8;                    // v23.3
    bool initialized = false;                 // ja saiu de VK_IMAGE_LAYOUT_UNDEFINED
    VkDescriptorSet set = VK_NULL_HANDLE; VkDescriptorPool set_pool = VK_NULL_HANDLE;   // v24: pools pequenos, criados quando precisa
    std::uint64_t sampler_key = ~0ull;
};

struct Slot {
    VkFence fence = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    std::uint64_t serial = 0;
    Buf vb, ib, ubo, fubo, sbo, staging;
    VkDescriptorSet set0 = VK_NULL_HANDLE;
};

constexpr int kSlots = 3;

class VkBackend : public Backend {
public:
    ~VkBackend() override { shutdown(); }

    bool init(const InitParams& p, std::string& err) override {
        P_ = p;
        w_ = std::max(1, p.width); h_ = std::max(1, p.height);
        if (!load_library(err)) return false;
        if (!create_instance(err)) return false;
        if (!create_surface(err)) return false;
        if (!pick_device(err)) return false;
        if (!create_device(err)) return false;
        if (!create_common(err)) return false;
        if (!create_swapchain(err)) return false;
        if (!create_targets(err)) return false;
        if (!ensure_shadow(16, err)) return false;
        ok_ = true;
        return true;
    }
    void shutdown() override {
        if (!vk.vkDestroyInstance) return;
        if (dev_) {
            vk.vkDeviceWaitIdle(dev_);
            collect(~0ull);
            for (auto& kv : statics_) free_buf(kv.second);
            statics_.clear();
            for (auto& kv : pipes_) vk.vkDestroyPipeline(dev_, kv.second, nullptr);
            pipes_.clear();
            for (auto& kv : samplers_) vk.vkDestroySampler(dev_, kv.second, nullptr);
            samplers_.clear();
            destroy_targets();
            destroy_swapchain();
            destroy_shadow();
            free_img(white_.img);
            for (Slot& s : slots_) {
                free_buf(s.vb); free_buf(s.ib); free_buf(s.ubo); free_buf(s.fubo); free_buf(s.sbo); free_buf(s.staging);
                if (s.fence) vk.vkDestroyFence(dev_, s.fence, nullptr);
            }
            for (int i = 0; i < 2; ++i) {
                if (pfence_[i]) vk.vkDestroyFence(dev_, pfence_[i], nullptr);
                if (acquire_sem_[i]) vk.vkDestroySemaphore(dev_, acquire_sem_[i], nullptr);
            }
            if (shadow_sampler_) vk.vkDestroySampler(dev_, shadow_sampler_, nullptr);
            for (VkDescriptorPool p : tex_pools_) vk.vkDestroyDescriptorPool(dev_, p, nullptr);
            tex_pools_.clear();
            if (desc_pool_) vk.vkDestroyDescriptorPool(dev_, desc_pool_, nullptr);
            if (present_layout_) vk.vkDestroyPipelineLayout(dev_, present_layout_, nullptr);
            if (layout_) vk.vkDestroyPipelineLayout(dev_, layout_, nullptr);
            if (set0_layout_) vk.vkDestroyDescriptorSetLayout(dev_, set0_layout_, nullptr);
            if (tex_layout_) vk.vkDestroyDescriptorSetLayout(dev_, tex_layout_, nullptr);
            for (VkShaderModule m : {kvs_, ksvs_, vs_, fs_, fs_fixed_, fs_ui_, svs_, sfs_, pvs_, pfs_}) if (m) vk.vkDestroyShaderModule(dev_, m, nullptr);
            for (auto& a : rp_) for (auto& b : a) for (VkRenderPass& r : b) if (r) { vk.vkDestroyRenderPass(dev_, r, nullptr); r = VK_NULL_HANDLE; }
            if (rp_shadow_) vk.vkDestroyRenderPass(dev_, rp_shadow_, nullptr);
            if (cache_) vk.vkDestroyPipelineCache(dev_, cache_, nullptr);
            if (pool_) vk.vkDestroyCommandPool(dev_, pool_, nullptr);
            vk.vkDestroyDevice(dev_, nullptr);
            dev_ = VK_NULL_HANDLE;
        }
        if (surface_ && inst_) vk.vkDestroySurfaceKHR(inst_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
        if (inst_) vk.vkDestroyInstance(inst_, nullptr);
        inst_ = VK_NULL_HANDLE;
        vk.vkDestroyInstance = nullptr;
#if defined(_WIN32)
        if (lib_) FreeLibrary(static_cast<HMODULE>(lib_));
#else
        if (lib_) dlclose(lib_);
#endif
        lib_ = nullptr;
        ok_ = false;
    }

    void resize(int w, int h) override {
        if (w <= 0 || h <= 0) return;
        if (w != w_ || h != h_) { w_ = w; h_ = h; need_recreate_ = true; }
    }

    void create_texture(Texture& t) override {
        TexVK* x = new TexVK;
        t.backend_data = x;
        x->w = std::max(1, t.w); x->h = std::max(1, t.h); x->levels = std::max(1, t.levels);
        const VkFormat vf = t.format == TF_BC1 ? VK_FORMAT_BC1_RGBA_UNORM_BLOCK : t.format == TF_BC3 ? VK_FORMAT_BC3_UNORM_BLOCK :
                            t.format == TF_ASTC4x4 ? VK_FORMAT_ASTC_4x4_UNORM_BLOCK : VK_FORMAT_R8G8B8A8_UNORM;   // v23.3
        x->format = t.format;
        if (!make_image(x->img, static_cast<std::uint32_t>(x->w), static_cast<std::uint32_t>(x->h), static_cast<std::uint32_t>(x->levels), vf,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) {
            x->img = Img{};
        }
        t.params_dirty = true;
    }
    void destroy_texture(Texture& t) override {
        TexVK* x = static_cast<TexVK*>(t.backend_data);
        t.backend_data = nullptr;
        if (!x) return;
        Img im = x->img;
        VkDescriptorSet set = x->set; VkDescriptorPool sp = x->set_pool;
        delete x;
        later([this, im, set, sp]() mutable { if (set) vk.vkFreeDescriptorSets(dev_, sp, 1, &set); free_img(im); });
    }
    std::uint64_t create_static(const void* data, std::size_t bytes, bool index) override {
        if (!ok_ || !bytes) return 0;
        Buf b;
        const VkBufferUsageFlags use = (index ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT : VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (!make_buf(b, bytes, use, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            if (!make_buf(b, bytes, use, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) return 0;
            std::memcpy(b.map, data, bytes);
        } else {
            Buf st;
            if (!make_buf(st, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) { free_buf(b); return 0; }
            std::memcpy(st.map, data, bytes);
            one_shot([&](VkCommandBuffer c) { VkBufferCopy r{0, 0, bytes}; vk.vkCmdCopyBuffer(c, st.b, b.b, 1, &r); });
            free_buf(st);
        }
        const std::uint64_t h = ++next_static_;
        statics_[h] = b;
        return h;
    }
    void destroy_static(std::uint64_t h) override {
        auto it = statics_.find(h);
        if (it == statics_.end()) return;
        Buf b = it->second;
        statics_.erase(it);
        later([this, b]() mutable { free_buf(b); });
    }

    void execute(Frame& f, std::vector<Texture*>& texs) override {
        if (!ok_) return;
        if (!surface_ready()) return;
        Slot& s = slots_[slot_];
        slot_ = (slot_ + 1) % kSlots;
        wait_slot(s);
        step("gravando os comandos", f);                            // v24: se o driver fechar o app, a ultima linha do log diz onde
        std::unordered_map<std::uint32_t, Texture*> by;
        by.reserve(texs.size() * 2);
        for (Texture* t : texs) by[t->id] = t;

        // ---- dados do quadro nos buffers da vaga
        const std::size_t vbytes = std::max<std::size_t>(64, f.verts.size() * sizeof(Vtx));
        const std::size_t ibytes = std::max<std::size_t>(64, f.indices.size() * 4);
        const std::size_t stride = ubo_stride_;
        const std::size_t ubytes = std::max<std::size_t>(stride, f.draws.size() * stride);
        std::size_t sbytes = 0;
        for (const TexUpload& u : f.uploads) sbytes += (u.rgba.size() + 15) & ~static_cast<std::size_t>(15);
        if (!grow(s.vb, vbytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) || !grow(s.ib, ibytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT) ||
            !grow(s.ubo, ubytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) || !grow(s.fubo, sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) ||
            !grow(s.sbo, std::max<std::size_t>(1, f.skins.size()) * kSkinStride, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) ||
            (sbytes && !grow(s.staging, sbytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT))) { log_once("Vulkan: sem memoria para os buffers do quadro"); return; }
        if (!f.verts.empty()) std::memcpy(s.vb.map, f.verts.data(), f.verts.size() * sizeof(Vtx));
        if (!f.indices.empty()) std::memcpy(s.ib.map, f.indices.data(), f.indices.size() * 4);
        for (std::size_t i = 0; i < f.draws.size(); ++i) std::memcpy(static_cast<std::uint8_t*>(s.ubo.map) + i * stride, &f.draws[i], sizeof(DrawUniforms));
        std::memcpy(s.fubo.map, &f.light, sizeof(FrameUniforms));
        for (std::size_t i = 0; i < f.skins.size(); ++i) std::memcpy(static_cast<std::uint8_t*>(s.sbo.map) + i * kSkinStride, &f.skins[i], sizeof(SkinBlock));      // v24.1

        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkResetCommandBuffer(s.cmd, 0);
        vk.vkBeginCommandBuffer(s.cmd, &bi);
        VkCommandBuffer c = s.cmd;

        // ---- texturas: subidas e imagens novas
        std::size_t soff = 0;
        std::vector<TexVK*> touched;
        for (const TexUpload& u : f.uploads) {
            auto it = by.find(u.tex);
            if (it == by.end() || !it->second->backend_data) continue;
            Texture& t = *it->second;
            TexVK& x = *static_cast<TexVK*>(t.backend_data);
            if (!x.img.i || u.level >= x.levels) continue;
            const int lw = std::max(1, x.w >> u.level), lh = std::max(1, x.h >> u.level);
            if (u.format != x.format || u.x < 0 || u.y < 0 || u.x + u.w > lw || u.y + u.h > lh || u.rgba.size() < tex_format_bytes(u.format, u.w, u.h)) continue;
            std::memcpy(static_cast<std::uint8_t*>(s.staging.map) + soff, u.rgba.data(), tex_format_bytes(u.format, u.w, u.h));   // (comprimida: blocos 4x4 ja prontos)
            if (std::find(touched.begin(), touched.end(), &x) == touched.end()) {
                to_transfer(c, x);
                touched.push_back(&x);
            }
            VkBufferImageCopy r{};
            r.bufferOffset = soff;
            r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(u.level), 0, 1};
            r.imageOffset = {u.x, u.y, 0};
            r.imageExtent = {static_cast<std::uint32_t>(u.w), static_cast<std::uint32_t>(u.h), 1};
            vk.vkCmdCopyBufferToImage(c, s.staging.b, x.img.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
            soff += (u.rgba.size() + 15) & ~static_cast<std::size_t>(15);
            if (u.full && u.level > x.max_level) { x.max_level = u.level; t.params_dirty = true; }
        }
        for (TexVK* x : touched) to_shader_read(c, *x, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        for (Texture* t : texs) {
            TexVK* x = static_cast<TexVK*>(t->backend_data);
            if (!x || !x->img.i) continue;
            if (!x->initialized) to_shader_read(c, *x, VK_IMAGE_LAYOUT_UNDEFINED);   // criada e ainda sem dados: le preto
            if (t->params_dirty || !x->set) update_tex_set(*t, *x);
        }

        // ---- conjunto 0 desta vaga (uniformes + sombra)
        std::string serr;
        if (f.shadows && !ensure_shadow(std::clamp(f.shadow_size, 256, 8192), serr)) log_once(("Vulkan: sombra: " + serr).c_str());
        write_set0(s);

        // ---- passada de sombra
        if (f.shadows && shadow_.img.i) {
            VkClearValue cv{}; cv.depthStencil = {1.f, 0};
            VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            rb.renderPass = rp_shadow_; rb.framebuffer = shadow_fb_;
            rb.renderArea = {{0, 0}, {static_cast<std::uint32_t>(shadow_size_), static_cast<std::uint32_t>(shadow_size_)}};
            rb.clearValueCount = 1; rb.pClearValues = &cv;
            vk.vkCmdBeginRenderPass(c, &rb, VK_SUBPASS_CONTENTS_INLINE);
            VkViewport vp{0, 0, static_cast<float>(shadow_size_), static_cast<float>(shadow_size_), 0.f, 1.f};
            VkRect2D sc{{0, 0}, {static_cast<std::uint32_t>(shadow_size_), static_cast<std::uint32_t>(shadow_size_)}};
            vk.vkCmdSetViewport(c, 0, 1, &vp);
            vk.vkCmdSetScissor(c, 0, 1, &sc);
            vk.vkCmdSetDepthBias(c, 2.f, 0.f, 4.f);
            DrawState ds;
            for (const Cmd& cm : f.cmds) {
                if (cm.type != CMD_DRAW || !cm.casts_shadow || cm.key.topology != 0) continue;
                PipeKey k{};
                k.depth_test = 1; k.depth_write = 1; k.depth_func = 1; k.offset = 1; k.color_write = 0; k.atest = cm.key.atest; k.skin = cm.key.skin;
                draw(c, s, cm, k, 2, by, ds);
            }
            vk.vkCmdEndRenderPass(c);
        }

        // ---- passada normal
        // v24: (1) a cena 3D pode ser desenhada menor (RenderScale) e a interface sempre na resolucao da tela: no primeiro desenho de
        // interface do quadro a cena e ampliada para a imagem final e o resto continua nela. (2) nas GPUs de ladrilhos (celulares) cada
        // "carregar" e "guardar" de uma imagem inteira custa caro: a primeira passada do quadro limpa em vez de carregar, e a ultima nao
        // guarda a cor MSAA nem a profundidade (ninguem le depois).
        if (f.first) { phase_ui_ = false; scene_open_ = full_open_ = false; }
        std::size_t split = f.cmds.size();                          // primeiro comando que vai para a imagem final
        if (!scaled_ || phase_ui_) split = scaled_ ? 0 : f.cmds.size();
        else for (std::size_t i = 0; i < f.cmds.size(); ++i) if (f.cmds[i].type == CMD_DRAW && (f.cmds[i].kind == KIND_UI || f.cmds[i].kind == KIND_OVERLAY)) { split = i; break; }
        if (scaled_ && !phase_ui_ && split < f.cmds.size() && !scene_open_) {
            bool any = false; for (std::size_t i = 0; i < split; ++i) any |= f.cmds[i].type == CMD_DRAW;
            if (!any) split = 0;                                    // quadro so de interface (menus 2D, Tactics): direto na imagem final
        }
        if (!scaled_) pass(c, s, f, 0, f.cmds.size(), SCENE, by, f.last);
        else {
            if (split > 0) { pass(c, s, f, 0, split, SCENE, by, f.last || split < f.cmds.size()); scene_open_ = true; }
            if ((split < f.cmds.size() || f.last) && !phase_ui_) {
                phase_ui_ = true;
                if (scene_open_) { upscale(c); full_open_ = true; full_depth_new_ = true; }
            }
            if (split < f.cmds.size()) pass(c, s, f, split, f.cmds.size(), FULL, by, f.last);
        }
        step("comandos gravados; enviando", f);
        vk.vkEndCommandBuffer(c);
        s.serial = ++serial_;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1; si.pCommandBuffers = &c;
        vk.vkResetFences(dev_, 1, &s.fence);
        const VkResult r = vk.vkQueueSubmit(queue_, 1, &si, s.fence);
        if (r != VK_SUCCESS) { log_once((std::string("Vulkan: vkQueueSubmit: ") + vk_result(r)).c_str()); if (r == VK_ERROR_DEVICE_LOST) ok_ = false; }
        note_pipelines(pipes_.size());
        step("enviado", f);
    }
    // v24: marcos dos 3 primeiros quadros no log
    void step(const char* what, const Frame& f) {
        if (trace_ >= 3) return;
        char t[160]; std::snprintf(t, sizeof t, "Vulkan: quadro %d: %s (%zu comandos, %zu texturas para subir, %zu pipelines)", trace_ + 1, what, f.cmds.size(), f.uploads.size(), pipes_.size()); log_line(t);
    }

    bool read_pixels(int x, int y, int w, int h, std::uint8_t* rgba) override {
        if (!ok_ || w <= 0 || h <= 0) return false;
        vk.vkDeviceWaitIdle(dev_);
        collect(serial_);
        if (scaled_ && scene_open_ && !phase_ui_) one_shot([&](VkCommandBuffer c) { upscale(c); });   // v24: foto da cena antes da interface
        x = std::clamp(x, 0, tw_ - 1); y = std::clamp(y, 0, th_ - 1);
        w = std::min(w, tw_ - x); h = std::min(h, th_ - y);
        const std::size_t bytes = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4;
        Buf rb;
        if (!make_buf(rb, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) return false;
        VkImage src = resolved_.i;
        one_shot([&](VkCommandBuffer c) {
            barrier(c, src, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy r{};
            r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            r.imageOffset = {x, th_ - y - h, 0};                   // GL: linha de baixo; a imagem do Vulkan tem a linha 0 em cima
            r.imageExtent = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 1};
            vk.vkCmdCopyImageToBuffer(c, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.b, 1, &r);
            barrier(c, src, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        });
        const std::uint8_t* p = static_cast<const std::uint8_t*>(rb.map);
        const std::size_t row = static_cast<std::size_t>(w) * 4;
        for (int r = 0; r < h; ++r) std::memcpy(rgba + static_cast<std::size_t>(r) * row, p + static_cast<std::size_t>(h - 1 - r) * row, row);
        free_buf(rb);
        return true;
    }

    enum Target { SCENE = 0, FULL = 1 };
    // uma passada de desenho com os comandos [i0, i1) num dos alvos; done = ninguem mais le a profundidade / a cor MSAA depois dela
    void pass(VkCommandBuffer c, Slot& s, const Frame& f, std::size_t i0, std::size_t i1, Target tg, const std::unordered_map<std::uint32_t, Texture*>& by, bool done) {
        const int tw = tg == SCENE ? sw_ : tw_, th = tg == SCENE ? sh_ : th_;
        bool& open = tg == SCENE ? scene_open_ : full_open_;
        VkClearValue cv[2]{}; cv[1].depthStencil = {1.f, 0}; cv[0].color = {{0, 0, 0, 1}};
        int load = 0;                                               // 0 carrega tudo, 1 limpa tudo, 2 carrega a cor e limpa a profundidade
        if (!open) {
            load = 1;
            if (i0 < i1) { const Cmd& k = f.cmds[i0]; if (k.type == CMD_CLEAR && k.clear_color && !k.scissor_on) { std::memcpy(cv[0].color.float32, k.clear_rgba, 16); if (k.clear_depth) ++i0; } }
        } else if (tg == FULL && full_depth_new_) load = 2;
        open = true; if (tg == FULL) full_depth_new_ = false;
        VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rb.renderPass = rp_[ms_of(tg)][load][done ? 1 : 0]; rb.framebuffer = tg == SCENE ? scene_fb_ : full_fb_;
        rb.renderArea = {{0, 0}, {static_cast<std::uint32_t>(tw), static_cast<std::uint32_t>(th)}};
        rb.clearValueCount = 2; rb.pClearValues = cv;
        vk.vkCmdBeginRenderPass(c, &rb, VK_SUBPASS_CONTENTS_INLINE);
        DrawState ds;
        const float kx = static_cast<float>(tw) / static_cast<float>(tw_), ky = static_cast<float>(th) / static_cast<float>(th_);
        int vp_cur[4] = {-1, -1, -1, -1}, sc_cur[4] = {-1, -1, -1, -1};
        for (std::size_t i = i0; i < i1; ++i) {
            const Cmd& cm = f.cmds[i];
            if (cm.type == CMD_DRAW && !cm.main) continue;           // so sombra
            if (std::memcmp(vp_cur, cm.viewport, sizeof vp_cur) != 0) {   // viewport do GL (origem embaixo) -> Vulkan com altura negativa
                std::memcpy(vp_cur, cm.viewport, sizeof vp_cur);
                VkViewport vp{static_cast<float>(cm.viewport[0]) * kx, static_cast<float>(th_ - cm.viewport[1]) * ky, std::max(1.f, static_cast<float>(cm.viewport[2]) * kx),
                              -std::max(1.f, static_cast<float>(cm.viewport[3]) * ky), 0.f, 1.f};
                vk.vkCmdSetViewport(c, 0, 1, &vp);
            }
            int sr[4];
            if (cm.scissor_on) std::memcpy(sr, cm.scissor, sizeof sr); else { sr[0] = 0; sr[1] = 0; sr[2] = tw_; sr[3] = th_; }
            const VkRect2D* rc = rect(sr, tw, th);
            if (std::memcmp(sc_cur, sr, sizeof sr) != 0) { std::memcpy(sc_cur, sr, sizeof sr); vk.vkCmdSetScissor(c, 0, 1, rc); }
            if (cm.type == CMD_CLEAR) {
                VkClearAttachment at[2]; std::uint32_t n = 0;
                if (cm.clear_color) { at[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; at[n].colorAttachment = 0; std::memcpy(at[n].clearValue.color.float32, cm.clear_rgba, 16); ++n; }
                if (cm.clear_depth) { at[n].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT; at[n].colorAttachment = 0; at[n].clearValue.depthStencil = {1.f, 0}; ++n; }
                if (!n) continue;
                VkClearRect cr{*rc, 0, 1};
                if (cr.rect.extent.width && cr.rect.extent.height) vk.vkCmdClearAttachments(c, n, at, 1, &cr);
                continue;
            }
            if (cm.key.offset) vk.vkCmdSetDepthBias(c, cm.depth_bias[1], 0.f, cm.depth_bias[0]);
            draw(c, s, cm, cm.key, ms_of(tg), by, ds);
        }
        vk.vkCmdEndRenderPass(c);
    }
    int ms_of(Target t) const { return t == SCENE && samples_ > 1 ? 1 : 0; }
    // a cena menor vira a imagem final (R8G8B8A8_UNORM: a especificacao garante a copia com filtro)
    void upscale(VkCommandBuffer c) {
        barrier(c, scene_res_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        barrier(c, resolved_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit bl{};
        bl.srcSubresource = bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        bl.srcOffsets[1] = {sw_, sh_, 1}; bl.dstOffsets[1] = {tw_, th_, 1};
        vk.vkCmdBlitImage(c, scene_res_.i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, resolved_.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
        barrier(c, scene_res_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        barrier(c, resolved_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    }
    void set_render_scale(float v) override { if (std::fabs(v - scale_) > 0.004f) { scale_ = v; retarget_ = true; need_recreate_ = true; } }
    float render_scale() const override { return scale_; }
    int max_msaa() const override { return max_samples_; }
    std::string driver() const override { return driver_; }

    void present() override {
        if (!ok_) return;
        if (!surface_ready() || !swapchain_) return;
        const int k = pslot_;
        pslot_ = (pslot_ + 1) % 2;
        vk.vkWaitForFences(dev_, 1, &pfence_[k], VK_TRUE, UINT64_MAX);
        std::uint32_t idx = 0;
        VkResult r = vk.vkAcquireNextImageKHR(dev_, swapchain_, UINT64_MAX, acquire_sem_[k], VK_NULL_HANDLE, &idx);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) { need_recreate_ = true; return; }
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { log_once((std::string("Vulkan: vkAcquireNextImageKHR: ") + vk_result(r)).c_str()); return; }
        VkCommandBuffer c = pcmd_[k];
        vk.vkResetCommandBuffer(c, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(c, &bi);
        if (present_draw_) {                                        // v24: triangulo de tela cheia
            barrier(c, resolved_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            rb.renderPass = rp_present_; rb.framebuffer = swap_fb_[idx]; rb.renderArea = {{0, 0}, sw_extent_};
            vk.vkCmdBeginRenderPass(c, &rb, VK_SUBPASS_CONTENTS_INLINE);
            const VkViewport vp{0, 0, static_cast<float>(sw_extent_.width), static_cast<float>(sw_extent_.height), 0, 1}; const VkRect2D sc{{0, 0}, sw_extent_};
            vk.vkCmdSetViewport(c, 0, 1, &vp); vk.vkCmdSetScissor(c, 0, 1, &sc);
            vk.vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, present_pipe_);
            vk.vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, present_layout_, 0, 1, &final_tex_.set, 0, nullptr);
            vk.vkCmdPushConstants(c, present_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, 16, rot_);
            vk.vkCmdDraw(c, 3, 1, 0, 0);
            vk.vkCmdEndRenderPass(c);
            barrier(c, resolved_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        } else {
        VkImage dst = swap_images_[idx];
        barrier(c, resolved_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        barrier(c, dst, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit bl{};
        bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        bl.srcOffsets[1] = {tw_, th_, 1};
        bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        bl.dstOffsets[1] = {static_cast<std::int32_t>(sw_extent_.width), static_cast<std::int32_t>(sw_extent_.height), 1};
        vk.vkCmdBlitImage(c, resolved_.i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl,
                          (static_cast<int>(sw_extent_.width) == tw_ && static_cast<int>(sw_extent_.height) == th_) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
        barrier(c, dst, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
        barrier(c, resolved_.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        }
        vk.vkEndCommandBuffer(c);
        VkPipelineStageFlags wst = present_draw_ ? VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.waitSemaphoreCount = 1; si.pWaitSemaphores = &acquire_sem_[k]; si.pWaitDstStageMask = &wst;
        si.commandBufferCount = 1; si.pCommandBuffers = &c;
        si.signalSemaphoreCount = 1; si.pSignalSemaphores = &render_sem_[idx];
        vk.vkResetFences(dev_, 1, &pfence_[k]);
        r = vk.vkQueueSubmit(queue_, 1, &si, pfence_[k]);
        if (r != VK_SUCCESS) { log_once((std::string("Vulkan: vkQueueSubmit (present): ") + vk_result(r)).c_str()); return; }
        ++serial_;
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &render_sem_[idx];
        pi.swapchainCount = 1; pi.pSwapchains = &swapchain_; pi.pImageIndices = &idx;
        r = vk.vkQueuePresentKHR(queue_, &pi);
        if (trace_ < 3) { ++trace_; char t[96]; std::snprintf(t, sizeof t, "Vulkan: quadro %d: na tela (%s)", trace_, vk_result(r)); log_line(t); }
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) need_recreate_ = true;
        else if (r != VK_SUCCESS) log_once((std::string("Vulkan: vkQueuePresentKHR: ") + vk_result(r)).c_str());
        // o que saiu de uso ate a vaga mais antiga ainda em voo
        std::uint64_t done = serial_;
        for (const Slot& s : slots_) if (s.serial && vk.vkGetFenceStatus(dev_, s.fence) != VK_SUCCESS) done = std::min(done, s.serial - 1);
        collect(done);
    }
    void set_vsync(bool on) override { if (vsync_ != on) { vsync_ = on; need_recreate_ = true; } }
    float max_anisotropy() const override { return aniso_; }
    int msaa() const override { return samples_ > 1 ? samples_ : 0; }
    std::string info() const override { return vendor_ + " | " + devname_ + " | " + version_ + (validation_on_ ? " | camada de validacao LIGADA" : ""); }
    const char* name() const override { return name_.c_str(); }
    bool supports_shadows() const override { return true; }
    bool supports_format(int fmt) const override { return fmt == TF_RGBA8 || (fmt == TF_BC1 && bc1_) || (fmt == TF_BC3 && bc3_) || (fmt == TF_ASTC4x4 && astc_); }

private:
    // ------------------------------------------------------------------------------------------------ carga
    bool load_library(std::string& err) {
#if defined(_WIN32)
        HMODULE m = LoadLibraryA("vulkan-1.dll");
        lib_ = m;
        if (!m) { err = "vulkan-1.dll nao encontrada (driver de video sem Vulkan)"; return false; }
        vk.vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(m, "vkGetInstanceProcAddr")));
#else
#if defined(__ANDROID__)
        const char* names[] = {"libvulkan.so"};
#else
        const char* names[] = {"libvulkan.so.1", "libvulkan.so"};
#endif
        for (const char* n : names) if ((lib_ = dlopen(n, RTLD_NOW | RTLD_LOCAL)) != nullptr) break;
        if (!lib_) { err = "libvulkan nao encontrada (instale o driver Vulkan: mesa-vulkan-drivers / o da placa)"; return false; }
        vk.vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib_, "vkGetInstanceProcAddr"));
#endif
        if (!vk.vkGetInstanceProcAddr) { err = "libvulkan sem vkGetInstanceProcAddr"; return false; }
#define VK_LOAD_G(n) vk.n = reinterpret_cast<PFN_##n>(vk.vkGetInstanceProcAddr(VK_NULL_HANDLE, #n));
        VK_GLOBAL(VK_LOAD_G)
#undef VK_LOAD_G
        if (!vk.vkCreateInstance || !vk.vkEnumerateInstanceExtensionProperties) { err = "libvulkan incompleta"; return false; }
        return true;
    }
    bool has_inst_ext(const std::vector<VkExtensionProperties>& v, const char* n) {
        for (const auto& e : v) if (!std::strcmp(e.extensionName, n)) return true;
        return false;
    }
    bool create_instance(std::string& err) {
        std::uint32_t n = 0;
        vk.vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> ex(n);
        vk.vkEnumerateInstanceExtensionProperties(nullptr, &n, ex.data());
        std::vector<const char*> want = {VK_KHR_SURFACE_EXTENSION_NAME};
#if defined(_WIN32)
        want.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#elif defined(__ANDROID__)
        want.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#else
        // v23.6: Xlib se houver; senao XCB (a mesma janela X11 por baixo)
        if (has_inst_ext(ex, VK_KHR_XLIB_SURFACE_EXTENSION_NAME)) want.push_back(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
        else if (has_inst_ext(ex, "VK_KHR_xcb_surface")) { want.push_back("VK_KHR_xcb_surface"); use_xcb_ = true; }
        else { err = "o Vulkan desta maquina nao tem VK_KHR_xlib_surface nem VK_KHR_xcb_surface"; return false; }
#endif
        for (const char* w : want) if (!has_inst_ext(ex, w)) { err = std::string("o Vulkan desta maquina nao tem ") + w; return false; }
        std::uint32_t api = VK_API_VERSION_1_0;
        if (vk.vkEnumerateInstanceVersion) vk.vkEnumerateInstanceVersion(&api);
        if (std::getenv("F3VB_VK10")) api = VK_API_VERSION_1_0;
        inst_api_ = api;
        VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        ai.pApplicationName = "F3VB"; ai.applicationVersion = VK_MAKE_VERSION(0, 23, 1);
        ai.pEngineName = "F3VB Engine"; ai.engineVersion = VK_MAKE_VERSION(0, 23, 1);
        ai.apiVersion = api >= VK_API_VERSION_1_1 ? VK_API_VERSION_1_1 : VK_API_VERSION_1_0;
        std::vector<const char*> layers;
        if (P_.validation && vk.vkEnumerateInstanceLayerProperties) {
            std::uint32_t ln = 0; vk.vkEnumerateInstanceLayerProperties(&ln, nullptr);
            std::vector<VkLayerProperties> lp(ln); vk.vkEnumerateInstanceLayerProperties(&ln, lp.data());
            for (const auto& l : lp) if (!std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) layers.push_back("VK_LAYER_KHRONOS_validation");
        }
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &ai;
        ci.enabledExtensionCount = static_cast<std::uint32_t>(want.size()); ci.ppEnabledExtensionNames = want.data();
        ci.enabledLayerCount = static_cast<std::uint32_t>(layers.size()); ci.ppEnabledLayerNames = layers.data();
        VkResult r = vk.vkCreateInstance(&ci, nullptr, &inst_);
        if (r != VK_SUCCESS) { err = std::string("vkCreateInstance: ") + vk_result(r); return false; }
        validation_on_ = !layers.empty();
#define VK_LOAD_I(n) vk.n = reinterpret_cast<PFN_##n>(vk.vkGetInstanceProcAddr(inst_, #n));
        VK_INSTANCE(VK_LOAD_I)
#if defined(_WIN32)
        VK_LOAD_I(vkCreateWin32SurfaceKHR)
#elif defined(__ANDROID__)
        VK_LOAD_I(vkCreateAndroidSurfaceKHR)
#else
        VK_LOAD_I(vkCreateXlibSurfaceKHR)
        vk.vkCreateXcbSurfaceKHR = reinterpret_cast<F3vPfnCreateXcbSurface>(vk.vkGetInstanceProcAddr(inst_, "vkCreateXcbSurfaceKHR"));
#endif
#undef VK_LOAD_I
        if (!vk.vkCreateDevice || !vk.vkGetPhysicalDeviceSurfaceSupportKHR) { err = "Vulkan: funcoes da instancia faltando"; return false; }
        return true;
    }
    bool create_surface(std::string& err) {
        VkResult r = VK_ERROR_INITIALIZATION_FAILED;
#if defined(_WIN32)
        VkWin32SurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        ci.hinstance = static_cast<HINSTANCE>(P_.hinstance); ci.hwnd = static_cast<HWND>(P_.hwnd);
        if (vk.vkCreateWin32SurfaceKHR) r = vk.vkCreateWin32SurfaceKHR(inst_, &ci, nullptr, &surface_);
#elif defined(__ANDROID__)
        void* win = P_.android_window_now ? P_.android_window_now() : P_.android_window;
        if (!win) { err = "sem janela do Android"; return false; }
        VkAndroidSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
        ci.window = static_cast<ANativeWindow*>(win);
        if (vk.vkCreateAndroidSurfaceKHR) r = vk.vkCreateAndroidSurfaceKHR(inst_, &ci, nullptr, &surface_);
        android_gen_ = P_.android_window_gen ? P_.android_window_gen() : 0;
#else
        if (use_xcb_) {
            void* lib = dlopen("libX11-xcb.so.1", RTLD_NOW | RTLD_LOCAL);
            using GetConn = void* (*)(Display*);
            GetConn get = lib ? reinterpret_cast<GetConn>(dlsym(lib, "XGetXCBConnection")) : nullptr;
            if (!get) { err = "superficie XCB: libX11-xcb.so.1 nao encontrada"; return false; }
            F3vXcbSurfaceCreateInfo ci{kXcbSurfaceSType, nullptr, 0, get(static_cast<Display*>(P_.x11_display)), static_cast<std::uint32_t>(P_.x11_window)};
            if (vk.vkCreateXcbSurfaceKHR && ci.connection && ci.window) r = vk.vkCreateXcbSurfaceKHR(inst_, &ci, nullptr, &surface_);
            log_line("Vulkan: superficie XCB (o driver nao tem a Xlib)");
        } else {
            VkXlibSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
            ci.dpy = static_cast<Display*>(P_.x11_display); ci.window = static_cast<Window>(P_.x11_window);
            if (vk.vkCreateXlibSurfaceKHR && ci.dpy && ci.window) r = vk.vkCreateXlibSurfaceKHR(inst_, &ci, nullptr, &surface_);
        }
#endif
        if (r != VK_SUCCESS) { err = std::string("superficie Vulkan da janela: ") + vk_result(r); return false; }
        return true;
    }
    bool pick_device(std::string& err) {
        std::uint32_t n = 0;
        vk.vkEnumeratePhysicalDevices(inst_, &n, nullptr);
        std::vector<VkPhysicalDevice> v(n);
        vk.vkEnumeratePhysicalDevices(inst_, &n, v.data());
        int best = -1;
        for (VkPhysicalDevice d : v) {
            VkPhysicalDeviceProperties pr; vk.vkGetPhysicalDeviceProperties(d, &pr);
            std::uint32_t en = 0; vk.vkEnumerateDeviceExtensionProperties(d, nullptr, &en, nullptr);
            std::vector<VkExtensionProperties> ex(en); vk.vkEnumerateDeviceExtensionProperties(d, nullptr, &en, ex.data());
            if (!has_inst_ext(ex, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;
            const bool m1 = pr.apiVersion >= VK_API_VERSION_1_1 || has_inst_ext(ex, VK_KHR_MAINTENANCE1_EXTENSION_NAME);
            if (!m1) continue;                                   // a viewport de altura negativa precisa disto
            std::uint32_t qn = 0; vk.vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
            std::vector<VkQueueFamilyProperties> q(qn); vk.vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, q.data());
            int fam = -1;
            for (std::uint32_t i = 0; i < qn; ++i) {
                VkBool32 pres = VK_FALSE;
                vk.vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface_, &pres);
                if ((q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && pres) { fam = static_cast<int>(i); break; }
            }
            if (fam < 0) continue;
            int score = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 400 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 300 :
                        pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 200 : 100;
            if (score > best) {
                best = score; phys_ = d; family_ = static_cast<std::uint32_t>(fam); props_ = pr;
                need_m1_ext_ = pr.apiVersion < VK_API_VERSION_1_1 || (std::getenv("F3VB_VK10") && has_inst_ext(ex, VK_KHR_MAINTENANCE1_EXTENSION_NAME));   // F3VB_VK10=1: teste: como num aparelho so com Vulkan 1.0
            }
        }
        if (!phys_) { err = "nenhuma placa com Vulkan que desenhe nesta janela"; return false; }
        vk.vkGetPhysicalDeviceFeatures(phys_, &feat_);
        vk.vkGetPhysicalDeviceMemoryProperties(phys_, &mem_);
        devname_ = props_.deviceName;
        const std::uint32_t vid = props_.vendorID;
        vendor_ = vid == 0x10DE ? "NVIDIA" : vid == 0x1002 ? "AMD" : vid == 0x8086 ? "Intel" : vid == 0x13B5 ? "ARM" : vid == 0x5143 ? "Qualcomm" :
                  vid == 0x1010 ? "Imagination" : vid == 0x10005 ? "Mesa" : "fabricante 0x" + hex(vid);
        const std::uint32_t a = props_.apiVersion;
        version_ = "Vulkan " + std::to_string(VK_VERSION_MAJOR(a)) + "." + std::to_string(VK_VERSION_MINOR(a)) + "." + std::to_string(VK_VERSION_PATCH(a)) +
                   " | driver " + (driver_ = driver_text(vid, props_.driverVersion));
        name_ = "Vulkan " + std::to_string(VK_VERSION_MAJOR(a)) + "." + std::to_string(VK_VERSION_MINOR(a));
        return true;
    }
    // v24: a versao do driver como o fabricante escreve (o numero cru do Vulkan e empacotado diferente em cada um)
    static std::string driver_text(std::uint32_t vid, std::uint32_t v) {
        char b[48];
        if (vid == 0x10DE) std::snprintf(b, sizeof b, "%u.%02u", v >> 22, (v >> 14) & 255);                         // NVIDIA: 560.94
#if defined(_WIN32)
        else if (vid == 0x8086) std::snprintf(b, sizeof b, "%u.%u", v >> 14, v & 0x3FFF);                              // Intel no Windows: 101.5186
#endif
        else if (vid == 0x5143 && (v & 0x80000000u)) std::snprintf(b, sizeof b, "512.%u.%u", (v >> 12) & 0x3FF, v & 0xFFF);   // Qualcomm: 512.x.y
        else std::snprintf(b, sizeof b, "%u.%u.%u", VK_VERSION_MAJOR(v), VK_VERSION_MINOR(v), VK_VERSION_PATCH(v));
        return b;
    }
    static std::string hex(std::uint32_t v) { char b[16]; std::snprintf(b, sizeof b, "%X", v); return b; }
    bool create_device(std::string& err) {
        float prio = 1.f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = family_; q.queueCount = 1; q.pQueuePriorities = &prio;
        VkPhysicalDeviceFeatures en{};
        en.samplerAnisotropy = feat_.samplerAnisotropy;
        en.fillModeNonSolid = feat_.fillModeNonSolid;
        // v23.3: texturas comprimidas: BCn no PC, ASTC LDR nas GPUs Android (o recurso precisa ser LIGADO na criacao do dispositivo)
        en.textureCompressionBC = feat_.textureCompressionBC;
        en.textureCompressionASTC_LDR = feat_.textureCompressionASTC_LDR;
        std::vector<const char*> ext = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        if (need_m1_ext_) ext.push_back(VK_KHR_MAINTENANCE1_EXTENSION_NAME);
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount = 1; ci.pQueueCreateInfos = &q;
        ci.enabledExtensionCount = static_cast<std::uint32_t>(ext.size()); ci.ppEnabledExtensionNames = ext.data();
        ci.pEnabledFeatures = &en;
        VkResult r = vk.vkCreateDevice(phys_, &ci, nullptr, &dev_);
        if (r != VK_SUCCESS) { err = std::string("vkCreateDevice: ") + vk_result(r); return false; }
#define VK_LOAD_D(n) vk.n = reinterpret_cast<PFN_##n>(vk.vkGetDeviceProcAddr(dev_, #n)); if (!vk.n) missing += std::string(" ") + #n;
        std::string missing;
        VK_DEVICE(VK_LOAD_D)
#undef VK_LOAD_D
        if (!missing.empty()) { err = "Vulkan: funcoes do dispositivo faltando:" + missing; return false; }
        vk.vkGetDeviceQueue(dev_, family_, 0, &queue_);
        auto sampled = [this](VkFormat f) {
            VkFormatProperties fp{}; vk.vkGetPhysicalDeviceFormatProperties(phys_, f, &fp);
            return (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) && (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
        };
        bc1_ = feat_.textureCompressionBC && sampled(VK_FORMAT_BC1_RGBA_UNORM_BLOCK);
        bc3_ = feat_.textureCompressionBC && sampled(VK_FORMAT_BC3_UNORM_BLOCK);
        astc_ = feat_.textureCompressionASTC_LDR && sampled(VK_FORMAT_ASTC_4x4_UNORM_BLOCK);
        aniso_ = feat_.samplerAnisotropy ? std::max(1.f, props_.limits.maxSamplerAnisotropy) : 1.f;
        const std::size_t al = std::max<std::size_t>(16, static_cast<std::size_t>(props_.limits.minUniformBufferOffsetAlignment));
        ubo_stride_ = (sizeof(DrawUniforms) + al - 1) / al * al;
        return true;
    }

    // ------------------------------------------------------------------------------------------------ memoria / buffers / imagens
    int mem_type(std::uint32_t bits, VkMemoryPropertyFlags want) {
        for (std::uint32_t i = 0; i < mem_.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (mem_.memoryTypes[i].propertyFlags & want) == want) return static_cast<int>(i);
        return -1;
    }
    bool make_buf(Buf& b, std::size_t bytes, VkBufferUsageFlags use, VkMemoryPropertyFlags props) {
        b = Buf{};
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size = bytes; ci.usage = use; ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vk.vkCreateBuffer(dev_, &ci, nullptr, &b.b) != VK_SUCCESS) return false;
        VkMemoryRequirements mr; vk.vkGetBufferMemoryRequirements(dev_, b.b, &mr);
        const int t = mem_type(mr.memoryTypeBits, props);
        if (t < 0) { vk.vkDestroyBuffer(dev_, b.b, nullptr); b = Buf{}; return false; }
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size; ai.memoryTypeIndex = static_cast<std::uint32_t>(t);
        if (vk.vkAllocateMemory(dev_, &ai, nullptr, &b.m) != VK_SUCCESS) { vk.vkDestroyBuffer(dev_, b.b, nullptr); b = Buf{}; return false; }
        vk.vkBindBufferMemory(dev_, b.b, b.m, 0);
        b.size = bytes;
        if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) vk.vkMapMemory(dev_, b.m, 0, VK_WHOLE_SIZE, 0, &b.map);
        return true;
    }
    void free_buf(Buf& b) {
        if (b.map) vk.vkUnmapMemory(dev_, b.m);
        if (b.b) vk.vkDestroyBuffer(dev_, b.b, nullptr);
        if (b.m) vk.vkFreeMemory(dev_, b.m, nullptr);
        b = Buf{};
    }
    bool grow(Buf& b, std::size_t bytes, VkBufferUsageFlags use) {
        if (b.b && b.size >= bytes) return true;
        free_buf(b);                                             // a vaga ja terminou (wait_slot): pode destruir agora
        std::size_t n = 64 * 1024;
        while (n < bytes) n *= 2;
        return make_buf(b, n, use, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    bool make_image(Img& im, std::uint32_t w, std::uint32_t h, std::uint32_t levels, VkFormat fmt, VkImageUsageFlags use, VkSampleCountFlagBits samples,
                    VkImageAspectFlags aspect) {
        im = Img{};
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = {w, h, 1}; ci.mipLevels = levels; ci.arrayLayers = 1;
        ci.samples = samples; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = use; ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vk.vkCreateImage(dev_, &ci, nullptr, &im.i) != VK_SUCCESS) { im = Img{}; return false; }
        VkMemoryRequirements mr; vk.vkGetImageMemoryRequirements(dev_, im.i, &mr);
        int t = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (t < 0) t = mem_type(mr.memoryTypeBits, 0);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size; ai.memoryTypeIndex = static_cast<std::uint32_t>(t < 0 ? 0 : t);
        if (t < 0 || vk.vkAllocateMemory(dev_, &ai, nullptr, &im.m) != VK_SUCCESS) { vk.vkDestroyImage(dev_, im.i, nullptr); im = Img{}; return false; }
        vk.vkBindImageMemory(dev_, im.i, im.m, 0);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = im.i; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange = {aspect, 0, levels, 0, 1};
        if (vk.vkCreateImageView(dev_, &vi, nullptr, &im.v) != VK_SUCCESS) { free_img(im); return false; }
        return true;
    }
    void free_img(Img& im) {
        if (im.v) vk.vkDestroyImageView(dev_, im.v, nullptr);
        if (im.i) vk.vkDestroyImage(dev_, im.i, nullptr);
        if (im.m) vk.vkFreeMemory(dev_, im.m, nullptr);
        im = Img{};
    }
    void barrier(VkCommandBuffer c, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da,
                 VkPipelineStageFlags ss, VkPipelineStageFlags ds, std::uint32_t levels = VK_REMAINING_MIP_LEVELS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from; b.newLayout = to; b.srcAccessMask = sa; b.dstAccessMask = da;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img; b.subresourceRange = {aspect, 0, levels, 0, 1};
        vk.vkCmdPipelineBarrier(c, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    void to_transfer(VkCommandBuffer c, TexVK& x) {
        barrier(c, x.img.i, VK_IMAGE_ASPECT_COLOR_BIT, x.initialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);
    }
    void to_shader_read(VkCommandBuffer c, TexVK& x, VkImageLayout from) {
        barrier(c, x.img.i, VK_IMAGE_ASPECT_COLOR_BIT, from, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                from == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                from == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        x.initialized = true;
    }
    void one_shot(const std::function<void(VkCommandBuffer)>& fn) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool_; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
        VkCommandBuffer c = VK_NULL_HANDLE;
        vk.vkAllocateCommandBuffers(dev_, &ai, &c);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(c, &bi);
        fn(c);
        vk.vkEndCommandBuffer(c);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1; si.pCommandBuffers = &c;
        vk.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
        vk.vkQueueWaitIdle(queue_);
        vk.vkFreeCommandBuffers(dev_, pool_, 1, &c);
    }
    // destruir depois que a placa terminar o que ja foi enviado
    void later(std::function<void()> fn) { garbage_.push_back({serial_ + 1, std::move(fn)}); }
    void collect(std::uint64_t done) {
        std::size_t k = 0;
        for (std::size_t i = 0; i < garbage_.size(); ++i) {
            if (garbage_[i].first <= done) { garbage_[i].second(); continue; }
            if (k != i) garbage_[k] = std::move(garbage_[i]);         // k == i: mover para si mesmo esvaziaria o std::function (libc++)
            ++k;
        }
        garbage_.resize(k);
    }
    void wait_slot(Slot& s) {
        if (s.serial) {
            vk.vkWaitForFences(dev_, 1, &s.fence, VK_TRUE, UINT64_MAX);
            std::uint64_t done = s.serial;
            for (const Slot& o : slots_) if (o.serial > s.serial && vk.vkGetFenceStatus(dev_, o.fence) == VK_SUCCESS) done = std::max(done, o.serial);
            collect(done);
        }
    }
    void log_once(const char* msg) {
        if (logged_ >= 8) return;
        ++logged_;
        std::fprintf(stderr, "%s\n", msg);
        log_line(msg);                                               // v24: tambem no log do jogo
    }

    // ------------------------------------------------------------------------------------------------ objetos fixos
    VkShaderModule shader(const std::uint32_t* code, std::size_t bytes) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = bytes; ci.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        vk.vkCreateShaderModule(dev_, &ci, nullptr, &m);
        return m;
    }
    VkFormat pick_depth() {
        // v24: primeiro 24/32 bits com a mesma conta; o D16 so quando pedido (perfil fraco): metade da banda
        std::vector<VkFormat> v = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM};
        if (P_.depth16) v.insert(v.begin(), VK_FORMAT_D16_UNORM);
        for (VkFormat f : v) {
            VkFormatProperties fp; vk.vkGetPhysicalDeviceFormatProperties(phys_, f, &fp);
            if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) return f;
        }
        return VK_FORMAT_D16_UNORM;
    }
    VkFormat pick_shadow_depth() {
        for (VkFormat f : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM, VK_FORMAT_X8_D24_UNORM_PACK32}) {
            VkFormatProperties fp; vk.vkGetPhysicalDeviceFormatProperties(phys_, f, &fp);
            const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if ((fp.optimalTilingFeatures & need) == need) return f;
        }
        return VK_FORMAT_D16_UNORM;
    }
    bool create_common(std::string& err) {
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = family_;
        if (vk.vkCreateCommandPool(dev_, &pc, nullptr, &pool_) != VK_SUCCESS) { err = "vkCreateCommandPool"; return false; }
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool_; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
        VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fc.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (Slot& s : slots_) { vk.vkAllocateCommandBuffers(dev_, &ai, &s.cmd); vk.vkCreateFence(dev_, &fc, nullptr, &s.fence); }
        for (int i = 0; i < 2; ++i) {
            vk.vkAllocateCommandBuffers(dev_, &ai, &pcmd_[i]);
            vk.vkCreateFence(dev_, &fc, nullptr, &pfence_[i]);
            vk.vkCreateSemaphore(dev_, &sc, nullptr, &acquire_sem_[i]);
        }
        VkPipelineCacheCreateInfo cc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        vk.vkCreatePipelineCache(dev_, &cc, nullptr, &cache_);
        // descritores
        VkDescriptorSetLayoutBinding b0[4] = {};
        b0[3].binding = 3; b0[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; b0[3].descriptorCount = 1; b0[3].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;      // v24.1: ossos
        b0[0].binding = 0; b0[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; b0[0].descriptorCount = 1;
        b0[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        b0[1].binding = 1; b0[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; b0[1].descriptorCount = 1;
        b0[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        b0[2].binding = 2; b0[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; b0[2].descriptorCount = 1; b0[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lc.bindingCount = 4; lc.pBindings = b0;
        if (vk.vkCreateDescriptorSetLayout(dev_, &lc, nullptr, &set0_layout_) != VK_SUCCESS) { err = "layout de descritores 0"; return false; }
        VkDescriptorSetLayoutBinding bt{};
        bt.binding = 0; bt.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; bt.descriptorCount = 1; bt.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        lc.bindingCount = 1; lc.pBindings = &bt;
        if (vk.vkCreateDescriptorSetLayout(dev_, &lc, nullptr, &tex_layout_) != VK_SUCCESS) { err = "layout de descritores de textura"; return false; }
        VkDescriptorSetLayout sets[3] = {set0_layout_, tex_layout_, tex_layout_};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 3; pl.pSetLayouts = sets;
        if (vk.vkCreatePipelineLayout(dev_, &pl, nullptr, &layout_) != VK_SUCCESS) { err = "layout de pipeline"; return false; }
        VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 16}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16}};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; dp.maxSets = 16; dp.poolSizeCount = 3; dp.pPoolSizes = ps;
        if (vk.vkCreateDescriptorPool(dev_, &dp, nullptr, &desc_pool_) != VK_SUCCESS) { err = "pool de descritores"; return false; }
        for (Slot& s : slots_) {
            VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            da.descriptorPool = desc_pool_; da.descriptorSetCount = 1; da.pSetLayouts = &set0_layout_;
            if (vk.vkAllocateDescriptorSets(dev_, &da, &s.set0) != VK_SUCCESS) { err = "conjunto de descritores 0"; return false; }
        }
        // shaders
        vs_ = shader(kSpv_main_vert, sizeof kSpv_main_vert); fs_ = shader(kSpv_main_frag, sizeof kSpv_main_frag); fs_fixed_ = shader(kSpv_fixed_frag, sizeof kSpv_fixed_frag); fs_ui_ = shader(kSpv_ui_frag, sizeof kSpv_ui_frag);
        pvs_ = shader(kSpv_present_vert, sizeof kSpv_present_vert); pfs_ = shader(kSpv_present_frag, sizeof kSpv_present_frag);
        svs_ = shader(kSpv_shadow_vert, sizeof kSpv_shadow_vert); sfs_ = shader(kSpv_shadow_frag, sizeof kSpv_shadow_frag);
        kvs_ = shader(kSpv_skin_vert, sizeof kSpv_skin_vert); ksvs_ = shader(kSpv_skin_shadow_vert, sizeof kSpv_skin_shadow_vert);
        if (!vs_ || !fs_ || !fs_fixed_ || !fs_ui_ || !svs_ || !sfs_ || !pvs_ || !pfs_ || !kvs_ || !ksvs_) { err = "modulos de shader (SPIR-V)"; return false; }
        // amostrador da sombra (comparacao)
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = VK_FILTER_LINEAR; si.minFilter = VK_FILTER_LINEAR; si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        si.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        si.compareEnable = VK_TRUE; si.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; si.maxLod = 0.f;
        if (vk.vkCreateSampler(dev_, &si, nullptr, &shadow_sampler_) != VK_SUCCESS) { err = "amostrador da sombra"; return false; }
        // textura branca (unidade sem textura)
        if (!make_image(white_.img, 1, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SAMPLE_COUNT_1_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT)) { err = "textura branca"; return false; }
        {
            Buf st;
            make_buf(st, 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            const std::uint32_t px = 0xFFFFFFFFu; std::memcpy(st.map, &px, 4);
            one_shot([&](VkCommandBuffer c) {
                to_transfer(c, white_);
                VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {1, 1, 1};
                vk.vkCmdCopyBufferToImage(c, st.b, white_.img.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
                to_shader_read(c, white_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            });
            free_buf(st);
            Texture fake; fake.min_filter = 0; fake.mag_filter = 0; fake.mipmapped = false;
            white_.max_level = 0;
            update_set(white_, sampler_for(fake, 0));
        }
        depth_fmt_ = pick_depth();
        shadow_fmt_ = pick_shadow_depth();
        // MSAA pedido, limitado ao que a placa faz com cor e profundidade
        const VkSampleCountFlags ok = props_.limits.framebufferColorSampleCounts & props_.limits.framebufferDepthSampleCounts;
        samples_ = 1; for (int s = 8; s >= 2; s /= 2) if (ok & static_cast<VkSampleCountFlags>(s)) { max_samples_ = s; break; }
        scale_ = P_.render_scale;
        for (int s = 8; s >= 2; s /= 2) if (P_.msaa >= s && (ok & static_cast<VkSampleCountFlags>(s))) { samples_ = s; break; }
        vsync_ = P_.vsync;
        if (!create_render_passes(err)) return false;
        return true;
    }
    // v24: as passadas mudam so o "carregar"/"guardar" (compativeis entre si: os pipelines e framebuffers servem em todas)
    bool create_render_passes(std::string& err) {
        VkRenderPassCreateInfo rc{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        for (int m = 0; m < (samples_ > 1 ? 2 : 1); ++m) for (int load = 0; load < 3; ++load) for (int done = 0; done < 2; ++done) {
            VkAttachmentDescription at[3] = {};
            // 0: cor (MSAA ou a final), 1: profundidade, 2: a resolvida (so com MSAA)
            at[0].format = VK_FORMAT_R8G8B8A8_UNORM; at[0].samples = m ? static_cast<VkSampleCountFlagBits>(samples_) : VK_SAMPLE_COUNT_1_BIT;
            at[0].loadOp = load == 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            at[0].storeOp = m && done ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
            at[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            at[0].initialLayout = load == 1 ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; at[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            at[1] = at[0];
            at[1].format = depth_fmt_;
            at[1].loadOp = load ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            at[1].storeOp = done ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
            at[1].initialLayout = load ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL; at[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            at[2] = at[0];
            at[2].samples = VK_SAMPLE_COUNT_1_BIT; at[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE; at[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            VkAttachmentReference cr{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dr{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}, rr{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            VkSubpassDescription sp{};
            sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
            sp.colorAttachmentCount = 1; sp.pColorAttachments = &cr; sp.pDepthStencilAttachment = &dr;
            if (m) sp.pResolveAttachments = &rr;
            VkSubpassDependency dep[2] = {};
            dep[0].srcSubpass = VK_SUBPASS_EXTERNAL; dep[0].dstSubpass = 0;
            dep[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
            dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            dep[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
            dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
            dep[1].srcSubpass = 0; dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
            dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            dep[1].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
            dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            dep[1].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            rc.attachmentCount = m ? 3 : 2; rc.pAttachments = at; rc.subpassCount = 1; rc.pSubpasses = &sp; rc.dependencyCount = 2; rc.pDependencies = dep;
            if (vk.vkCreateRenderPass(dev_, &rc, nullptr, &rp_[m][load][done]) != VK_SUCCESS) { err = "passada principal"; return false; }
        }
        // sombra: so profundidade, limpa no comeco, fica pronta para o shader ler
        VkAttachmentDescription sa{};
        sa.format = shadow_fmt_; sa.samples = VK_SAMPLE_COUNT_1_BIT;
        sa.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; sa.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        sa.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; sa.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        sa.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; sa.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        VkAttachmentReference sr{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription ss{};
        ss.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; ss.pDepthStencilAttachment = &sr;
        VkSubpassDependency sd[2] = {};
        sd[0].srcSubpass = VK_SUBPASS_EXTERNAL; sd[0].dstSubpass = 0;
        sd[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; sd[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        sd[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT; sd[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        sd[1].srcSubpass = 0; sd[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        sd[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT; sd[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        sd[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT; sd[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        rc.attachmentCount = 1; rc.pAttachments = &sa; rc.pSubpasses = &ss; rc.dependencyCount = 2; rc.pDependencies = sd;
        if (vk.vkCreateRenderPass(dev_, &rc, nullptr, &rp_shadow_) != VK_SUCCESS) { err = "passada de sombra"; return false; }
        return true;
    }

    // ------------------------------------------------------------------------------------------------ swapchain e alvos
    bool surface_ready() {
#if defined(__ANDROID__)
        // o Android troca a janela quando o app vai para o fundo e volta: refaz a superficie e a swapchain
        void* win = P_.android_window_now ? P_.android_window_now() : nullptr;
        const unsigned gen = P_.android_window_gen ? P_.android_window_gen() : 0;
        if (!win) return false;
        if (gen != android_gen_) {
            vk.vkDeviceWaitIdle(dev_);
            destroy_swapchain();
            if (surface_) vk.vkDestroySurfaceKHR(inst_, surface_, nullptr);
            surface_ = VK_NULL_HANDLE;
            std::string e;
            if (!create_surface(e)) { log_once(("Vulkan: " + e).c_str()); return false; }
            VkBool32 pres = VK_FALSE;
            vk.vkGetPhysicalDeviceSurfaceSupportKHR(phys_, family_, surface_, &pres);
            need_recreate_ = true;
        }
#endif
        if (need_recreate_) {
            need_recreate_ = false;
            vk.vkDeviceWaitIdle(dev_);
            collect(serial_);
            std::string e;
            const bool size_changed = tw_ != w_ || th_ != h_ || retarget_;
            destroy_swapchain();
            if (!create_swapchain(e)) { log_once(("Vulkan: swapchain: " + e).c_str()); return false; }
            if (size_changed) { destroy_targets(); if (!create_targets(e)) { log_once(("Vulkan: alvos: " + e).c_str()); ok_ = false; return false; } }
        }
        return swapchain_ != VK_NULL_HANDLE;
    }
    bool create_swapchain(std::string& err) {
        VkSurfaceCapabilitiesKHR cap;
        if (vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys_, surface_, &cap) != VK_SUCCESS) { err = "capacidades da superficie"; return false; }
        if (cap.currentExtent.width == 0 || cap.currentExtent.height == 0) { err = "janela com tamanho 0"; return false; }
        std::uint32_t n = 0;
        vk.vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> fm(n);
        vk.vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &n, fm.data());
        if (fm.empty()) { err = "a superficie nao tem formatos"; return false; }
        VkSurfaceFormatKHR pick = fm[0];
        for (const auto& f : fm) if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { pick = f; break; }
        if (pick.format == VK_FORMAT_UNDEFINED) pick.format = VK_FORMAT_B8G8R8A8_UNORM;
        std::uint32_t pn = 0;
        vk.vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &pn, nullptr);
        std::vector<VkPresentModeKHR> pm(pn);
        vk.vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &pn, pm.data());
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;                  // sempre existe = vsync
        if (!vsync_) {
            for (VkPresentModeKHR m : pm) if (m == VK_PRESENT_MODE_MAILBOX_KHR) mode = m;
            if (mode == VK_PRESENT_MODE_FIFO_KHR) for (VkPresentModeKHR m : pm) if (m == VK_PRESENT_MODE_IMMEDIATE_KHR) mode = m;
        }
        VkExtent2D ext = cap.currentExtent;
        if (ext.width == 0xFFFFFFFFu) {
            ext.width = static_cast<std::uint32_t>(std::clamp<int>(w_, static_cast<int>(cap.minImageExtent.width), static_cast<int>(cap.maxImageExtent.width)));
            ext.height = static_cast<std::uint32_t>(std::clamp<int>(h_, static_cast<int>(cap.minImageExtent.height), static_cast<int>(cap.maxImageExtent.height)));
        }
        std::uint32_t count = std::max<std::uint32_t>(cap.minImageCount + 1, 3);
        if (cap.maxImageCount) count = std::min(count, cap.maxImageCount);
        // v24: a copia (blit) so vale se a tela aceitar ser destino e se o formato dela aceitar a copia; senao (ou no Android, onde o triangulo
        // e mais barato e permite girar) a imagem vai para a tela com um triangulo
        VkFormatProperties fp{}; vk.vkGetPhysicalDeviceFormatProperties(phys_, pick.format, &fp);
        const bool can_blit = (cap.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) && (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT);
        const bool can_draw = (cap.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0;
#if defined(__ANDROID__)
        const bool want_draw = P_.present_mode != 1;
#else
        const bool want_draw = P_.present_mode == 2;
#endif
        const bool was_draw = present_draw_;
        present_draw_ = can_draw && (want_draw || !can_blit);
        if (present_draw_ != was_draw) retarget_ = true;            // a imagem final precisa (ou nao) do conjunto de textura
        if (!present_draw_ && !can_blit) { err = "a tela nao aceita copia nem desenho"; return false; }
        VkSurfaceTransformFlagBitsKHR tr = (cap.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : cap.currentTransform;
        rot_[0] = 1; rot_[1] = 0; rot_[2] = 0; rot_[3] = 1;
        if (present_draw_ && P_.prerotate) {
            tr = cap.currentTransform;
            if (tr == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR) { rot_[0] = 0; rot_[1] = 1; rot_[2] = -1; rot_[3] = 0; std::swap(ext.width, ext.height); }
            else if (tr == VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR) { rot_[0] = 0; rot_[1] = -1; rot_[2] = 1; rot_[3] = 0; std::swap(ext.width, ext.height); }
            else if (tr == VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR) { rot_[0] = -1; rot_[3] = -1; }
        }
        {
            char t[200]; std::snprintf(t, sizeof t, "Vulkan: tela %ux%u, formato %d, %u imagens, %s, copia %s, giro atual 0x%x (usado 0x%x)", ext.width, ext.height, static_cast<int>(pick.format), count,
                                       mode == VK_PRESENT_MODE_FIFO_KHR ? "vsync" : "sem vsync", present_draw_ ? "por triangulo" : "direta (blit)", static_cast<unsigned>(cap.currentTransform), static_cast<unsigned>(tr));
            if (last_swap_log_ != t) { last_swap_log_ = t; log_line(t); }
        }
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface_; ci.minImageCount = count; ci.imageFormat = pick.format; ci.imageColorSpace = pick.colorSpace;
        ci.imageExtent = ext; ci.imageArrayLayers = 1; ci.imageUsage = present_draw_ ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ci.preTransform = tr;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        for (VkCompositeAlphaFlagBitsKHR a : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                              VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
            if (cap.supportedCompositeAlpha & a) { ci.compositeAlpha = a; break; }
        ci.presentMode = mode; ci.clipped = VK_TRUE;
        VkResult r = vk.vkCreateSwapchainKHR(dev_, &ci, nullptr, &swapchain_);
        if (r != VK_SUCCESS) { err = std::string("vkCreateSwapchainKHR: ") + vk_result(r); swapchain_ = VK_NULL_HANDLE; return false; }
        sw_extent_ = ext; sw_format_ = pick.format;
        std::uint32_t in = 0;
        vk.vkGetSwapchainImagesKHR(dev_, swapchain_, &in, nullptr);
        swap_images_.resize(in);
        vk.vkGetSwapchainImagesKHR(dev_, swapchain_, &in, swap_images_.data());
        VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        render_sem_.resize(in);
        for (auto& s : render_sem_) vk.vkCreateSemaphore(dev_, &sc, nullptr, &s);
        present_mode_ = mode;
        return !present_draw_ || create_present(err);
    }
    // o que o triangulo de tela cheia precisa: passada no formato da tela, framebuffer por imagem e o pipeline
    bool create_present(std::string& err) {
        VkAttachmentDescription at{};
        at.format = sw_format_; at.samples = VK_SAMPLE_COUNT_1_BIT; at.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; at.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        VkAttachmentReference cr{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sp{}; sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sp.colorAttachmentCount = 1; sp.pColorAttachments = &cr;
        VkSubpassDependency dep{}; dep.srcSubpass = VK_SUBPASS_EXTERNAL; dep.srcStageMask = dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo rc{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rc.attachmentCount = 1; rc.pAttachments = &at; rc.subpassCount = 1; rc.pSubpasses = &sp; rc.dependencyCount = 1; rc.pDependencies = &dep;
        if (vk.vkCreateRenderPass(dev_, &rc, nullptr, &rp_present_) != VK_SUCCESS) { err = "passada da tela"; return false; }
        for (VkImage im : swap_images_) {
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = im; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = sw_format_; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkImageView v = VK_NULL_HANDLE; if (vk.vkCreateImageView(dev_, &vi, nullptr, &v) != VK_SUCCESS) { err = "vista da tela"; return false; }
            swap_views_.push_back(v);
            VkFramebufferCreateInfo fc{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fc.renderPass = rp_present_; fc.attachmentCount = 1; fc.pAttachments = &v; fc.width = sw_extent_.width; fc.height = sw_extent_.height; fc.layers = 1;
            VkFramebuffer fb = VK_NULL_HANDLE; if (vk.vkCreateFramebuffer(dev_, &fc, nullptr, &fb) != VK_SUCCESS) { err = "framebuffer da tela"; return false; }
            swap_fb_.push_back(fb);
        }
        if (!present_layout_) {
            VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT, 0, 16};
            VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pl.setLayoutCount = 1; pl.pSetLayouts = &tex_layout_; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
            if (vk.vkCreatePipelineLayout(dev_, &pl, nullptr, &present_layout_) != VK_SUCCESS) { err = "layout da tela"; return false; }
        }
        VkPipelineShaderStageCreateInfo st[2] = {};
        st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = pvs_; st[0].pName = "main"; st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = pfs_; st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = 1; vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState ba{}; ba.colorWriteMask = 15;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cb.attachmentCount = 1; cb.pAttachments = &ba;
        VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dy.dynamicStateCount = 2; dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = 2; ci.pStages = st; ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp; ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pColorBlendState = &cb; ci.pDynamicState = &dy;
        ci.layout = present_layout_; ci.renderPass = rp_present_;
        if (vk.vkCreateGraphicsPipelines(dev_, cache_, 1, &ci, nullptr, &present_pipe_) != VK_SUCCESS) { err = "pipeline da tela"; return false; }
        return true;
    }
    void destroy_swapchain() {
        if (!dev_) return;
        for (VkFramebuffer x : swap_fb_) vk.vkDestroyFramebuffer(dev_, x, nullptr);
        for (VkImageView x : swap_views_) vk.vkDestroyImageView(dev_, x, nullptr);
        swap_fb_.clear(); swap_views_.clear();
        if (present_pipe_) vk.vkDestroyPipeline(dev_, present_pipe_, nullptr);
        if (rp_present_) vk.vkDestroyRenderPass(dev_, rp_present_, nullptr);
        present_pipe_ = VK_NULL_HANDLE; rp_present_ = VK_NULL_HANDLE;
        for (auto& s : render_sem_) if (s) vk.vkDestroySemaphore(dev_, s, nullptr);
        render_sem_.clear();
        swap_images_.clear();
        if (swapchain_) vk.vkDestroySwapchainKHR(dev_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
    bool create_targets(std::string& err) {
        tw_ = w_; th_ = h_; scaled_ = scale_ < 0.995f; retarget_ = false; scene_open_ = full_open_ = phase_ui_ = false;
        sw_ = scaled_ ? std::max(16, static_cast<int>(std::lround(static_cast<float>(tw_) * scale_))) : tw_;
        sh_ = scaled_ ? std::max(16, static_cast<int>(std::lround(static_cast<float>(th_) * scale_))) : th_;
        const std::uint32_t w = static_cast<std::uint32_t>(tw_), h = static_cast<std::uint32_t>(th_), sw = static_cast<std::uint32_t>(sw_), sh = static_cast<std::uint32_t>(sh_);
        const VkSampleCountFlagBits ms = static_cast<VkSampleCountFlagBits>(samples_);
        if (!make_image(resolved_, w, h, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) { err = "imagem de cor"; return false; }
        if (samples_ > 1 && !make_image(color_ms_, sw, sh, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, ms, VK_IMAGE_ASPECT_COLOR_BIT)) {
            err = "imagem de cor MSAA"; return false;
        }
        if (scaled_ && !make_image(scene_res_, sw, sh, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) { err = "imagem da cena"; return false; }
        if (!make_image(depth_, sw, sh, 1, depth_fmt_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, ms, VK_IMAGE_ASPECT_DEPTH_BIT)) { err = "imagem de profundidade"; return false; }
        if (scaled_ && !make_image(depth_full_, w, h, 1, depth_fmt_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_DEPTH_BIT)) { err = "imagem de profundidade da interface"; return false; }
        auto fb = [&](VkFramebuffer& out, int m, std::initializer_list<VkImageView> v, std::uint32_t fw, std::uint32_t fh) {
            VkFramebufferCreateInfo fc{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fc.renderPass = rp_[m][0][0]; fc.attachmentCount = static_cast<std::uint32_t>(v.size()); fc.pAttachments = v.begin(); fc.width = fw; fc.height = fh; fc.layers = 1;
            return vk.vkCreateFramebuffer(dev_, &fc, nullptr, &out) == VK_SUCCESS;
        };
        const VkImageView final_view = scaled_ ? scene_res_.v : resolved_.v;
        const bool ok1 = samples_ > 1 ? fb(scene_fb_, 1, {color_ms_.v, depth_.v, final_view}, sw, sh) : fb(scene_fb_, 0, {final_view, depth_.v}, sw, sh);
        if (!ok1 || (scaled_ && !fb(full_fb_, 0, {resolved_.v, depth_full_.v}, w, h))) { err = "framebuffer"; return false; }
        // estado inicial: preto
        one_shot([&](VkCommandBuffer c) {
            for (VkImage im : {resolved_.i, scene_res_.i}) if (im) {
                barrier(c, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                if (im == resolved_.i) { const VkClearColorValue k{{0, 0, 0, 1}}; const VkImageSubresourceRange rg{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}; vk.vkCmdClearColorImage(c, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &k, 1, &rg); }
                barrier(c, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
            }
        });
        if (present_draw_) {                                        // a imagem final como textura do triangulo de tela cheia
            Texture t; t.min_filter = t.mag_filter = 1; t.mipmapped = false; t.wrap_s = t.wrap_t = false;
            final_tex_.img = resolved_; update_set(final_tex_, sampler_for(t, 0)); final_tex_.img = Img{};
        }
        return true;
    }
    void destroy_targets() {
        for (VkFramebuffer* f : {&scene_fb_, &full_fb_}) { if (*f) vk.vkDestroyFramebuffer(dev_, *f, nullptr); *f = VK_NULL_HANDLE; }
        free_img(resolved_); free_img(color_ms_); free_img(depth_); free_img(scene_res_); free_img(depth_full_);
    }
    bool ensure_shadow(int size, std::string& err) {
        if (shadow_.img.i && shadow_size_ == size) return true;
        Img old = shadow_.img;
        VkFramebuffer old_fb = shadow_fb_;
        if (old.i) later([this, old, old_fb]() mutable { vk.vkDestroyFramebuffer(dev_, old_fb, nullptr); free_img(old); });
        shadow_.img = Img{}; shadow_fb_ = VK_NULL_HANDLE;
        const std::uint32_t s = static_cast<std::uint32_t>(size);
        if (!make_image(shadow_.img, s, s, 1, shadow_fmt_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_SAMPLE_COUNT_1_BIT,
                        VK_IMAGE_ASPECT_DEPTH_BIT)) { err = "imagem de sombra"; return false; }
        VkFramebufferCreateInfo fc{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fc.renderPass = rp_shadow_; fc.attachmentCount = 1; fc.pAttachments = &shadow_.img.v; fc.width = s; fc.height = s; fc.layers = 1;
        if (vk.vkCreateFramebuffer(dev_, &fc, nullptr, &shadow_fb_) != VK_SUCCESS) { err = "framebuffer de sombra"; return false; }
        shadow_size_ = size;
        // limpa (profundidade 1 = sem sombra) e deixa pronta para leitura
        one_shot([&](VkCommandBuffer c) {
            VkClearValue cv{}; cv.depthStencil = {1.f, 0};
            VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            rb.renderPass = rp_shadow_; rb.framebuffer = shadow_fb_; rb.renderArea = {{0, 0}, {s, s}}; rb.clearValueCount = 1; rb.pClearValues = &cv;
            vk.vkCmdBeginRenderPass(c, &rb, VK_SUBPASS_CONTENTS_INLINE);
            vk.vkCmdEndRenderPass(c);
        });
        return true;
    }
    void destroy_shadow() {
        if (shadow_fb_) vk.vkDestroyFramebuffer(dev_, shadow_fb_, nullptr);
        shadow_fb_ = VK_NULL_HANDLE;
        free_img(shadow_.img);
    }

    // ------------------------------------------------------------------------------------------------ descritores e amostradores
    std::uint64_t sampler_key(const Texture& t, int max_level) const {
        const bool mips = t.mipmapped && max_level > 0;
        const int an = (aniso_ > 1.f && feat_.samplerAnisotropy) ? static_cast<int>(std::min(aniso_, std::max(1.f, t.aniso))) : 1;
        return static_cast<std::uint64_t>(t.min_filter & 1) | (static_cast<std::uint64_t>(t.mag_filter & 1) << 1) | (static_cast<std::uint64_t>(t.mip_linear) << 2) |
               (static_cast<std::uint64_t>(mips) << 3) | (static_cast<std::uint64_t>(t.wrap_s) << 4) | (static_cast<std::uint64_t>(t.wrap_t) << 5) |
               (static_cast<std::uint64_t>(an & 63) << 6) | (static_cast<std::uint64_t>(mips ? max_level : 0) << 12);
    }
    VkSampler sampler_for(const Texture& t, int max_level) {
        const std::uint64_t k = sampler_key(t, max_level);
        auto it = samplers_.find(k);
        if (it != samplers_.end()) return it->second;
        const bool mips = t.mipmapped && max_level > 0;
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = t.mag_filter ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        si.minFilter = t.min_filter ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        si.mipmapMode = t.mip_linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = t.wrap_s ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.addressModeV = t.wrap_t ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.minLod = 0.f; si.maxLod = mips ? static_cast<float>(max_level) : 0.25f;   // 0,25 = so o nivel 0 (como GL sem mipmap)
        const float an = (aniso_ > 1.f && feat_.samplerAnisotropy) ? std::min(aniso_, std::max(1.f, t.aniso)) : 1.f;
        si.anisotropyEnable = an > 1.f ? VK_TRUE : VK_FALSE; si.maxAnisotropy = an;
        VkSampler s = VK_NULL_HANDLE;
        vk.vkCreateSampler(dev_, &si, nullptr, &s);
        samplers_[k] = s;
        return s;
    }
    void update_set(TexVK& x, VkSampler s) {
        VkDescriptorSet set = VK_NULL_HANDLE; VkDescriptorPool from = VK_NULL_HANDLE;
        VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorSetCount = 1; da.pSetLayouts = &tex_layout_;
        // v24: pools de 256 conjuntos, criados quando os outros enchem (antes: um de 16.384 logo na abertura)
        for (std::size_t i = tex_pools_.size(); i-- > 0 && !set;) { da.descriptorPool = from = tex_pools_[i]; if (vk.vkAllocateDescriptorSets(dev_, &da, &set) != VK_SUCCESS) set = VK_NULL_HANDLE; }
        if (!set) {
            VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 256}; VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; VkDescriptorPool np = VK_NULL_HANDLE;
            dp.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; dp.maxSets = 256; dp.poolSizeCount = 1; dp.pPoolSizes = &ps;
            if (vk.vkCreateDescriptorPool(dev_, &dp, nullptr, &np) == VK_SUCCESS) { tex_pools_.push_back(np); da.descriptorPool = from = np; if (vk.vkAllocateDescriptorSets(dev_, &da, &set) != VK_SUCCESS) set = VK_NULL_HANDLE; }
        }
        if (!set) { log_once("Vulkan: acabaram os conjuntos de descritores de textura"); return; }
        VkDescriptorImageInfo ii{s, x.img.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = set; w.dstBinding = 0; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
        vk.vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        if (x.set) { VkDescriptorSet old = x.set; VkDescriptorPool op = x.set_pool; later([this, old, op]() mutable { vk.vkFreeDescriptorSets(dev_, op, 1, &old); }); }
        x.set = set; x.set_pool = from;
    }
    void update_tex_set(Texture& t, TexVK& x) {
        const std::uint64_t k = sampler_key(t, x.max_level);
        if (x.set && k == x.sampler_key) { t.params_dirty = false; return; }
        update_set(x, sampler_for(t, x.max_level));
        x.sampler_key = k;
        t.params_dirty = false;
    }
    void write_set0(Slot& s) {
        VkDescriptorBufferInfo bd{s.ubo.b, 0, sizeof(DrawUniforms)}, bf{s.fubo.b, 0, sizeof(FrameUniforms)}, bk{s.sbo.b, 0, sizeof(SkinBlock)};
        VkDescriptorImageInfo is{shadow_sampler_, shadow_.img.v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w[4] = {};
        for (int i = 0; i < 4; ++i) { w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[i].dstSet = s.set0; w[i].dstBinding = static_cast<std::uint32_t>(i); w[i].descriptorCount = 1; }
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; w[0].pBufferInfo = &bd;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w[1].pBufferInfo = &bf;
        w[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[2].pImageInfo = &is;
        w[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; w[3].pBufferInfo = &bk;
        vk.vkUpdateDescriptorSets(dev_, 4, w, 0, nullptr);
    }

    // ------------------------------------------------------------------------------------------------ pipelines e desenho
    VkPipeline pipeline(const PipeKey& k, int target) {
        const bool shadow = target == 2;
        const std::uint64_t key = k.value() * 4 + static_cast<std::uint64_t>(target);
        auto it = pipes_.find(key);
        if (it != pipes_.end()) return it->second;
        VkPipelineShaderStageCreateInfo st[2] = {};
        st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = k.skin ? (shadow ? ksvs_ : kvs_) : shadow ? svs_ : vs_; st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = shadow ? sfs_ : k.shader == 2 ? fs_ui_ : k.shader == 1 ? fs_fixed_ : fs_; st[1].pName = "main";
        const std::int32_t at = k.atest; const VkSpecializationMapEntry me{0, 0, 4}; const VkSpecializationInfo si{1, &me, 4, &at};
        st[1].pSpecializationInfo = &si;                            // v24: sem teste de alfa o shader nao tem discard
        VkVertexInputBindingDescription vb{0, sizeof(Vtx), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription va[5] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vtx, pos))},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vtx, nrm))},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vtx, uv0))},
            {3, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vtx, uv1))},
            {4, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<std::uint32_t>(offsetof(Vtx, col))}};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &vb; vi.vertexAttributeDescriptionCount = 5; vi.pVertexAttributeDescriptions = va;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = k.topology == 1 ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1; vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = (k.wire && feat_.fillModeNonSolid && !shadow) ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        rs.cullMode = shadow ? VK_CULL_MODE_NONE : k.cull == 1 ? VK_CULL_MODE_BACK_BIT : k.cull == 2 ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE;
        rs.frontFace = k.front_cw ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.depthBiasEnable = k.offset ? VK_TRUE : VK_FALSE;
        rs.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = shadow ? VK_SAMPLE_COUNT_1_BIT : static_cast<VkSampleCountFlagBits>(target == 1 ? samples_ : 1);
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = k.depth_test ? VK_TRUE : VK_FALSE;
        ds.depthWriteEnable = (k.depth_test && k.depth_write) ? VK_TRUE : VK_FALSE;   // GL: sem teste de profundidade tambem nao grava
        ds.depthCompareOp = vk_cmp(k.depth_func);
        VkPipelineColorBlendAttachmentState ba{};
        ba.blendEnable = k.blend ? VK_TRUE : VK_FALSE;
        ba.srcColorBlendFactor = ba.srcAlphaBlendFactor = vk_blend(k.src);
        ba.dstColorBlendFactor = ba.dstAlphaBlendFactor = vk_blend(k.dst);
        ba.colorBlendOp = ba.alphaBlendOp = k.eq == 1 ? VK_BLEND_OP_REVERSE_SUBTRACT : k.eq == 2 ? VK_BLEND_OP_SUBTRACT : VK_BLEND_OP_ADD;
        ba.colorWriteMask = k.color_write ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT) : 0;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = shadow ? 0 : 1; cb.pAttachments = &ba;
        VkDynamicState dyn[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 3; dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = shadow && !k.atest ? 1 : 2; ci.pStages = st; ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp;
        ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &cb; ci.pDynamicState = &dy;
        ci.layout = layout_; ci.renderPass = shadow ? rp_shadow_ : rp_[target][0][0]; ci.subpass = 0;
        VkPipeline p = VK_NULL_HANDLE;
        const VkResult r = vk.vkCreateGraphicsPipelines(dev_, cache_, 1, &ci, nullptr, &p);
        if (r != VK_SUCCESS) log_once((std::string("Vulkan: vkCreateGraphicsPipelines: ") + vk_result(r)).c_str());
        pipes_[key] = p;
        if (std::getenv("F3VB_GLDEBUG")) log_line(("Vulkan: pipeline " + std::to_string(pipes_.size()) + " alvo " + std::to_string(target) + " shader " + std::to_string(k.shader) + " alfa " + std::to_string(k.atest)).c_str());
        return p;
    }
    struct DrawState {
        VkPipeline pipe = VK_NULL_HANDLE;
        VkBuffer vb = VK_NULL_HANDLE, ib = VK_NULL_HANDLE;
        std::uint32_t uni = ~0u;
        VkDescriptorSet t0 = VK_NULL_HANDLE, t1 = VK_NULL_HANDLE;
        bool set0 = false;
    };
    VkDescriptorSet tex_set(std::uint32_t id, const std::unordered_map<std::uint32_t, Texture*>& by) {
        if (id) {
            auto it = by.find(id);
            if (it != by.end() && it->second->backend_data) {
                TexVK* x = static_cast<TexVK*>(it->second->backend_data);
                if (x->set && x->initialized) return x->set;
            }
        }
        return white_.set;
    }
    const VkRect2D* rect(const int r[4], int tw, int th) {
        // tesoura do GL (origem embaixo) -> Vulkan (origem em cima), presa a imagem
        int x0 = std::clamp(r[0], 0, tw_), x1 = std::clamp(r[0] + std::max(0, r[2]), 0, tw_);
        int y0 = std::clamp(th_ - (r[1] + std::max(0, r[3])), 0, th_), y1 = std::clamp(th_ - r[1], 0, th_);
        if (tw != tw_ || th != th_) {                               // v24: cena menor
            const float kx = static_cast<float>(tw) / static_cast<float>(tw_), ky = static_cast<float>(th) / static_cast<float>(th_);
            x0 = std::clamp(static_cast<int>(std::floor(static_cast<float>(x0) * kx)), 0, tw); x1 = std::clamp(static_cast<int>(std::ceil(static_cast<float>(x1) * kx)), 0, tw);
            y0 = std::clamp(static_cast<int>(std::floor(static_cast<float>(y0) * ky)), 0, th); y1 = std::clamp(static_cast<int>(std::ceil(static_cast<float>(y1) * ky)), 0, th);
        }
        rect_.offset = {x0, y0};
        rect_.extent = {static_cast<std::uint32_t>(std::max(0, x1 - x0)), static_cast<std::uint32_t>(std::max(0, y1 - y0))};
        return &rect_;
    }
    // alvo: 0 = 1 amostra, 1 = MSAA, 2 = mapa de sombra
    void draw(VkCommandBuffer c, Slot& s, const Cmd& cm, const PipeKey& k, int target, const std::unordered_map<std::uint32_t, Texture*>& by, DrawState& st) {
        VkBuffer vb = s.vb.b, ib = s.ib.b;
        if (cm.vbuf) { auto it = statics_.find(cm.vbuf); if (it == statics_.end()) return; vb = it->second.b; }
        if (cm.ibuf) { auto it = statics_.find(cm.ibuf); if (it == statics_.end()) return; ib = it->second.b; }
        if (!cm.index_count) return;
        const bool shadow = target == 2;
        VkPipeline p = pipeline(k, target);
        if (!p) return;
        if (p != st.pipe) { vk.vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, p); st.pipe = p; }
        if (cm.uni != st.uni || !st.set0) {
            const std::uint32_t off[2] = {static_cast<std::uint32_t>(static_cast<std::size_t>(cm.uni) * ubo_stride_), static_cast<std::uint32_t>(cm.key.skin ? cm.skin * kSkinStride : 0)};
            vk.vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &s.set0, 2, off);
            st.uni = cm.uni; st.set0 = true;
        }
        VkDescriptorSet t0 = tex_set(cm.tex[0], by), t1 = shadow ? white_.set : tex_set(cm.tex[1], by);
        if (t0 != st.t0 || t1 != st.t1) {
            VkDescriptorSet ts[2] = {t0, t1};
            vk.vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 2, ts, 0, nullptr);
            st.t0 = t0; st.t1 = t1;
        }
        if (vb != st.vb) { VkDeviceSize o = 0; vk.vkCmdBindVertexBuffers(c, 0, 1, &vb, &o); st.vb = vb; }
        if (ib != st.ib) { vk.vkCmdBindIndexBuffer(c, ib, 0, VK_INDEX_TYPE_UINT32); st.ib = ib; }
        vk.vkCmdDrawIndexed(c, cm.index_count, 1, cm.first_index, cm.base_vertex, 0);
    }

    // ------------------------------------------------------------------------------------------------ estado
    InitParams P_;
    Vk vk;
    void* lib_ = nullptr;
    bool ok_ = false, validation_on_ = false, need_m1_ext_ = false, need_recreate_ = false, vsync_ = true;
    std::uint32_t inst_api_ = 0;
    VkInstance inst_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_ = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties props_{};
    VkPhysicalDeviceFeatures feat_{};
    bool bc1_ = false, bc3_ = false, astc_ = false;   // v23.3
    bool use_xcb_ = false;                              // v23.6: Linux sem VK_KHR_xlib_surface
    VkPhysicalDeviceMemoryProperties mem_{};
    VkDevice dev_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::uint32_t family_ = 0;
    std::string vendor_, devname_, version_, name_ = "Vulkan";
    float aniso_ = 1.f;
    std::size_t ubo_stride_ = 512;
    int samples_ = 1;
    VkFormat depth_fmt_ = VK_FORMAT_D32_SFLOAT, shadow_fmt_ = VK_FORMAT_D32_SFLOAT, sw_format_ = VK_FORMAT_B8G8R8A8_UNORM;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkPipelineCache cache_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set0_layout_ = VK_NULL_HANDLE, tex_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool desc_pool_ = VK_NULL_HANDLE;
    VkShaderModule vs_ = VK_NULL_HANDLE, fs_ = VK_NULL_HANDLE, fs_fixed_ = VK_NULL_HANDLE, fs_ui_ = VK_NULL_HANDLE, pvs_ = VK_NULL_HANDLE, pfs_ = VK_NULL_HANDLE, svs_ = VK_NULL_HANDLE, kvs_ = VK_NULL_HANDLE, ksvs_ = VK_NULL_HANDLE, sfs_ = VK_NULL_HANDLE;
    VkSampler shadow_sampler_ = VK_NULL_HANDLE;
    VkRenderPass rp_[2][3][2] = {}, rp_shadow_ = VK_NULL_HANDLE, rp_present_ = VK_NULL_HANDLE;   // [MSAA][carregar][ultima]
    // v24
    float scale_ = 1.f, rot_[4] = {1, 0, 0, 1};
    bool scaled_ = false, retarget_ = false, scene_open_ = false, full_open_ = false, full_depth_new_ = false, phase_ui_ = false, present_draw_ = false;
    int sw_ = 0, sh_ = 0, max_samples_ = 1;
    Img scene_res_, depth_full_;
    VkFramebuffer scene_fb_ = VK_NULL_HANDLE, full_fb_ = VK_NULL_HANDLE;
    TexVK final_tex_;
    VkPipelineLayout present_layout_ = VK_NULL_HANDLE; VkPipeline present_pipe_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> swap_fb_; std::vector<VkImageView> swap_views_;
    std::vector<VkDescriptorPool> tex_pools_;
    std::string driver_, last_swap_log_;
    int trace_ = 0;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkExtent2D sw_extent_{0, 0};
    VkPresentModeKHR present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    std::vector<VkImage> swap_images_;
    std::vector<VkSemaphore> render_sem_;
    VkSemaphore acquire_sem_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkFence pfence_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkCommandBuffer pcmd_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    int pslot_ = 0;
    Img resolved_, color_ms_, depth_;
    int w_ = 1, h_ = 1, tw_ = 0, th_ = 0;
    TexVK shadow_;
    VkFramebuffer shadow_fb_ = VK_NULL_HANDLE;
    int shadow_size_ = 0;
    TexVK white_;
    Slot slots_[kSlots];
    int slot_ = 0;
    std::uint64_t serial_ = 0;
    std::vector<std::pair<std::uint64_t, std::function<void()>>> garbage_;
    std::unordered_map<std::uint64_t, Buf> statics_;
    std::uint64_t next_static_ = 0;
    std::unordered_map<std::uint64_t, VkPipeline> pipes_;
    std::unordered_map<std::uint64_t, VkSampler> samplers_;
    VkRect2D rect_{};
    [[maybe_unused]] unsigned android_gen_ = 0;   // so no Android
    int logged_ = 0;
};

}  // namespace

Backend* make_backend_vulkan() { return new VkBackend(); }

}  // namespace gfx
