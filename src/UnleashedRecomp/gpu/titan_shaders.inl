// One vertex and pixel shader pair per pass, selected by the active renderer.
static inline uint32_t ByteSwap32(uint32_t n)
{
    return (n<<24) | ((n<<8)&0xff0000u) | ((n>>8)&0xff00u) | (n>>24);
}
#include "titan_vs_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "titan_vs_mtl.h"
#endif
static auto make_titan_vs()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(titanVS, sizeof(titanVS), "vs", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(titan_vs_mtl, sizeof(titan_vs_mtl), "vs", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(titan_vs_vk, sizeof(titan_vs_vk), "vs", RenderShaderFormat::SPIRV);
}
#include "titan_ps_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "titan_ps_mtl.h"
#endif
static auto make_titan_ps()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(titanPS, sizeof(titanPS), "ps", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(titan_ps_mtl, sizeof(titan_ps_mtl), "ps", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(titan_ps_vk, sizeof(titan_ps_vk), "ps", RenderShaderFormat::SPIRV);
}
#include "dragoon_ps_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "dragoon_ps_mtl.h"
#endif
#ifdef UNLEASHED_RECOMP_D3D12
#include "dragoon_ps_dx.h"
#endif
static auto make_dragoon_ps()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(dragoon_ps_dx, sizeof(dragoon_ps_dx), "ps", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(dragoon_ps_mtl, sizeof(dragoon_ps_mtl), "ps", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(dragoon_ps_vk, sizeof(dragoon_ps_vk), "ps", RenderShaderFormat::SPIRV);
}
#include "titan_crosswind_vs_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "titan_crosswind_vs_mtl.h"
#endif
static auto make_titan_crosswind_vs()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(crosswindVS, sizeof(crosswindVS), "vs", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(titan_crosswind_vs_mtl, sizeof(titan_crosswind_vs_mtl), "vs", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(titan_crosswind_vs_vk, sizeof(titan_crosswind_vs_vk), "vs", RenderShaderFormat::SPIRV);
}
#include "titan_crosswind_ps_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "titan_crosswind_ps_mtl.h"
#endif
static auto make_titan_crosswind_ps()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(crosswindPS, sizeof(crosswindPS), "ps", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(titan_crosswind_ps_mtl, sizeof(titan_crosswind_ps_mtl), "ps", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(titan_crosswind_ps_vk, sizeof(titan_crosswind_ps_vk), "ps", RenderShaderFormat::SPIRV);
}
#include "phoenix_vs.h"
#include "phoenix_ps.h"
#include "phoenix_vs_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "phoenix_vs_mtl.h"
#endif
static auto make_phoenix_vs()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(phoenixVS, sizeof(phoenixVS), "vs", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(phoenix_vs_mtl, sizeof(phoenix_vs_mtl), "vs", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(phoenix_vs_vk, sizeof(phoenix_vs_vk), "vs", RenderShaderFormat::SPIRV);
}
#include "phoenix_ps_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "phoenix_ps_mtl.h"
#endif
static auto make_phoenix_ps()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(phoenixPS, sizeof(phoenixPS), "ps", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(phoenix_ps_mtl, sizeof(phoenix_ps_mtl), "ps", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(phoenix_ps_vk, sizeof(phoenix_ps_vk), "ps", RenderShaderFormat::SPIRV);
}
#include "phoenix_shadow_vs.h"
#include "phoenix_shadow_ps.h"
#include "phoenix_shadow_vs_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "phoenix_shadow_vs_mtl.h"
#endif
static auto make_phoenix_shadow_vs()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(phoenix_shadowVS, sizeof(phoenix_shadowVS), "vs", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(phoenix_shadow_vs_mtl, sizeof(phoenix_shadow_vs_mtl), "vs", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(phoenix_shadow_vs_vk, sizeof(phoenix_shadow_vs_vk), "vs", RenderShaderFormat::SPIRV);
}
#include "phoenix_shadow_ps_vk.h"
#ifdef UNLEASHED_RECOMP_METAL
#include "phoenix_shadow_ps_mtl.h"
#endif
static auto make_phoenix_shadow_ps()
{
#ifdef UNLEASHED_RECOMP_D3D12
    if (g_backend == Backend::D3D12)
        return g_device->createShader(phoenix_shadowPS, sizeof(phoenix_shadowPS), "ps", RenderShaderFormat::DXIL);
#endif
#ifdef UNLEASHED_RECOMP_METAL
    if (g_backend == Backend::METAL)
        return g_device->createShader(phoenix_shadow_ps_mtl, sizeof(phoenix_shadow_ps_mtl), "ps", RenderShaderFormat::METAL);
#endif
    return g_device->createShader(phoenix_shadow_ps_vk, sizeof(phoenix_shadow_ps_vk), "ps", RenderShaderFormat::SPIRV);
}
