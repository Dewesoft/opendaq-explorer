#include "theme.h"
#include <cstring>

namespace
{
struct TokenValue
{
    unsigned dark;
    unsigned light;
};

// The theme table from the specification; the only colour literals in the application.
constexpr TokenValue kTokens[static_cast<int>(Tok::Count)] = {
    {0x1A1A1A, 0xF4F4F4}, // Background
    {0x242424, 0xFFFFFF}, // Panel
    {0x2A2A2A, 0xEAEAEA}, // Field
    {0xF97316, 0xF97316}, // Accent
    {0xEEEEEE, 0x1A1A1A}, // Text
    {0xCCCCCC, 0x4A4A4A}, // TextDim
    {0x888888, 0x9A9A9A}, // TextDisabled
    {0x666666, 0x8C8C8C}, // ReadOnlyText
    {0xC0C0C0, 0x333333}, // ButtonText
    {0x333333, 0xE2E2E2}, // Grid
    {0x3A3A3A, 0xD2D2D2}, // Separator
    {0x6EE78B, 0x1E8E4A}, // OkText
    {0x183520, 0xDFF5E6}, // OkBody
    {0xF5D94E, 0x8A6D00}, // WarnText
    {0x383012, 0xFFF3C4}, // WarnBody
    {0xF87171, 0xC43C3C}, // ErrText
    {0x3A1B1B, 0xFBE3E3}, // ErrBody
    {0x4CC38A, 0x2FA46F}, // DotGreen
    {0xF97316, 0xF97316}, // DotOrange
    {0xE04F4F, 0xD94343}, // DotRed
    {0x6A6A6A, 0x9A9A9A}, // DotGrey
};

ThemeMode gMode = ThemeMode::Dark;
float gDpi = 1.0f;
}

namespace theme
{
void setMode(ThemeMode mode)
{
    gMode = mode;
}

ThemeMode mode()
{
    return gMode;
}

ImVec4 colorV(Tok token, float alpha)
{
    const TokenValue& t = kTokens[static_cast<int>(token)];
    const unsigned rgb = gMode == ThemeMode::Dark ? t.dark : t.light;
    return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha);
}

ImU32 color(Tok token, float alpha)
{
    return ImGui::ColorConvertFloat4ToU32(colorV(token, alpha));
}

float dpi()
{
    return gDpi;
}

void setDpi(float scale)
{
    gDpi = scale > 0.0f ? scale : 1.0f;
}

void applyStyle()
{
    ImGuiStyle style;
    style.WindowPadding = ImVec2(pt(8), pt(8));
    style.FramePadding = ImVec2(pt(8), pt(4));
    style.ItemSpacing = ImVec2(pt(8), pt(6));
    style.ItemInnerSpacing = ImVec2(pt(6), pt(4));
    style.CellPadding = ImVec2(pt(6), pt(3));
    style.IndentSpacing = pt(16);
    style.ScrollbarSize = pt(12);
    style.GrabMinSize = pt(10);
    style.WindowRounding = pt(4);
    style.ChildRounding = pt(3);
    style.FrameRounding = pt(3);
    style.PopupRounding = pt(3);
    style.ScrollbarRounding = pt(3);
    style.GrabRounding = pt(3);
    style.TabRounding = pt(4);
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.DisabledAlpha = 1.0f;
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);

    ImVec4* c = style.Colors;
    for (int i = 0; i < ImGuiCol_COUNT; ++i)
        c[i] = colorV(Tok::Text);
    c[ImGuiCol_Text] = colorV(Tok::Text);
    c[ImGuiCol_TextDisabled] = colorV(Tok::TextDisabled);
    c[ImGuiCol_WindowBg] = colorV(Tok::Background);
    c[ImGuiCol_ChildBg] = colorV(Tok::Background, 0.0f);
    c[ImGuiCol_PopupBg] = colorV(Tok::Panel);
    c[ImGuiCol_Border] = colorV(Tok::Separator);
    c[ImGuiCol_BorderShadow] = colorV(Tok::Background, 0.0f);
    c[ImGuiCol_FrameBg] = colorV(Tok::Field);
    c[ImGuiCol_FrameBgHovered] = colorV(Tok::Field);
    c[ImGuiCol_FrameBgActive] = colorV(Tok::Field);
    c[ImGuiCol_TitleBg] = colorV(Tok::Panel);
    c[ImGuiCol_TitleBgActive] = colorV(Tok::Panel);
    c[ImGuiCol_TitleBgCollapsed] = colorV(Tok::Panel);
    c[ImGuiCol_MenuBarBg] = colorV(Tok::Panel);
    c[ImGuiCol_ScrollbarBg] = colorV(Tok::Panel, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = colorV(Tok::Separator);
    c[ImGuiCol_ScrollbarGrabHovered] = colorV(Tok::TextDisabled);
    c[ImGuiCol_ScrollbarGrabActive] = colorV(Tok::Accent);
    c[ImGuiCol_CheckMark] = colorV(Tok::Accent);
    c[ImGuiCol_SliderGrab] = colorV(Tok::Accent);
    c[ImGuiCol_SliderGrabActive] = colorV(Tok::Accent);
    c[ImGuiCol_Button] = colorV(Tok::Field);
    c[ImGuiCol_ButtonHovered] = colorV(Tok::Accent, 0.25f);
    c[ImGuiCol_ButtonActive] = colorV(Tok::Accent, 0.40f);
    c[ImGuiCol_Header] = colorV(Tok::Accent, 0.18f);
    c[ImGuiCol_HeaderHovered] = colorV(Tok::Accent, 0.80f);
    c[ImGuiCol_HeaderActive] = colorV(Tok::Accent, 0.90f);
    c[ImGuiCol_Separator] = colorV(Tok::Separator);
    c[ImGuiCol_SeparatorHovered] = colorV(Tok::Accent);
    c[ImGuiCol_SeparatorActive] = colorV(Tok::Accent);
    c[ImGuiCol_ResizeGrip] = colorV(Tok::Separator, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = colorV(Tok::Accent);
    c[ImGuiCol_ResizeGripActive] = colorV(Tok::Accent);
    c[ImGuiCol_Tab] = colorV(Tok::Panel);
    c[ImGuiCol_TabHovered] = colorV(Tok::Accent, 0.25f);
    c[ImGuiCol_TabSelected] = colorV(Tok::Accent, 0.18f);
    c[ImGuiCol_TabSelectedOverline] = colorV(Tok::Accent);
    c[ImGuiCol_TabDimmed] = colorV(Tok::Panel);
    c[ImGuiCol_TabDimmedSelected] = colorV(Tok::Accent, 0.18f);
    c[ImGuiCol_TabDimmedSelectedOverline] = colorV(Tok::Accent);
    c[ImGuiCol_DockingPreview] = colorV(Tok::Accent, 0.4f);
    c[ImGuiCol_DockingEmptyBg] = colorV(Tok::Background);
    c[ImGuiCol_PlotLines] = colorV(Tok::Accent);
    c[ImGuiCol_PlotLinesHovered] = colorV(Tok::Accent);
    c[ImGuiCol_PlotHistogram] = colorV(Tok::Accent);
    c[ImGuiCol_PlotHistogramHovered] = colorV(Tok::Accent);
    c[ImGuiCol_TableHeaderBg] = colorV(Tok::Panel);
    c[ImGuiCol_TableBorderStrong] = colorV(Tok::Separator);
    c[ImGuiCol_TableBorderLight] = colorV(Tok::Separator);
    c[ImGuiCol_TableRowBg] = colorV(Tok::Panel, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = colorV(Tok::Field, 0.35f);
    c[ImGuiCol_TextLink] = colorV(Tok::Accent);
    c[ImGuiCol_TextSelectedBg] = colorV(Tok::Accent, 0.35f);
    c[ImGuiCol_DragDropTarget] = colorV(Tok::Accent);
    c[ImGuiCol_NavCursor] = colorV(Tok::Accent);
    c[ImGuiCol_NavWindowingHighlight] = colorV(Tok::Accent);
    c[ImGuiCol_NavWindowingDimBg] = colorV(Tok::Background, 0.5f);
    c[ImGuiCol_ModalWindowDimBg] = colorV(Tok::Background, 0.55f);

    ImGui::GetStyle() = style;
}

Tok severityText(Severity s)
{
    switch (s)
    {
        case Severity::Ok: return Tok::OkText;
        case Severity::Warning: return Tok::WarnText;
        case Severity::Error: return Tok::ErrText;
        default: return Tok::ButtonText;
    }
}

Tok severityBody(Severity s)
{
    switch (s)
    {
        case Severity::Ok: return Tok::OkBody;
        case Severity::Warning: return Tok::WarnBody;
        case Severity::Error: return Tok::ErrBody;
        default: return Tok::Field;
    }
}

Severity severityFromName(const char* value)
{
    if (std::strcmp(value, "Ok") == 0)
        return Severity::Ok;
    if (std::strcmp(value, "Warning") == 0)
        return Severity::Warning;
    if (std::strcmp(value, "Error") == 0)
        return Severity::Error;
    return Severity::None;
}
}
