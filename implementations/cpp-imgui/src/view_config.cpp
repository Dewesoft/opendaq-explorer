#include "app.h"
#include "format.h"
#include "glyphs.h"
#include "ui.h"
#include <algorithm>
#include <cmath>
#include <imgui_stdlib.h>

namespace
{
// Lays toolbar items left to right and wraps to a new row when one does not fit.
class Flow
{
public:
    explicit Flow(float right)
        : right_(right)
    {
    }
    void next(float width)
    {
        if (!first_)
        {
            const float x = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x;
            if (x + width <= right_)
                ImGui::SameLine();
        }
        first_ = false;
    }

private:
    float right_;
    bool first_ = true;
};

void readOnlyBox(const std::string& text, float width, const std::string& reason)
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(width, ImGui::GetFrameHeight());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), theme::color(Tok::Field), ImGui::GetStyle().FrameRounding);
    const std::string shown = ui::ellipsize(text, width - ImGui::GetStyle().FramePadding.x * 2);
    dl->AddText(ImVec2(pos.x + ImGui::GetStyle().FramePadding.x, pos.y + ImGui::GetStyle().FramePadding.y),
                theme::color(Tok::ReadOnlyText), shown.c_str());
    ImGui::Dummy(size);
    if (!reason.empty())
        ui::itemTooltip(reason);
}

bool hasStatusDot(NodeType t)
{
    return t == NodeType::Channel || t == NodeType::FunctionBlock || t == NodeType::InputPort || t == NodeType::Signal;
}

Severity primarySeverity(const std::vector<StatusEntry>& statuses, std::string& message)
{
    const StatusEntry* primary = nullptr;
    for (const auto& s : statuses)
        if (s.name == "ComponentStatus")
            primary = &s;
    if (!primary && !statuses.empty())
        primary = &statuses.front();
    if (!primary)
        return Severity::None;
    message = primary->message.empty() ? primary->value : primary->message;
    return theme::severityFromName(primary->value.c_str());
}
}

void App::drawConfigurationTab()
{
    drawConfigToolbar();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float split = theme::pt(4);
    const float minPane = theme::pt(120);
    const float total = avail.x;
    float p0 = configFrac_[0] * total;
    float p1 = configFrac_[1] * total;

    ImGui::BeginChild("##col1", ImVec2(p0, avail.y), ImGuiChildFlags_None);
    ui::text(Tok::Text, "Device tree");
    drawConfigTree(ImGui::GetContentRegionAvail().y);
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    float left0 = p0;
    bool released = ui::splitter("##split1", true, split, avail.y, &left0, minPane, minPane * 2 + split, total);
    ImGui::SameLine(0, 0);
    ImGui::BeginChild("##col2", ImVec2(p1 - p0 - split, avail.y), ImGuiChildFlags_None);
    drawPropertyEditor();
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    float left1 = p1 - split;
    const bool released2 = ui::splitter("##split2", true, split, avail.y, &left1, p0 + split + minPane, minPane, total);
    ImGui::SameLine(0, 0);
    ImGui::BeginChild("##col3", ImVec2(0, avail.y), ImGuiChildFlags_None);
    drawPreviewColumn();
    ImGui::EndChild();

    if (total > 0)
    {
        configFrac_[0] = left0 / total;
        configFrac_[1] = std::max(configFrac_[0] + (minPane + split) / total, (left1 + split) / total);
    }
    if (released || released2)
    {
        settings_.set("layout/configColumns", fmt_util::plain(std::round(configFrac_[0] * 10000.0) / 10000.0) + "," +
                                                  fmt_util::plain(std::round(configFrac_[1] * 10000.0) / 10000.0));
        saveSettings();
    }
}

void App::drawConfigToolbar()
{
    const ToolbarState& t = toolbar_;
    const Node* n = model_.at(configIndex_);
    const bool sel = t.hasSelection && n;
    const bool blocked = !sel || t.reconnecting;
    const bool canWrite = !blocked && !t.viewOnly && !t.locked;
    const bool modeLockUsable = !blocked && !t.viewOnly;
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const float fh = ImGui::GetFrameHeight();
    Flow flow(right);

    if (!t.modes.empty() || !sel)
    {
        flow.next(ImGui::CalcTextSize("Mode").x);
        ImGui::AlignTextToFramePadding();
        ui::text(sel ? Tok::Text : Tok::TextDisabled, "Mode");
        const float comboW = theme::pt(130);
        flow.next(comboW);
        ImGui::SetNextItemWidth(comboW);
        const bool modeBusy = busy("mode");
        ImGui::BeginDisabled(!modeLockUsable || modeBusy || t.modes.empty());
        const std::string preview = modeBusy ? t.currentMode + " …" : t.currentMode;
        if (ImGui::BeginCombo("##mode", preview.c_str()))
        {
            ui::escapeClosesPopup();
            for (const auto& m : t.modes)
                if (ImGui::Selectable(m.c_str(), m == t.currentMode) && m != t.currentMode)
                {
                    daq::DevicePtr device = t.device;
                    CmdResult seed;
                    seed.title = "Set operation mode failed";
                    post(Cmd::SetMode, "mode", [device, m](CmdResult&) {
                        device.setOperationMode(daq::OperationModeTypeFromString(m));
                    }, seed);
                }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
    }
    {
        const char* label = t.locked ? "Unlock" : "Lock";
        flow.next(ui::buttonWidth("Unlock"));
        const bool clicked = t.locked ? ui::pairButton(label, Severity::Warning, modeLockUsable, busy("lock"),
                                                       ImVec2(ui::buttonWidth("Unlock"), 0))
                                      : ui::button(label, modeLockUsable, busy("lock"), ImVec2(ui::buttonWidth("Unlock"), 0));
        if (clicked)
        {
            daq::DevicePtr device = t.device;
            const bool lock = !t.locked;
            CmdResult seed;
            seed.title = lock ? "Lock failed" : "Unlock failed";
            post(Cmd::SetLock, "lock", [device, lock](CmdResult&) { lock ? device.lock() : device.unlock(); }, seed);
        }
    }
    flow.next(theme::pt(9));
    ui::verticalSeparator(fh);

    const bool hostSelected = sel && n->type == NodeType::FunctionBlock && n->isHost;
    const std::vector<sdk::FbType>& addTypes = hostSelected ? n->fbTypes : t.deviceTypes;
    flow.next(ui::buttonWidth("Add function block…"));
    if (ui::button("Add function block…", canWrite && !addTypes.empty(), busy("addfb")))
    {
        addFbTypes_ = addTypes;
        addFbChoice_ = addFbTypes_.empty() ? -1 : 0;
        addFbForInstance_ = false;
        if (hostSelected)
        {
            addFbTarget_ = n->component;
            addFbTargetId_ = n->globalId;
        }
        else
        {
            addFbTarget_ = t.device;
            addFbTargetId_.clear();
        }
        openModal(ModalKind::AddFunctionBlock);
    }
    const bool removable = sel && n->type == NodeType::FunctionBlock;
    flow.next(ui::buttonWidth("Remove function block"));
    if (ui::button("Remove function block", canWrite && removable, busy("removefb")))
    {
        int parent = n->parent;
        while (parent >= 0 && model_.nodes[static_cast<size_t>(parent)].type == NodeType::Folder)
            parent = model_.nodes[static_cast<size_t>(parent)].parent;
        const Node* p = model_.at(parent);
        if (p)
        {
            daq::ComponentPtr parentComp = p->component;
            daq::FunctionBlockPtr fb = n->component.asPtrOrNull<daq::IFunctionBlock>();
            const std::string pGid = p->globalId, pName = p->name, pConn = p->connStr;
            confirmText_ = "Remove function block \"" + n->name + "\"?";
            confirmSubjectId_ = n->globalId;
            confirmAction_ = [this, parentComp, fb, pGid, pName, pConn] {
                CmdResult seed;
                seed.title = "Remove function block failed";
                seed.gid = pGid;
                seed.name = pName;
                seed.connStr = pConn;
                post(Cmd::RemoveFunctionBlock, "removefb", [parentComp, fb](CmdResult&) {
                    if (auto dev = parentComp.asPtrOrNull<daq::IDevice>(); dev.assigned())
                        dev.removeFunctionBlock(fb);
                    else
                        parentComp.asPtr<daq::IFunctionBlock>().removeFunctionBlock(fb);
                }, seed);
            };
            openModal(ModalKind::Confirm);
        }
    }
    flow.next(ui::buttonWidth("Load…"));
    if (ui::button("Load…", canWrite && t.device.assigned(), busy("config")))
    {
        fileAction_ = FileAction::Load;
        fileDevice_ = t.device;
    }
    flow.next(ui::buttonWidth("Save…"));
    if (ui::button("Save…", !blocked && t.device.assigned(), busy("config")))
    {
        fileAction_ = FileAction::Save;
        fileDevice_ = t.device;
    }
    flow.next(theme::pt(9));
    ui::verticalSeparator(fh);

    const bool hasComponent = sel && n->type != NodeType::Folder && n->component.assigned();
    const float activeW = ui::buttonWidth("Inactive");
    flow.next(activeW);
    const bool activeClicked =
        hasComponent && t.active ? ui::pairButton("Active", Severity::Ok, canWrite, busy("active"), ImVec2(activeW, 0))
                                 : ui::button(hasComponent && !t.active ? "Inactive" : "Active", canWrite && hasComponent,
                                              busy("active"), ImVec2(activeW, 0));
    if (activeClicked)
    {
        daq::ComponentPtr comp = n->component;
        const bool target = !t.active;
        CmdResult seed;
        seed.title = "Changing the active state failed";
        post(Cmd::SetActive, "active", [comp, target](CmdResult&) { comp.setActive(target); }, seed);
    }
    flow.next(ui::buttonWidth("Info…"));
    if (ui::button("Info…", hasComponent && !t.reconnecting))
        openInfo(0);
    std::string message;
    const Severity sev = primarySeverity(t.statuses, message);
    const std::string statusLabel = t.statuses.empty() ? std::string("Status") : "Status: " + message;
    const float statusW = std::min(ui::buttonWidth(statusLabel.c_str()), right - ImGui::GetWindowPos().x - theme::pt(16));
    flow.next(statusW);
    const std::string shownLabel = ui::ellipsize(statusLabel, statusW - ImGui::GetStyle().FramePadding.x * 2) + "##status";
    if (ui::pairButton(shownLabel.c_str(), sev, hasComponent && !t.statuses.empty() && !t.reconnecting, false,
                       ImVec2(statusW, 0)))
        openInfo(1);
    if (!t.statuses.empty())
        ui::itemTooltip(statusLabel);
    ImGui::Spacing();
}

void App::drawConfigTree(float height)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::colorV(Tok::Panel));
    ImGui::BeginChild("##cfgtree", ImVec2(0, height), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    if (model_.roots.empty())
    {
        ImGui::PushTextWrapPos(0.0f);
        ui::text(Tok::TextDisabled, "No devices connected. Connect one on the Devices tab.");
        ImGui::PopTextWrapPos();
    }
    else
        drawTreeRows(false, ImGui::GetContentRegionAvail().x);
    ImGui::EndChild();
}

void App::drawTreeRows(bool live, float width)
{
    auto& expanded = live ? liveExpanded_ : configExpanded_;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rowH = ui::rowHeight();
    const float indent = theme::pt(16);
    bool toggled = false;

    std::function<void(int, int, bool)> drawNode = [&](int index, int depth, bool dimmed) {
        const Node& n = model_.nodes[static_cast<size_t>(index)];
        const std::vector<int>& kids = live ? liveKids_[static_cast<size_t>(index)] : n.children;
        const bool defaultOpen = live ? (n.type == NodeType::Device || n.type == NodeType::Channel ||
                                         n.type == NodeType::FunctionBlock)
                                      : (n.type == NodeType::Device || n.type == NodeType::Folder);
        auto it = expanded.find(n.pathKey);
        const bool open = it == expanded.end() ? defaultOpen : it->second;
        const bool notConnected = n.type == NodeType::Device && n.deviceState != DevState::Connected;
        const bool dim = dimmed || (n.type == NodeType::Device && n.deviceState != DevState::Connected);

        ImGui::PushID(n.pathKey.c_str());
        const ImVec2 rowMin = ImGui::GetCursorScreenPos();
        const ImVec2 rowMax(rowMin.x + width, rowMin.y + rowH);
        ImGui::SetNextItemAllowOverlap();
        const bool rowClicked = ImGui::InvisibleButton("##row", ImVec2(width, rowH));
        const bool rowDouble = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        const bool selected = live ? index == liveIndex_ : index == configIndex_;
        if (selected)
            dl->AddRectFilled(rowMin, rowMax, theme::color(Tok::Accent, 0.18f));

        float x = rowMin.x + theme::pt(4) + depth * indent;
        const float cy = rowMin.y + rowH * 0.5f;
        bool triangleClicked = false;
        if (!kids.empty())
        {
            ImGui::SetCursorScreenPos(ImVec2(x, rowMin.y));
            triangleClicked = ImGui::InvisibleButton("##tri", ImVec2(theme::pt(14), rowH));
            glyph::disclosure(dl, ImVec2(x + theme::pt(6), cy), open);
        }
        x += theme::pt(14);
        if (!live && hasStatusDot(n.type))
        {
            const ImVec2 c(x + theme::pt(5), cy);
            glyph::statusDot(dl, c, n.dot);
            if (ImGui::IsMouseHoveringRect(ImVec2(c.x - theme::pt(5), rowMin.y), ImVec2(c.x + theme::pt(5), rowMax.y)) &&
                ImGui::IsWindowHovered())
                ui::tooltip(n.dotTooltip);
            x += theme::pt(12);
        }
        glyph::node(dl, ImVec2(x + theme::pt(7), cy), n.type);
        x += theme::pt(18);
        const float textY = rowMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
        const float textRight = rowMax.x - theme::pt(4) - (notConnected ? theme::pt(18) : 0.0f);
        const std::string label = ui::ellipsize(n.name, textRight - x);
        if (n.type == NodeType::Device)
            dl->AddText(ImVec2(x, textY), theme::color(dim && n.parent >= 0 ? Tok::TextDisabled : Tok::Accent),
                         label.c_str());
        else
            dl->AddText(ImVec2(x, textY), theme::color(dim ? Tok::TextDisabled : Tok::Text), label.c_str());
        if (notConnected)
        {
            const float gx = x + ImGui::CalcTextSize(label.c_str()).x + theme::pt(12);
            glyph::deviceState(dl, ImVec2(gx, cy), n.deviceState);
            if (ImGui::IsMouseHoveringRect(ImVec2(gx - theme::pt(6), rowMin.y), ImVec2(gx + theme::pt(6), rowMax.y)) &&
                ImGui::IsWindowHovered())
                ui::tooltip(glyph::deviceStateName(n.deviceState));
        }
        ImGui::SetCursorScreenPos(ImVec2(rowMin.x, rowMax.y));
        ImGui::PopID();

        if (triangleClicked || (rowDouble && !kids.empty()))
        {
            expanded[n.pathKey] = !open;
            toggled = true;
        }
        else if (rowClicked)
        {
            if (!live)
            {
                if (index != configIndex_)
                    selectConfigNode(index);
            }
            else if (n.type == NodeType::Signal)
            {
                if (index != liveIndex_)
                    selectLiveNode(index);
            }
            else if (n.type == NodeType::Channel || n.type == NodeType::FunctionBlock)
            {
                const int s = firstLiveSignal(index);
                if (s >= 0 && s != liveIndex_)
                    selectLiveNode(s);
            }
        }
        if (open)
            for (int c : kids)
                drawNode(c, depth + 1, dim);
    };
    for (int r : model_.roots)
        drawNode(r, 0, false);
    ImGui::Dummy(ImVec2(0, 0));
    if (toggled)
        storeExpansion(live);
}

void App::drawPropertyEditor()
{
    const Node* n = model_.at(configIndex_);
    std::string header = "Properties";
    const bool viewOnly = n && deviceViewOnly(*n);
    const bool locked = n && toolbar_.locked;
    const bool reconnecting = n && toolbar_.reconnecting;
    if (viewOnly)
        header += " (view only)";
    else if (locked)
        header += " (locked)";
    if (reconnecting)
        header += " (reconnecting)";
    if (n && liveUpdatesUnavailable_)
        header += " (live updates unavailable)";
    ui::text(Tok::Text, header);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::colorV(Tok::Panel));
    ImGui::BeginChild("##props", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    if (model_.roots.empty())
    {
        ImGui::EndChild();
        return;
    }
    if (!n)
        ui::text(Tok::TextDisabled, "Select a component");
    else if (n->type == NodeType::Folder)
    {
        ui::text(Tok::Text, n->name);
        ui::text(Tok::TextDisabled, "Folders have no properties");
    }
    else if (n->type == NodeType::Signal)
        ui::text(Tok::TextDisabled, "Signals have no properties");
    else if (snapshot_.rows.empty())
        ui::text(Tok::TextDisabled, "No properties");
    else
    {
        std::string reason;
        if (viewOnly)
            reason = "The device is view only.";
        else if (locked)
            reason = "The device is locked.";
        else if (reconnecting)
            reason = "The device is reconnecting.";
        propMenuId_ = ImGui::GetID("##propmenu");
        ImGui::BeginDisabled(reconnecting);
        drawPropertyRows(snapshot_.rows, 0, viewOnly || locked || reconnecting, reason);
        ImGui::EndDisabled();
        drawPropertyMenu(menuRow_);
    }
    ImGui::EndChild();
}

void App::drawPropertyRows(const std::vector<PropRow>& rows, int depth, bool readOnlyAll, const std::string& reason)
{
    for (const auto& row : rows)
        drawPropertyRow(row, depth, readOnlyAll, reason);
}

void App::drawPropertyRow(const PropRow& row, int depth, bool readOnlyAll, const std::string& reason)
{
    ImGui::PushID(row.path.c_str());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float indent = theme::pt(14) * static_cast<float>(depth);
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    const float rowH = ui::controlRowHeight();

    if (row.isGroup())
    {
        const std::string key = snapshotFor_ + '\x1f' + row.path;
        const bool open = !collapsedGroups_.count(key);
        const ImVec2 a(rowMin.x + indent, rowMin.y + theme::pt(1));
        const ImVec2 b(rowMin.x + width, rowMin.y + rowH - theme::pt(1));
        if (ImGui::InvisibleButton("##group", ImVec2(width, rowH)))
        {
            if (open)
                collapsedGroups_.insert(key);
            else
                collapsedGroups_.erase(key);
            settings_.setList("properties/collapsedGroups",
                              std::vector<std::string>(collapsedGroups_.begin(), collapsedGroups_.end()));
            saveSettings();
        }
        dl->AddRectFilled(a, b, theme::color(Tok::Field), theme::pt(2));
        glyph::disclosure(dl, ImVec2(a.x + theme::pt(10), (a.y + b.y) * 0.5f), open);
        dl->AddText(ImVec2(a.x + theme::pt(20), rowMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f),
                    theme::color(Tok::Accent), row.name.c_str());
        if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
        {
            menuRow_ = row;
            ImGui::OpenPopup(propMenuId_);
        }
        if (open)
        {
            if (row.type == daq::ctObject)
                drawPropertyRows(row.children, depth + 1, readOnlyAll, reason);
            else
                for (size_t i = 0; i < row.fields.size(); ++i)
                {
                    const StructField& f = row.fields[i];
                    const std::string fieldKey = row.path + "/" + f.name;
                    ImGui::PushID(static_cast<int>(i));
                    const ImVec2 fmin = ImGui::GetCursorScreenPos();
                    const float labelW = theme::pt(150);
                    const float fieldX = fmin.x + labelW;
                    dl->AddText(ImVec2(fmin.x + indent + theme::pt(14), fmin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f),
                                theme::color(Tok::Text),
                                ui::ellipsize(f.name, labelW - indent - theme::pt(20)).c_str());
                    ImGui::SetCursorScreenPos(ImVec2(fieldX, fmin.y + theme::pt(2)));
                    const bool ro = readOnlyAll || row.readOnly;
                    const std::string why = !reason.empty() ? reason : (row.readOnly ? "The property is read-only." : "");
                    const size_t fieldIndex = i;
                    drawTextField(row, fieldKey, f.text, ro, why, std::max(theme::pt(60), width - labelW - theme::pt(8)),
                                  [this, &row, fieldIndex](const std::string& text) {
                                      Parsed p = structWithField(row, fieldIndex, text);
                                      if (!p.ok)
                                      {
                                          rowMessages_[row.path] = {p.message, true, row.text};
                                          return;
                                      }
                                      editPath_.clear();
                                      writeProperty(row, p.value, std::string());
                                  });
                    ImGui::SetCursorScreenPos(ImVec2(fmin.x, fmin.y + rowH));
                    ImGui::PopID();
                }
        }
        if (auto it = rowMessages_.find(row.path); it != rowMessages_.end() && row.type == daq::ctStruct)
        {
            ImGui::PushTextWrapPos(0.0f);
            ui::text(it->second.error ? Tok::ErrText : Tok::WarnText, it->second.text);
            ImGui::PopTextWrapPos();
        }
        ImGui::PopID();
        return;
    }

    const bool ro = readOnlyAll || (row.readOnly && !row.isCallable());
    const std::string why = !reason.empty() ? reason : (row.readOnly ? "The property is read-only." : std::string());
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##rowhit", ImVec2(width, rowH));
    const bool rowRightClick = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) &&
                               ImGui::IsMouseReleased(ImGuiMouseButton_Right);

    if (row.isCallable())
    {
        ImGui::SetCursorScreenPos(ImVec2(rowMin.x + indent, rowMin.y + theme::pt(2)));
        const std::string label = row.args.empty() ? row.name : row.name + "…";
        const float w = width - indent;
        if (readOnlyAll)
            readOnlyBox(label, w, reason);
        else
        {
            if (ui::button((label + "##call").c_str(), row.argsValid, busy("call:" + row.path), ImVec2(w, 0)))
            {
                callable_ = CallableState{};
                callable_.path = row.path;
                callable_.title = row.name;
                callable_.row = row;
                callable_.componentId = selectedComponentId_;
                callable_.argText.assign(row.args.size(), std::string());
                callable_.argError.assign(row.args.size(), std::string());
                openModal(ModalKind::Callable);
                if (row.args.empty())
                    invokeCallable(callable_);
            }
            if (!row.argsValid)
                ui::itemTooltip(row.argsProblem);
        }
    }
    else
    {
        const float labelW = theme::pt(150);
        dl->AddText(ImVec2(rowMin.x + indent + theme::pt(4), rowMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f),
                    theme::color(Tok::Text), ui::ellipsize(row.name, labelW - indent - theme::pt(10)).c_str());
        ImGui::SetCursorScreenPos(ImVec2(rowMin.x + labelW, rowMin.y + theme::pt(2)));
        drawPropertyField(row, ro, why, std::max(theme::pt(60), width - labelW - theme::pt(4)));
    }
    ImGui::SetCursorScreenPos(ImVec2(rowMin.x, rowMin.y + rowH));
    if (auto it = rowMessages_.find(row.path); it != rowMessages_.end())
    {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + theme::pt(150));
        ImGui::PushTextWrapPos(0.0f);
        ui::text(it->second.error ? Tok::ErrText : Tok::WarnText, it->second.text);
        ImGui::PopTextWrapPos();
    }
    const ImVec2 rowMax(rowMin.x + width, ImGui::GetCursorScreenPos().y);
    if (rowRightClick || (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsWindowHovered() &&
                          ImGui::IsMouseHoveringRect(rowMin, rowMax)))
    {
        menuRow_ = row;
        ImGui::OpenPopup(propMenuId_);
    }
    ImGui::PopID();
}

void App::drawPropertyField(const PropRow& row, bool readOnly, const std::string& reason, float width)
{
    const bool rowBusy = busy("prop:" + row.path);
    const float arrowW = ImGui::GetFrameHeight();
    const bool hasUnit = !row.unit.empty() && (row.type == daq::ctFloat || row.type == daq::ctInt);
    const float unitW = hasUnit ? ImGui::CalcTextSize(row.unit.c_str()).x + theme::pt(8) : 0.0f;

    if (row.isSelection || row.type == daq::ctEnumeration)
    {
        std::vector<std::string> labels;
        int current = -1;
        if (row.isSelection)
        {
            for (const auto& e : row.selection)
                labels.push_back(e.label);
            current = row.selectedIndex;
        }
        else
            for (size_t i = 0; i < row.enumNames.size(); ++i)
            {
                labels.push_back(row.enumNames[i]);
                if (row.enumNames[i] == row.text)
                    current = static_cast<int>(i);
            }
        const std::string preview = rowBusy ? row.text + " …" : row.text;
        if (readOnly)
        {
            readOnlyBox(row.text, width, reason);
            return;
        }
        ImGui::SetNextItemWidth(width);
        ImGui::BeginDisabled(rowBusy);
        if (ImGui::BeginCombo("##sel", preview.c_str()))
        {
            ui::escapeClosesPopup();
            for (size_t i = 0; i < labels.size(); ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(labels[i].c_str(), static_cast<int>(i) == current) && static_cast<int>(i) != current)
                {
                    if (row.isSelection)
                        writeProperty(row, row.selection[i].key, std::string());
                    else
                    {
                        daq::TypeManagerPtr tm = typeManager_;
                        const std::string typeName = row.enumTypeName, value = labels[i];
                        writeProperty(row, daq::Enumeration(typeName, value, tm), std::string());
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        return;
    }

    switch (row.type)
    {
        case daq::ctBool:
        {
            bool v = row.value.assigned() && static_cast<bool>(row.value);
            if (readOnly)
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float s = ImGui::GetFrameHeight();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), theme::color(Tok::Field), ImGui::GetStyle().FrameRounding);
                if (v)
                {
                    const ImVec2 pts[] = {ImVec2(p.x + s * 0.22f, p.y + s * 0.5f), ImVec2(p.x + s * 0.42f, p.y + s * 0.7f),
                                          ImVec2(p.x + s * 0.78f, p.y + s * 0.3f)};
                    dl->AddPolyline(pts, 3, theme::color(Tok::ReadOnlyText), 0, theme::pt(2));
                }
                ImGui::Dummy(ImVec2(s, s));
                ui::itemTooltip(reason);
                return;
            }
            ImGui::BeginDisabled(rowBusy);
            if (ImGui::Checkbox("##bool", &v))
                writeProperty(row, daq::Boolean(v), std::string());
            ImGui::EndDisabled();
            return;
        }
        case daq::ctInt:
        case daq::ctFloat:
        case daq::ctString:
        {
            const bool dropdown = !row.suggested.empty() && !readOnly;
            const float fieldW = width - unitW - (dropdown ? arrowW : 0.0f);
            drawTextField(row, row.path, row.text, readOnly, reason, fieldW,
                          [this, &row](const std::string& text) { commitText(row, text); });
            if (dropdown)
            {
                ImGui::SameLine(0, 0);
                ImGui::BeginDisabled(rowBusy);
                if (ImGui::ArrowButton("##suggest", ImGuiDir_Down))
                    ImGui::OpenPopup("##suggestions");
                ImGui::EndDisabled();
                if (ImGui::BeginPopup("##suggestions"))
                {
                    ui::escapeClosesPopup();
                    for (size_t i = 0; i < row.suggested.size(); ++i)
                    {
                        ImGui::PushID(static_cast<int>(i));
                        if (ImGui::Selectable(row.suggestedText[i].c_str(), row.suggestedText[i] == row.text))
                        {
                            editPath_.clear();
                            commitText(row, row.suggestedText[i]);
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndPopup();
                }
            }
            if (hasUnit)
            {
                ImGui::SameLine(0, theme::pt(6));
                ImGui::AlignTextToFramePadding();
                ui::text(Tok::TextDim, row.unit);
            }
            return;
        }
        case daq::ctRatio:
        {
            const float w = (width - theme::pt(20)) * 0.5f;
            drawTextField(row, row.path + "#num", std::to_string(row.ratioNum), readOnly, reason, w,
                          [this, &row](const std::string& text) {
                              commitText(row, text + "/" + std::to_string(row.ratioDen));
                          });
            ImGui::SameLine();
            ui::text(Tok::TextDim, "/");
            ImGui::SameLine();
            drawTextField(row, row.path + "#den", std::to_string(row.ratioDen), readOnly, reason, w,
                          [this, &row](const std::string& text) {
                              commitText(row, std::to_string(row.ratioNum) + "/" + text);
                          });
            return;
        }
        case daq::ctComplexNumber:
        {
            const float w = (width - theme::pt(36)) * 0.5f;
            drawTextField(row, row.path + "#re", fmt_util::sig(row.complexRe), readOnly, reason, w,
                          [this, &row](const std::string& text) {
                              commitText(row, text + "+" + fmt_util::plain(row.complexIm));
                          });
            ImGui::SameLine();
            ui::text(Tok::TextDim, "+");
            ImGui::SameLine();
            drawTextField(row, row.path + "#im", fmt_util::sig(row.complexIm), readOnly, reason, w,
                          [this, &row](const std::string& text) {
                              commitText(row, fmt_util::plain(row.complexRe) + "+" + text);
                          });
            ImGui::SameLine();
            ui::text(Tok::TextDim, "i");
            return;
        }
        case daq::ctList:
            if (row.scalarList)
            {
                drawTextField(row, row.path, row.text, readOnly, reason, width,
                              [this, &row](const std::string& text) { commitText(row, text); });
                return;
            }
            [[fallthrough]];
        case daq::ctDict:
        {
            const std::string summary = std::to_string(row.itemCount) + " items";
            readOnlyBox(summary, width - ui::buttonWidth("Inspect…") - theme::pt(6), "Not writable in the editor.");
            ImGui::SameLine(0, theme::pt(6));
            if (ui::button("Inspect…"))
            {
                inspectTitle_ = row.name;
                inspectTree_ = buildValueTree(row.value, row.name);
                inspectSubjectId_ = selectedComponentId_;
                openModal(ModalKind::Inspect);
            }
            return;
        }
        default: readOnlyBox(row.text, width, "Values of this type cannot be edited."); return;
    }
}

void App::drawTextField(const PropRow& row, const std::string& editKey, const std::string& shown, bool readOnly,
                        const std::string& reason, float width, const std::function<void(const std::string&)>& commit)
{
    if (readOnly)
    {
        readOnlyBox(shown, width, reason);
        return;
    }
    const bool rowBusy = busy("prop:" + row.path);
    const bool editing = editPath_ == editKey;
    std::string scratch = shown;
    std::string& target = editing ? editBuffer_ : scratch;
    ImGui::PushID(editKey.c_str());
    ImGui::SetNextItemWidth(width);
    ImGui::BeginDisabled(rowBusy);
    const bool enter = ImGui::InputText("##field", &target, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::EndDisabled();
    if (rowBusy)
    {
        const ImVec2 max = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(max.x - ImGui::CalcTextSize("…").x - theme::pt(6), ImGui::GetItemRectMin().y + ImGui::GetStyle().FramePadding.y),
            theme::color(Tok::TextDisabled), "…");
    }
    if (ImGui::IsItemActivated() && !editing)
    {
        editPath_ = editKey;
        editBuffer_ = target;
        rowMessages_.erase(row.path);
    }
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (editPath_ == editKey)
    {
        if (enter)
            commit(editBuffer_);
        else if (ImGui::IsItemDeactivated())
        {
            if (escape)
                editPath_.clear();
            else
                commit(editBuffer_);
        }
    }
    ImGui::PopID();
}

void App::commitText(const PropRow& row, const std::string& text)
{
    Parsed p = parseRowText(row, text);
    if (!p.ok)
    {
        rowMessages_[row.path] = {p.message, true, row.text};
        return;
    }
    editPath_.clear();
    if (sameValue(row, p.value))
    {
        if (p.clamped)
            rowMessages_[row.path] = {p.message, false, {}};
        return;
    }
    writeProperty(row, p.value, p.clamped ? p.message : std::string());
}

void App::writeProperty(const PropRow& row, const daq::BaseObjectPtr& value, const std::string& note)
{
    daq::PropertyObjectPtr owner = row.owner;
    const std::string name = row.name;
    CmdResult seed;
    seed.path = row.path;
    seed.title = note;
    rowMessages_.erase(row.path);
    post(Cmd::WriteProperty, "prop:" + row.path, [owner, name, value](CmdResult&) { owner.setPropertyValue(name, value); },
         seed);
}

void App::drawPropertyMenu(const PropRow& row)
{
    if (!ImGui::BeginPopup("##propmenu"))
        return;
    ui::escapeClosesPopup();
    auto item = [](const std::string& key, const std::string& value) {
        const std::string text = key + ": " + (value.empty() ? std::string("—") : value);
        ImGui::Selectable(text.c_str(), false, ImGuiSelectableFlags_Disabled);
    };
    auto join = [](const std::vector<std::string>& v) {
        std::string out;
        for (const auto& s : v)
            out += (out.empty() ? "" : ", ") + s;
        return out;
    };
    std::vector<std::string> sel;
    for (const auto& e : row.selection)
        sel.push_back(e.label);
    item("Name", row.name);
    item("Type", sdk::coreTypeName(row.type) + (row.isSelection ? " (selection)" : ""));
    item("Value", row.isCallable() || row.type == daq::ctObject ? std::string() : row.text);
    item("Default", row.defaultText);
    item("Read-only", row.readOnly ? "Yes" : "No");
    item("Visible", "Yes");
    item("Unit", row.unit);
    item("Min", row.min ? fmt_util::sig(*row.min) : std::string());
    item("Max", row.max ? fmt_util::sig(*row.max) : std::string());
    item("Suggested values", join(row.suggestedText));
    item("Selection values", join(sel));
    item("Referenced property", row.referenced);
    item("Coercer", row.coercer);
    item("Validator", row.validator);
    item("Description", row.description);
    ImGui::EndPopup();
}

void App::invokeCallable(CallableState& state)
{
    const PropRow& row = state.row;
    if (!row.argsValid)
        return;
    bool ok = true;
    std::vector<daq::BaseObjectPtr> values;
    for (size_t i = 0; i < row.args.size(); ++i)
    {
        Parsed p = parseTyped(row.args[i].type, row.args[i].itemType, state.argText[i]);
        state.argError[i] = p.ok ? std::string() : p.message;
        ok = ok && p.ok;
        values.push_back(p.value);
    }
    if (!ok)
        return;
    daq::BaseObjectPtr args;
    if (values.size() == 1)
        args = values.front();
    else if (values.size() > 1)
    {
        auto list = daq::List<daq::IBaseObject>();
        for (const auto& v : values)
            list.pushBack(v);
        args = list;
    }
    state.busy = true;
    state.hasOutcome = false;
    state.token = ++callableToken_;
    daq::BaseObjectPtr callable = row.value;
    const bool isFunction = row.type == daq::ctFunc;
    CmdResult seed;
    seed.token = state.token;
    post(Cmd::Invoke, "call:" + row.path,
         [callable, args, isFunction](CmdResult& r) {
             if (!callable.assigned())
                 throw std::runtime_error("The callable has no value.");
             if (isFunction)
                 r.value = args.assigned() ? callable.call(args) : callable.call();
             else if (args.assigned())
                 callable.dispatch(args);
             else
                 callable.dispatch();
         },
         seed);
}
