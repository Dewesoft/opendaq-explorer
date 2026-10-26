#pragma once
#include "tree_model.h"
#include <imgui.h>

// One drawing routine per glyph of the glyph sheet, drawn from primitives at reference sizes.
namespace glyph
{
constexpr float kNodeSize = 12.0f;
constexpr float kStateSize = 10.0f;
constexpr float kDotSize = 6.0f;
constexpr float kDisclosureSize = 8.0f;

void node(ImDrawList* dl, ImVec2 center, NodeType type);
void deviceState(ImDrawList* dl, ImVec2 center, DevState state);
void disclosure(ImDrawList* dl, ImVec2 center, bool expanded, float alpha = 1.0f);
void statusDot(ImDrawList* dl, ImVec2 center, Dot dot);
const char* deviceStateName(DevState state);
}
