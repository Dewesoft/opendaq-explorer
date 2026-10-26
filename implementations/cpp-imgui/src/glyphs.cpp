#include "glyphs.h"
#include "theme.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr float kPi = 3.14159265f;

// Maps the 48-unit design box of the glyph sheet onto the screen around a centre point.
struct Box
{
    ImVec2 origin;
    float scale;
    ImVec2 at(float x, float y) const
    {
        return ImVec2(origin.x + x * scale, origin.y + y * scale);
    }
};

Box fit(ImVec2 center, float sizePt, float x0, float y0, float x1, float y1)
{
    const float extent = std::max(x1 - x0, y1 - y0);
    const float s = theme::pt(sizePt) / extent;
    return {ImVec2(center.x - (x0 + x1) * 0.5f * s, center.y - (y0 + y1) * 0.5f * s), s};
}

float stroke(const Box& b)
{
    return std::max(3.0f * b.scale, theme::pt(1.25f));
}

void arc(ImDrawList* dl, const Box& b, float cx, float cy, float r, ImU32 col, float w)
{
    dl->PathArcTo(b.at(cx, cy), r * b.scale, kPi, 2.0f * kPi, 24);
    dl->PathStroke(col, 0, w);
}
}

namespace glyph
{
void node(ImDrawList* dl, ImVec2 c, NodeType type)
{
    const ImU32 col = theme::color(Tok::TextDim);
    switch (type)
    {
        case NodeType::Device:
        {
            const Box b = fit(c, kNodeSize, 5, 13, 43, 35);
            const float w = stroke(b);
            dl->AddRect(b.at(5, 13), b.at(43, 35), col, 3 * b.scale, 0, w);
            for (float x : {14.0f, 24.0f, 34.0f})
                dl->AddCircle(b.at(x, 24), 3.5f * b.scale, col, 12, w);
            break;
        }
        case NodeType::Folder:
        {
            const Box b = fit(c, kNodeSize, 6, 14, 42, 40);
            const ImVec2 pts[] = {b.at(6, 14), b.at(18, 14), b.at(22, 18), b.at(42, 18), b.at(42, 40), b.at(6, 40)};
            dl->AddPolyline(pts, 6, col, ImDrawFlags_Closed, stroke(b));
            break;
        }
        case NodeType::Channel:
        {
            const Box b = fit(c, kNodeSize, 10, 6, 38, 42);
            const float w = stroke(b);
            dl->AddLine(b.at(24, 20), b.at(24, 42), col, w);
            arc(dl, b, 24, 20, 8, col, w);
            arc(dl, b, 24, 20, 14, col, w);
            dl->AddCircleFilled(b.at(24, 20), 2.5f * b.scale + w * 0.5f, col, 12);
            break;
        }
        case NodeType::FunctionBlock:
        {
            const Box b = fit(c, kNodeSize, 3, 13, 45, 35);
            const float w = stroke(b);
            dl->AddRect(b.at(13, 13), b.at(35, 35), col, 2 * b.scale, 0, w);
            dl->AddLine(b.at(3, 24), b.at(13, 24), col, w);
            dl->AddLine(b.at(35, 24), b.at(45, 24), col, w);
            const ImVec2 arrow[] = {b.at(40, 20), b.at(45, 24), b.at(40, 28)};
            dl->AddPolyline(arrow, 3, col, 0, w);
            break;
        }
        case NodeType::InputPort:
        {
            const Box b = fit(c, kNodeSize, 14, 12, 34, 44);
            const float w = stroke(b);
            dl->AddRect(b.at(14, 20), b.at(34, 36), col, 2 * b.scale, 0, w);
            dl->AddLine(b.at(19, 12), b.at(19, 20), col, w);
            dl->AddLine(b.at(29, 12), b.at(29, 20), col, w);
            dl->AddLine(b.at(24, 36), b.at(24, 44), col, w);
            break;
        }
        case NodeType::Signal:
        {
            const Box b = fit(c, kNodeSize, 6, 15, 42, 33);
            dl->PathLineTo(b.at(6, 24));
            dl->PathBezierCubicCurveTo(b.at(9, 12), b.at(13, 12), b.at(15, 24), 8);
            dl->PathBezierCubicCurveTo(b.at(17, 36), b.at(21, 36), b.at(24, 24), 8);
            dl->PathBezierCubicCurveTo(b.at(27, 12), b.at(31, 12), b.at(33, 24), 8);
            dl->PathBezierCubicCurveTo(b.at(35, 36), b.at(39, 36), b.at(42, 24), 8);
            dl->PathStroke(col, 0, stroke(b));
            break;
        }
    }
}

void deviceState(ImDrawList* dl, ImVec2 c, DevState state)
{
    switch (state)
    {
        case DevState::Connected:
        {
            const Box b = fit(c, kStateSize, 12, 16, 37, 34);
            const ImVec2 pts[] = {b.at(12, 25), b.at(21, 34), b.at(37, 16)};
            dl->AddPolyline(pts, 3, theme::color(Tok::DotGreen), 0, std::max(4.0f * b.scale, theme::pt(1.5f)));
            break;
        }
        case DevState::Reconnecting:
        {
            const float r = theme::pt(kStateSize) * 0.5f;
            const float w = theme::pt(2.0f);
            dl->AddCircle(c, r - w * 0.5f, theme::color(Tok::DotOrange), 24, w);
            break;
        }
        case DevState::Unreachable:
            dl->AddCircleFilled(c, theme::pt(kStateSize) * 0.5f, theme::color(Tok::DotRed), 24);
            break;
        default: dl->AddCircleFilled(c, theme::pt(kStateSize) * 0.5f, theme::color(Tok::DotGrey), 24); break;
    }
}

void disclosure(ImDrawList* dl, ImVec2 c, bool expanded, float alpha)
{
    const ImU32 col = theme::color(Tok::Accent, alpha);
    const float s = theme::pt(kDisclosureSize) / 16.0f;
    if (expanded)
        dl->AddTriangleFilled(ImVec2(c.x - 8 * s, c.y - 6 * s), ImVec2(c.x + 8 * s, c.y - 6 * s), ImVec2(c.x, c.y + 6 * s), col);
    else
        dl->AddTriangleFilled(ImVec2(c.x - 6 * s, c.y - 9 * s), ImVec2(c.x + 6 * s, c.y), ImVec2(c.x - 6 * s, c.y + 9 * s), col);
}

void statusDot(ImDrawList* dl, ImVec2 c, Dot dot)
{
    Tok t = Tok::DotGreen;
    switch (dot)
    {
        case Dot::Grey: t = Tok::DotGrey; break;
        case Dot::Orange: t = Tok::DotOrange; break;
        case Dot::Red: t = Tok::DotRed; break;
        default: break;
    }
    dl->AddCircleFilled(c, theme::pt(kDotSize) * 0.5f, theme::color(t), 16);
}

const char* deviceStateName(DevState state)
{
    switch (state)
    {
        case DevState::Disconnected: return "Disconnected";
        case DevState::Connecting: return "Connecting";
        case DevState::Connected: return "Connected";
        case DevState::Reconnecting: return "Reconnecting";
        case DevState::Unreachable: return "Unreachable";
        case DevState::Disconnecting: return "Disconnecting";
    }
    return "";
}
}
