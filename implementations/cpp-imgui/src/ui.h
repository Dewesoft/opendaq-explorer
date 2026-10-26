#pragma once
#include "theme.h"
#include <imgui.h>
#include <string>
#include <vector>

namespace ui
{
void setFonts(ImFont* base, ImFont* large);
ImFont* largeFont();

// Rendered text height plus 4 points: the floor for every list and tree row.
float rowHeight();
// A row carrying a framed control: the control's height plus the same padding.
float controlRowHeight();

std::string ellipsize(const std::string& text, float maxWidth);
void text(Tok token, const std::string& s);
void tooltip(const std::string& s);
// Hover tooltip for the last item.
void itemTooltip(const std::string& s);

// A button in the normal style; a busy button shows an ellipsis at its own size and is disabled.
bool button(const char* label, bool enabled = true, bool busy = false, ImVec2 size = ImVec2(0, 0));
// A button drawn in a status pair: border and text in the light tone, body in the dark tone.
bool pairButton(const char* label, Severity severity, bool enabled = true, bool busy = false, ImVec2 size = ImVec2(0, 0));
float buttonWidth(const char* label);

// A draggable divider. Returns true on the frame the drag ends.
bool splitter(const char* id, bool vertical, float thickness, float length, float* position, float minBefore,
              float minAfter, float total);

// Text that wraps within the available width and offers "Copy" on right-click.
void copyable(const std::string& id, const std::string& s, Tok token = Tok::Text, bool wrap = true);
void copyMenuForLastItem(const std::string& id, const std::string& s);
// Closes the current popup on Escape; called inside every popup the application opens.
void escapeClosesPopup();

void verticalSeparator(float height);
void centeredText(ImVec2 min, ImVec2 max, Tok token, const std::string& s);
}
