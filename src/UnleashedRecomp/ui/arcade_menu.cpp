#include "arcade_menu.h"
#include <imgui.h>

void ArcadeMenu::Draw()
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (!visible.load())
        return;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float scale = size.y / 720.0f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.015f, 0.04f, 0.09f, 1));
    ImGui::Begin("Sonic Unleashed Arcade", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::SetWindowFontScale(2.0f * scale);
    ImGui::SetCursorPos(ImVec2(size.x * 0.35f, size.y * 0.18f));
    ImGui::TextUnformatted("SONIC UNLEASHED");
    const char* labels[] = {"Stage Select", "Options"};
    for (int i = 0; i < 2; ++i)
    {
        ImGui::SetCursorPos(ImVec2(size.x * 0.35f, size.y * 0.36f + i * 80 * scale));
        ImGui::PushStyleColor(ImGuiCol_Button, selection.load() == i
            ? ImVec4(0.12f, 0.48f, 0.7f, 1) : ImVec4(0.04f, 0.12f, 0.2f, 1));
        if (ImGui::Button(labels[i], ImVec2(size.x * 0.30f, 64 * scale)))
            requestedChoice.store(i);
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleColor();
#endif
}
