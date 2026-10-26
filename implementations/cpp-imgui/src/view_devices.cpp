#include "app.h"
#include "format.h"
#include "glyphs.h"
#include "ui.h"
#include <algorithm>
#include <cmath>

void App::draw()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    drawTabStrip();
    switch (tab_)
    {
        case Tab::Devices: drawDevicesTab(); break;
        case Tab::Configuration: drawConfigurationTab(); break;
        case Tab::LiveView: drawLiveTab(); break;
    }
    ImGui::End();
    drawModals();
}

void App::drawTabStrip()
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* labels[] = {"Devices", "Configuration", "Live View"};
    const float h = ImGui::GetFrameHeight() + theme::pt(4);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    float x = start.x;
    for (int i = 0; i < 3; ++i)
    {
        const float w = ImGui::CalcTextSize(labels[i]).x + theme::pt(28);
        ImGui::SetCursorScreenPos(ImVec2(x, start.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##tab", ImVec2(w, h)) && static_cast<int>(tab_) != i)
        {
            tab_ = static_cast<Tab>(i);
            saveSettings();
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool active = static_cast<int>(tab_) == i;
        const ImVec2 a(x, start.y), b(x + w, start.y + h);
        dl->AddRectFilled(a, b, active ? theme::color(Tok::Accent, 0.18f) : theme::color(hovered ? Tok::Field : Tok::Panel),
                          theme::pt(4), ImDrawFlags_RoundCornersTop);
        dl->AddRect(a, b, theme::color(active ? Tok::Accent : Tok::Separator), theme::pt(4), ImDrawFlags_RoundCornersTop,
                    std::max(1.0f, theme::pt(1.0f)));
        const ImVec2 ts = ImGui::CalcTextSize(labels[i]);
        dl->AddText(ImVec2(x + (w - ts.x) * 0.5f, start.y + (h - ts.y) * 0.5f), theme::color(active ? Tok::Accent : Tok::TextDim),
                    labels[i]);
        if (active)
            dl->AddLine(ImVec2(a.x, b.y - 1), ImVec2(b.x, b.y - 1), theme::color(Tok::Accent), theme::pt(2));
        x += w + theme::pt(8);
    }

    const char* themeLabel = theme::mode() == ThemeMode::Dark ? "Theme: Dark" : "Theme: Light";
    const float comboW = ImGui::CalcTextSize("Theme: Light").x + ImGui::GetFrameHeight() + theme::pt(16);
    const float right = start.x + ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos(ImVec2(right - comboW, start.y + (h - ImGui::GetFrameHeight()) * 0.5f));
    ImGui::SetNextItemWidth(comboW);
    if (ImGui::BeginCombo("##theme", themeLabel))
    {
        ui::escapeClosesPopup();
        for (ThemeMode m : {ThemeMode::Dark, ThemeMode::Light})
            if (ImGui::Selectable(m == ThemeMode::Dark ? "Dark" : "Light", theme::mode() == m) && theme::mode() != m)
            {
                theme::setMode(m);
                theme::applyStyle();
                saveSettings();
            }
        ImGui::EndCombo();
    }
    const float lineY = start.y + h;
    dl->AddLine(ImVec2(ImGui::GetWindowPos().x, lineY), ImVec2(right, lineY), theme::color(Tok::Separator),
                std::max(1.0f, theme::pt(1.0f)));
    ImGui::SetCursorScreenPos(ImVec2(start.x, lineY + theme::pt(6)));
}

void App::drawDevicesTab()
{
    const auto ordered = orderedEntries();
    int connected = 0;
    for (const DeviceEntry* e : ordered)
        if (e->state == DevState::Connected || e->state == DevState::Reconnecting)
            ++connected;

    const bool scanning = discoveryInFlight_ || startupInFlight_;
    if (ui::button("Rescan", !scanning, scanning, ImVec2(ui::buttonWidth("Rescan"), 0)))
        startDiscovery();
    ImGui::SameLine();
    if (ui::button("Add device…"))
    {
        addDeviceText_.clear();
        openModal(ModalKind::AddDevice);
    }
    ImGui::SameLine();
    const std::string summary = std::to_string(ordered.size()) + (ordered.size() == 1 ? " device, " : " devices, ") +
                                std::to_string(connected) + " connected";
    const float sw = ImGui::CalcTextSize(summary.c_str()).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - sw));
    ImGui::AlignTextToFramePadding();
    ui::text(Tok::TextDim, summary);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::colorV(Tok::Panel));
    ImGui::BeginChild("##devicelist", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    if (ordered.empty())
    {
        const ImVec2 a = ImGui::GetWindowPos();
        const ImVec2 b(a.x + ImGui::GetWindowSize().x, a.y + ImGui::GetWindowSize().y);
        ui::centeredText(a, b, Tok::TextDisabled,
                         scanning ? "Scanning for devices…"
                                  : "No devices found. Use Rescan, or Add device… to enter a connection string.");
        ImGui::EndChild();
        return;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rowH = ui::controlRowHeight();
    const float btnW = ui::buttonWidth("Disconnect") + theme::pt(8);
    for (DeviceEntry* e : ordered)
    {
        ImGui::PushID(e->connStr.c_str());
        const ImVec2 rowMin = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const ImVec2 rowMax(rowMin.x + width, rowMin.y + rowH);
        const bool inFlight = e->state == DevState::Connecting || e->state == DevState::Disconnecting ||
                              busy("device:" + e->connStr);

        ImGui::SetNextItemAllowOverlap();
        if (ImGui::InvisibleButton("##row", ImVec2(width, rowH)))
        {
            selectedDevice_ = e->connStr;
            if ((e->state == DevState::Connected || e->state == DevState::Reconnecting))
            {
                for (int r : model_.roots)
                    if (model_.nodes[static_cast<size_t>(r)].connStr == e->connStr)
                    {
                        publishIdentity(&model_.nodes[static_cast<size_t>(r)]);
                        devicePublished_ = e->connStr;
                        devicePublishedVersion_ = shared_.version;
                    }
            }
        }
        if (selectedDevice_ == e->connStr)
            dl->AddRectFilled(rowMin, rowMax, theme::color(Tok::Accent, 0.18f), theme::pt(3));

        const ImVec2 glyphCenter(rowMin.x + theme::pt(16), rowMin.y + rowH * 0.5f);
        ImGui::SetCursorScreenPos(ImVec2(glyphCenter.x - theme::pt(9), rowMin.y + (rowH - theme::pt(18)) * 0.5f));
        const bool glyphClicked = ImGui::InvisibleButton("##glyph", ImVec2(theme::pt(18), theme::pt(18)));
        if (ImGui::IsItemHovered())
        {
            std::string tip = glyph::deviceStateName(e->state);
            if (e->state == DevState::Unreachable)
                tip += "\n" + (e->lastError.empty() ? std::string("No error message.") : e->lastError) +
                       "\nClick to retry now.";
            ui::tooltip(tip);
        }
        glyph::deviceState(dl, glyphCenter, e->state == DevState::Connecting || e->state == DevState::Disconnecting
                                                ? (e->device.assigned() ? DevState::Connected : DevState::Disconnected)
                                                : e->state);

        std::string stateText;
        switch (e->state)
        {
            case DevState::Connecting: stateText = "Connecting…"; break;
            case DevState::Disconnecting: stateText = "Disconnecting…"; break;
            case DevState::Reconnecting: stateText = "Reconnecting…"; break;
            case DevState::Unreachable:
            {
                const double remaining = std::max(0.0, e->nextRetry - now_);
                stateText = "Unreachable, retrying in " + std::to_string(static_cast<int>(std::ceil(remaining))) + " s";
                break;
            }
            default: break;
        }
        if (e->viewOnly && (e->state == DevState::Connected || e->state == DevState::Reconnecting))
            stateText += stateText.empty() ? "view only" : ", view only";

        const float textY = rowMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
        const float x0 = rowMin.x + theme::pt(32);
        const float avail = std::max(0.0f, width - theme::pt(32) - btnW - theme::pt(16));
        const float nameW = avail * 0.36f, stateW = avail * 0.24f, connW = avail - nameW - stateW;
        dl->AddText(ImVec2(x0, textY), theme::color(Tok::Text), ui::ellipsize(e->name, nameW - theme::pt(8)).c_str());
        dl->AddText(ImVec2(x0 + nameW, textY), theme::color(Tok::TextDim),
                    ui::ellipsize(stateText, stateW - theme::pt(8)).c_str());
        dl->AddText(ImVec2(x0 + nameW + stateW, textY), theme::color(Tok::TextDim),
                    ui::ellipsize(e->connStr, connW - theme::pt(8)).c_str());

        const bool connectedLike = e->state == DevState::Connected || e->state == DevState::Reconnecting ||
                                   e->state == DevState::Unreachable;
        const char* label = connectedLike || e->state == DevState::Disconnecting ? "Disconnect" : "Connect";
        ImGui::SetCursorScreenPos(ImVec2(rowMax.x - btnW - theme::pt(8), rowMin.y + (rowH - ImGui::GetFrameHeight()) * 0.5f));
        const bool buttonClicked = ui::button(label, !inFlight, inFlight, ImVec2(btnW, 0));

        if (buttonClicked)
        {
            if (connectedLike)
                requestDisconnect(e->connStr);
            else
                connectDevice(e->connStr, false);
        }
        else if (glyphClicked && !inFlight)
        {
            if (e->state == DevState::Unreachable)
            {
                e->retryIndex = -1;
                e->nextRetry = 0.0;
                connectDevice(e->connStr, true);
                busyKeys_.insert("retry:" + e->connStr);
            }
            else if (connectedLike)
                requestDisconnect(e->connStr);
            else
                connectDevice(e->connStr, false);
        }
        ImGui::SetCursorScreenPos(ImVec2(rowMin.x, rowMax.y));
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::EndChild();
}
