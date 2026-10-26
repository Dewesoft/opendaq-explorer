#include "ui.h"
#include <algorithm>
#include <imgui_internal.h>

namespace
{
ImFont* gBase = nullptr;
ImFont* gLarge = nullptr;
}

namespace ui
{
void setFonts(ImFont* base, ImFont* large)
{
    gBase = base;
    gLarge = large;
}

ImFont* largeFont()
{
    return gLarge ? gLarge : ImGui::GetFont();
}

float rowHeight()
{
    return ImGui::GetTextLineHeight() + theme::pt(4);
}

float controlRowHeight()
{
    return ImGui::GetFrameHeight() + theme::pt(4);
}

std::string ellipsize(const std::string& s, float maxWidth)
{
    if (maxWidth <= 0.0f)
        return std::string();
    if (ImGui::CalcTextSize(s.c_str()).x <= maxWidth)
        return s;
    const char* ell = "…";
    const float ellW = ImGui::CalcTextSize(ell).x;
    size_t lo = 0, hi = s.size();
    while (lo < hi)
    {
        size_t mid = (lo + hi + 1) / 2;
        while (mid > 0 && mid < s.size() && (static_cast<unsigned char>(s[mid]) & 0xC0) == 0x80)
            --mid;
        if (mid <= lo)
            break;
        if (ImGui::CalcTextSize(s.substr(0, mid).c_str()).x + ellW <= maxWidth)
            lo = mid;
        else
            hi = mid - 1;
    }
    while (lo > 0 && lo < s.size() && (static_cast<unsigned char>(s[lo]) & 0xC0) == 0x80)
        --lo;
    return s.substr(0, lo) + ell;
}

void text(Tok token, const std::string& s)
{
    ImGui::PushStyleColor(ImGuiCol_Text, theme::colorV(token));
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopStyleColor();
}

void tooltip(const std::string& s)
{
    if (s.empty())
        return;
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void itemTooltip(const std::string& s)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        tooltip(s);
}

float buttonWidth(const char* label)
{
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

static bool styledButton(const char* label, Tok textTok, Tok bodyTok, Tok borderTok, bool border, bool enabled,
                         bool busy, ImVec2 size)
{
    const ImVec2 labelSize = ImGui::CalcTextSize(label, nullptr, true);
    if (size.x <= 0.0f)
        size.x = labelSize.x + ImGui::GetStyle().FramePadding.x * 2.0f;
    if (size.y <= 0.0f)
        size.y = ImGui::GetFrameHeight();
    const bool usable = enabled && !busy;
    ImGui::PushStyleColor(ImGuiCol_Text, theme::colorV(usable ? textTok : Tok::TextDisabled));
    ImGui::PushStyleColor(ImGuiCol_Button, theme::colorV(bodyTok));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, usable ? theme::colorV(Tok::Accent, 0.25f) : theme::colorV(bodyTok));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, usable ? theme::colorV(Tok::Accent, 0.40f) : theme::colorV(bodyTok));
    ImGui::PushStyleColor(ImGuiCol_Border, theme::colorV(borderTok));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, border ? std::max(1.0f, theme::pt(1.0f)) : 0.0f);
    ImGui::BeginDisabled(!usable);
    bool clicked;
    if (busy)
    {
        ImGui::PushID(label);
        clicked = ImGui::Button("…##busy", size);
        ImGui::PopID();
    }
    else
        clicked = ImGui::Button(label, size);
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(5);
    return clicked && usable;
}

bool button(const char* label, bool enabled, bool busy, ImVec2 size)
{
    return styledButton(label, Tok::ButtonText, Tok::Field, Tok::Separator, false, enabled, busy, size);
}

bool pairButton(const char* label, Severity severity, bool enabled, bool busy, ImVec2 size)
{
    if (severity == Severity::None)
        return button(label, enabled, busy, size);
    const Tok t = theme::severityText(severity);
    return styledButton(label, t, theme::severityBody(severity), t, true, enabled, busy, size);
}

bool splitter(const char* id, bool vertical, float thickness, float length, float* position, float minBefore,
              float minAfter, float total)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 size = vertical ? ImVec2(thickness, length) : ImVec2(length, thickness);
    ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetItemID();
    if (ImGui::IsItemActivated())
    {
        storage->SetFloat(key, *position);
        storage->SetFloat(key + 1, vertical ? ImGui::GetIO().MousePos.x : ImGui::GetIO().MousePos.y);
    }
    if (active)
    {
        const float mouse = vertical ? ImGui::GetIO().MousePos.x : ImGui::GetIO().MousePos.y;
        *position = storage->GetFloat(key) + (mouse - storage->GetFloat(key + 1));
    }
    const float maxPos = std::max(minBefore, total - minAfter - thickness);
    *position = std::clamp(*position, minBefore, maxPos);
    if (hovered || active)
        ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    ImGui::GetWindowDrawList()->AddRectFilled(start, ImVec2(start.x + size.x, start.y + size.y),
                                              theme::color(hovered || active ? Tok::Accent : Tok::Separator));
    return ImGui::IsItemDeactivated();
}

void copyMenuForLastItem(const std::string& id, const std::string& s)
{
    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
        ImGui::OpenPopup(id.c_str());
    if (ImGui::BeginPopup(id.c_str()))
    {
        escapeClosesPopup();
        if (ImGui::Selectable("Copy"))
            ImGui::SetClipboardText(s.c_str());
        ImGui::EndPopup();
    }
}

void copyable(const std::string& id, const std::string& s, Tok token, bool wrap)
{
    ImGui::PushStyleColor(ImGuiCol_Text, theme::colorV(token));
    if (wrap)
        ImGui::TextWrapped("%s", s.c_str());
    else
        ImGui::TextUnformatted(s.c_str());
    ImGui::PopStyleColor();
    copyMenuForLastItem(id, s);
}

void escapeClosesPopup()
{
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        ImGui::CloseCurrentPopup();
}

void verticalSeparator(float height)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = theme::pt(9);
    ImGui::Dummy(ImVec2(w, height));
    const float x = p.x + w * 0.5f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(x, p.y + theme::pt(2)), ImVec2(x, p.y + height - theme::pt(2)),
                                        theme::color(Tok::Separator), std::max(1.0f, theme::pt(1.0f)));
}

void centeredText(ImVec2 min, ImVec2 max, Tok token, const std::string& s)
{
    const float avail = max.x - min.x - theme::pt(8);
    const std::string shown = ellipsize(s, avail);
    const ImVec2 sz = ImGui::CalcTextSize(shown.c_str());
    ImGui::GetWindowDrawList()->AddText(ImVec2((min.x + max.x - sz.x) * 0.5f, (min.y + max.y - sz.y) * 0.5f),
                                        theme::color(token), shown.c_str());
}
}
