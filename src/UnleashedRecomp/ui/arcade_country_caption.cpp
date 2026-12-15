#include "arcade_country_caption.h"
#include <imgui.h>
#include <algorithm>
#include <mutex>
#include <iterator>
#include <cfloat>
#include <gpu/video.h>
#include <user/paths.h>
#include <fstream>
#include <vector>

namespace {
std::mutex captionMutex;
bool pending = false;
bool visible = false;
ImVec2 position, extent;
unsigned opacity;
}
void ArcadeCountryCaption::SetVisible(bool value)
{
    std::lock_guard lock(captionMutex);
    visible = value;
    if (!visible) pending = false;
}
void ArcadeCountryCaption::Queue(float left, float top, float right, float bottom, unsigned alpha)
{
    std::lock_guard lock(captionMutex);
    if (!visible) return;
    position = {left, top}; extent = {right-left, bottom-top}; opacity = alpha; pending = true;
}
void ArcadeCountryCaption::Draw()
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    // Reuse the untouched retail country-name atlas, not a replacement font.
    // Its row order is the runtime country order (China=2, Africa=3).
    static std::unique_ptr<GuestTexture> atlas;
    static bool attempted = false;
    if (!attempted)
    {
        attempted = true;
        std::ifstream file(GetGamePath() / "ArcadeCountryNames.dds", std::ios::binary | std::ios::ate);
        if (file && file.tellg() > 0)
        {
            std::vector<uint8_t> data(static_cast<size_t>(file.tellg()));
            file.seekg(0);
            if (file.read(reinterpret_cast<char*>(data.data()), data.size()))
                atlas = LoadTexture(data.data(), data.size());
        }
    }
    static unsigned lastCountry = 99;
    static float fade = 0;
    std::lock_guard lock(captionMutex);
    if (!visible || !pending) { pending = false; fade = 0; lastCountry = 99; return; }
    pending = false;
    unsigned current = country.load();
    if (current >= 9 || !atlas || extent.x <= 0 || extent.y <= 0) return;
    if (current != lastCountry) { lastCountry = current; fade = 0; }
    else fade = std::min(1.0f, fade + ImGui::GetIO().DeltaTime / 0.18f);
    static constexpr float left[] = {114,82,75,124,91,105,111,41,16};
    static constexpr float right[] = {256,254,253,254,254,254,255,255,254};
    const float width = right[current] - left[current];
    const float height = 27;
    const float scale = std::min(extent.x / width, extent.y / height);
    auto* draw = ImGui::GetBackgroundDrawList();
    draw->AddImage(atlas.get(), position, {position.x + width * scale, position.y + height * scale},
        {left[current] / 256.0f, current * 32.0f / 512.0f},
        {right[current] / 256.0f, (current * 32.0f + 27) / 512.0f},
        IM_COL32(204, 230, 45, unsigned(opacity * fade)));
#endif
}
