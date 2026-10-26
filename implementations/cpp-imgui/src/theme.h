#pragma once
#include <imgui.h>

enum class Tok
{
    Background,
    Panel,
    Field,
    Accent,
    Text,
    TextDim,
    TextDisabled,
    ReadOnlyText,
    ButtonText,
    Grid,
    Separator,
    OkText,
    OkBody,
    WarnText,
    WarnBody,
    ErrText,
    ErrBody,
    DotGreen,
    DotOrange,
    DotRed,
    DotGrey,
    Count
};

enum class ThemeMode
{
    Dark,
    Light
};

enum class Severity
{
    None,
    Ok,
    Warning,
    Error
};

namespace theme
{
void setMode(ThemeMode mode);
ThemeMode mode();
ImVec4 colorV(Tok token, float alpha = 1.0f);
ImU32 color(Tok token, float alpha = 1.0f);

float dpi();
void setDpi(float scale);
// Converts a size in points at the 96 DPI reference to pixels at the current scale.
inline float pt(float points)
{
    return points * dpi();
}

void applyStyle();

Tok severityText(Severity s);
Tok severityBody(Severity s);
Severity severityFromName(const char* value);
}
