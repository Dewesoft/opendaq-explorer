#include "app.h"
#include "format.h"
#include "glyphs.h"
#include "ui.h"
#include <algorithm>
#include <cmath>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

namespace
{
const double kHistoryChoices[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 20};
const size_t kLineChoices[] = {128, 256, 512, 1024, 2048, 4096, 8192};

void titleBar(const char* title, float height)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + w, p.y + height), theme::color(Tok::Panel), theme::pt(3));
    ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + theme::pt(8), p.y + (height - ImGui::GetTextLineHeight()) * 0.5f),
                 theme::color(Tok::Text), title);
}

size_t snapLines(double v)
{
    if (!(v > 0))
        return 64;
    const double e = std::round(std::log2(v));
    return static_cast<size_t>(std::clamp(std::pow(2.0, e), 64.0, 32768.0));
}
}

void App::drawHistoryControl(const char* id, double* history, const char* key)
{
    ImGui::PushID(id);
    ImGui::AlignTextToFramePadding();
    ui::text(Tok::TextDim, "History");
    ImGui::SameLine();
    std::string& text = historyText_[id];
    const bool active = ImGui::GetActiveID() == ImGui::GetID("##hist");
    if (!active)
        text = fmt_util::plain(*history);
    ImGui::SetNextItemWidth(theme::pt(60));
    const bool enter = ImGui::InputText("##hist", &text, ImGuiInputTextFlags_EnterReturnsTrue);
    const bool done = enter || (ImGui::IsItemDeactivated() && !ImGui::IsKeyPressed(ImGuiKey_Escape, false));
    auto apply = [&](double v) {
        *history = std::clamp(v, 0.1, 20.0);
        text = fmt_util::plain(*history);
        settings_.setDouble(key, *history);
        saveSettings();
        selectionPending_ = true;
    };
    if (done)
    {
        if (auto v = fmt_util::parseDouble(text))
            apply(*v);
        else
            text = fmt_util::plain(*history);
    }
    ImGui::SameLine(0, 0);
    if (ImGui::ArrowButton("##histdrop", ImGuiDir_Down))
        ImGui::OpenPopup("##histchoices");
    if (ImGui::BeginPopup("##histchoices"))
    {
        ui::escapeClosesPopup();
        for (double c : kHistoryChoices)
            if (ImGui::Selectable((fmt_util::plain(c) + " s").c_str(), c == *history))
                apply(c);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ui::text(Tok::TextDim, "s");
    ImGui::PopID();
}

void App::drawPortRow(const Node& port)
{
    ImGui::PushID(port.pathKey.c_str());
    const bool missing = port.requiresSignal && !port.portConnected;
    ImGui::AlignTextToFramePadding();
    const float labelW = theme::pt(90);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(labelW, ImGui::GetFrameHeight()));
    ImGui::GetWindowDrawList()->AddText(ImVec2(p.x, p.y + ImGui::GetStyle().FramePadding.y),
                                        theme::color(missing ? Tok::ErrText : Tok::Text),
                                        ui::ellipsize(port.name, labelW - theme::pt(6)).c_str());
    ImGui::SameLine();
    std::string current = "— (not connected)";
    if (port.portConnected)
    {
        current = "(current)";
        for (const auto& vs : model_.valueSignals)
            if (vs.globalId == port.portSignalId)
                current = vs.label;
    }
    const bool portBusy = busy("port:" + port.globalId);
    const bool writable = !deviceViewOnly(port) && !deviceLocked(port) && deviceStateOf(port) == DevState::Connected;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::BeginDisabled(!writable || portBusy);
    if (ImGui::BeginCombo("##port", portBusy ? (current + " …").c_str() : current.c_str()))
    {
        ui::escapeClosesPopup();
        daq::InputPortPtr ip = port.component.asPtrOrNull<daq::IInputPort>();
        auto connect = [&](daq::SignalPtr signal) {
            CmdResult seed;
            seed.title = "Connecting the input port failed";
            post(Cmd::ConnectPort, "port:" + port.globalId,
                 [ip, signal](CmdResult&) {
                     if (signal.assigned())
                         ip.connect(signal);
                     else
                         ip.disconnect();
                 },
                 seed);
        };
        if (ImGui::Selectable("— (not connected)", !port.portConnected) && port.portConnected)
            connect(nullptr);
        for (size_t i = 0; i < model_.valueSignals.size(); ++i)
        {
            const auto& vs = model_.valueSignals[i];
            ImGui::PushID(static_cast<int>(i));
            const bool isCurrent = port.portConnected && vs.globalId == port.portSignalId;
            if (ImGui::Selectable(vs.label.c_str(), isCurrent) && !isCurrent)
                connect(model_.nodes[static_cast<size_t>(vs.node)].component.asPtrOrNull<daq::ISignal>());
            ui::itemTooltip(vs.globalId);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

void App::drawPreviewPanel(const Node& node, const std::string& panelId, float height, bool showPorts)
{
    ImGui::PushID(panelId.c_str());
    const float startY = ImGui::GetCursorPosY();
    int index = static_cast<int>(&node - model_.nodes.data());
    if (showPorts)
        for (int c : node.children)
            if (model_.nodes[static_cast<size_t>(c)].type == NodeType::InputPort)
                drawPortRow(model_.nodes[static_cast<size_t>(c)]);
    size_t total = 0;
    std::vector<int> signals = node.type == NodeType::Signal ? std::vector<int>{index} : previewSignals(model_, index, &total);
    if (total > signals.size())
        ui::text(Tok::TextDim, "Previewing " + std::to_string(signals.size()) + " of " + std::to_string(total) + " signals");
    const float remaining = height - (ImGui::GetCursorPosY() - startY);
    if (signals.empty())
    {
        ui::text(Tok::TextDisabled, "This component has no signals");
        ImGui::PopID();
        return;
    }
    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    const float each = std::max(theme::pt(60), (remaining - spacing * (signals.size() - 1)) / signals.size());
    for (int s : signals)
    {
        const Node& sn = model_.nodes[static_cast<size_t>(s)];
        Feed* feed = pool_ ? pool_->find("preview", signalKey(sn)) : nullptr;
        ChartView v = chartForFeed(panelId + "/" + sn.pathKey, sn.name, feed, false,
                                   deviceStateOf(sn) == DevState::Reconnecting, previewHistory_);
        drawChart(v, ImVec2(ImGui::GetContentRegionAvail().x, each));
    }
    ImGui::PopID();
}

void App::drawPreviewColumn()
{
    const Node* n = model_.at(configIndex_);
    const bool host = n && n->type == NodeType::FunctionBlock && n->isHost;
    const float barH = ImGui::GetFrameHeight() + theme::pt(4);
    titleBar(host ? "Instances & Previews" : "Preview", barH);
    if (host)
    {
        const char* label = "+ Add instance";
        const float w = ui::buttonWidth(label);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - w - theme::pt(4));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + theme::pt(2));
        const bool writable = !deviceViewOnly(*n) && !deviceLocked(*n) && deviceStateOf(*n) == DevState::Connected;
        if (ui::button(label, writable && !n->fbTypes.empty(), busy("addinstance:" + n->globalId), ImVec2(w, 0)))
        {
            daq::FunctionBlockPtr hostFb = n->component.asPtrOrNull<daq::IFunctionBlock>();
            if (n->fbTypes.size() == 1)
            {
                const std::string typeId = n->fbTypes.front().id;
                CmdResult seed;
                seed.title = "Adding an instance failed";
                post(Cmd::AddInstance, "addinstance:" + n->globalId,
                     [hostFb, typeId](CmdResult&) { hostFb.addFunctionBlock(typeId); }, seed);
            }
            else
            {
                addFbTypes_ = n->fbTypes;
                addFbChoice_ = 0;
                addFbTarget_ = n->component;
                addFbTargetId_ = n->globalId;
                addFbForInstance_ = true;
                openModal(ModalKind::AddFunctionBlock);
            }
        }
    }
    else
        ImGui::Dummy(ImVec2(0, barH - ImGui::GetStyle().ItemSpacing.y));
    if (n)
        drawHistoryControl("preview", &previewHistory_, "preview/history");

    ImGui::BeginChild("##previewbody", ImVec2(0, 0), ImGuiChildFlags_None);
    if (model_.roots.empty() || (!n && !model_.roots.empty() && configSel_.globalId.empty() && configSel_.name.empty()))
    {
        if (!model_.roots.empty())
            ui::text(Tok::TextDisabled, "Select a component to preview its signals");
        ImGui::EndChild();
        return;
    }
    if (!n || n->type == NodeType::Folder)
    {
        if (!n)
            ui::text(Tok::TextDisabled, "Select a component to preview its signals");
        ImGui::EndChild();
        return;
    }
    if (host)
    {
        if (!autoInstanceMessage_.empty() && autoInstanceHost_ == n->globalId)
        {
            ImGui::PushTextWrapPos(0.0f);
            ui::text(Tok::ErrText, autoInstanceMessage_);
            ImGui::PopTextWrapPos();
        }
        if (n->instances.empty())
        {
            if (n->fbTypes.empty())
                ui::text(Tok::TextDisabled, "This function block offers no instance types");
            ImGui::EndChild();
            return;
        }
        const size_t count = n->instances.size();
        const float split = theme::pt(4);
        const float total = ImGui::GetContentRegionAvail().y;
        const float usable = total - split * static_cast<float>(count - 1);
        std::vector<float> fr = instanceSections_.count(n->globalId) && instanceSections_[n->globalId].size() == count
                                    ? instanceSections_[n->globalId]
                                    : std::vector<float>(count, 1.0f / static_cast<float>(count));
        bool released = false;
        float top = 0.0f;
        for (size_t i = 0; i < count; ++i)
        {
            const Node& inst = model_.nodes[static_cast<size_t>(n->instances[i])];
            const float h = std::max(theme::pt(120), fr[i] * usable);
            ImGui::PushID(inst.pathKey.c_str());
            ImGui::BeginChild("##section", ImVec2(0, h), ImGuiChildFlags_Borders);
            titleBar(inst.name.c_str(), barH);
            if (count > 1)
            {
                const float bw = ImGui::GetFrameHeight();
                ImGui::SetCursorPos(ImVec2(ImGui::GetContentRegionAvail().x - bw + ImGui::GetStyle().WindowPadding.x,
                                           ImGui::GetCursorPosY() + theme::pt(2)));
                const bool writable = !deviceViewOnly(*n) && !deviceLocked(*n) && deviceStateOf(*n) == DevState::Connected;
                if (ui::button("✕", writable, busy("removeinstance:" + inst.globalId), ImVec2(bw, 0)))
                {
                    daq::FunctionBlockPtr hostFb = n->component.asPtrOrNull<daq::IFunctionBlock>();
                    daq::FunctionBlockPtr instFb = inst.component.asPtrOrNull<daq::IFunctionBlock>();
                    const std::string key = "removeinstance:" + inst.globalId;
                    confirmText_ = "Remove instance \"" + inst.name + "\"?";
                    confirmSubjectId_ = inst.globalId;
                    confirmAction_ = [this, hostFb, instFb, key] {
                        CmdResult seed;
                        seed.title = "Removing the instance failed";
                        post(Cmd::RemoveInstance, key, [hostFb, instFb](CmdResult&) { hostFb.removeFunctionBlock(instFb); },
                             seed);
                    };
                    openModal(ModalKind::Confirm);
                }
            }
            else
                ImGui::Dummy(ImVec2(0, barH - ImGui::GetStyle().ItemSpacing.y));
            drawPreviewPanel(inst, "inst", ImGui::GetContentRegionAvail().y, true);
            ImGui::EndChild();
            ImGui::PopID();
            top += h;
            if (i + 1 < count)
            {
                float pos = top;
                const float minAfter = theme::pt(120) * static_cast<float>(count - 1 - i);
                const float before = top - h;
                ImGui::PushID(static_cast<int>(i));
                const bool rel = ui::splitter("##secsplit", false, split, ImGui::GetContentRegionAvail().x, &pos,
                                              before + theme::pt(120), minAfter, total - split * static_cast<float>(count - 2 - i));
                ImGui::PopID();
                const float delta = pos - top;
                if (delta != 0.0f && usable > 0)
                {
                    fr[i] = std::max(theme::pt(120) / usable, fr[i] + delta / usable);
                    fr[i + 1] = std::max(theme::pt(120) / usable, fr[i + 1] - delta / usable);
                    instanceSections_[n->globalId] = fr;
                }
                released = released || rel;
                top += split;
            }
        }
        if (released)
        {
            instanceSections_[n->globalId] = fr;
            storeInstanceSections(n->globalId);
        }
    }
    else
        drawPreviewPanel(*n, "panel", ImGui::GetContentRegionAvail().y,
                         n->type == NodeType::Channel || n->type == NodeType::FunctionBlock);
    ImGui::EndChild();
}

int App::firstLiveSignal(int index) const
{
    if (index < 0 || index >= static_cast<int>(liveKids_.size()))
        return -1;
    for (int c : liveKids_[static_cast<size_t>(index)])
    {
        if (model_.nodes[static_cast<size_t>(c)].type == NodeType::Signal)
            return c;
        if (int s = firstLiveSignal(c); s >= 0)
            return s;
    }
    return -1;
}

void App::buildLiveProjection()
{
    liveKids_.assign(model_.nodes.size(), {});
    std::vector<char> visited(model_.nodes.size(), 0);
    std::vector<char> hasSignal(model_.nodes.size(), 0);
    std::function<void(int)> project = [&](int i) {
        if (visited[static_cast<size_t>(i)])
            return;
        visited[static_cast<size_t>(i)] = 1;
        std::vector<int> out;
        std::function<void(int)> take = [&](int c) {
            const Node& cn = model_.nodes[static_cast<size_t>(c)];
            switch (cn.type)
            {
                case NodeType::Folder:
                    for (int g : cn.children)
                        take(g);
                    break;
                case NodeType::InputPort: break;
                case NodeType::Signal:
                    if (cn.active && cn.visible)
                    {
                        out.push_back(c);
                        hasSignal[static_cast<size_t>(i)] = 1;
                    }
                    break;
                case NodeType::Device:
                    project(c);
                    out.push_back(c);
                    break;
                default:
                    project(c);
                    if (hasSignal[static_cast<size_t>(c)])
                    {
                        out.push_back(c);
                        hasSignal[static_cast<size_t>(i)] = 1;
                    }
                    break;
            }
        };
        for (int c : model_.nodes[static_cast<size_t>(i)].children)
            take(c);
        liveKids_[static_cast<size_t>(i)] = std::move(out);
    };
    for (int r : model_.roots)
        project(r);
}

void App::drawLiveTree()
{
    ui::text(Tok::Text, "Signals");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::colorV(Tok::Panel));
    ImGui::BeginChild("##livetree", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    if (model_.roots.empty())
    {
        ImGui::PushTextWrapPos(0.0f);
        ui::text(Tok::TextDisabled, "No devices connected. Connect one on the Devices tab.");
        ImGui::PopTextWrapPos();
    }
    else
        drawTreeRows(true, ImGui::GetContentRegionAvail().x);
    ImGui::EndChild();
}

void App::drawLiveTab()
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float split = theme::pt(4);
    const float minPane = theme::pt(120);
    float treeW = liveTreeFrac_ > 0 ? liveTreeFrac_ * avail.x : theme::pt(280);
    treeW = std::clamp(treeW, minPane, std::max(minPane, avail.x - minPane - split));
    ImGui::BeginChild("##livel", ImVec2(treeW, avail.y));
    drawLiveTree();
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    if (ui::splitter("##livesplit", true, split, avail.y, &treeW, minPane, minPane, avail.x))
    {
        liveTreeFrac_ = treeW / avail.x;
        settings_.setDouble("layout/liveTree", std::round(liveTreeFrac_ * 10000.0) / 10000.0);
        saveSettings();
    }
    else if (ImGui::IsItemActive())
        liveTreeFrac_ = treeW / avail.x;
    ImGui::SameLine(0, 0);

    ImGui::BeginChild("##liver", ImVec2(0, avail.y));
    const Node* n = model_.at(liveIndex_);
    Feed* feed = n && pool_ ? pool_->find("live", signalKey(*n)) : nullptr;
    const bool reconnecting = n && deviceStateOf(*n) == DevState::Reconnecting;

    drawHistoryControl("live", &liveHistory_, "live/history");
    const float rowH = ImGui::GetFrameHeightWithSpacing();
    const ImVec2 rest = ImGui::GetContentRegionAvail();
    const float chartsH = rest.y - rowH - split - ImGui::GetStyle().ItemSpacing.y * 2;
    float topH = liveChartsFrac_ * chartsH;
    topH = std::clamp(topH, minPane, std::max(minPane, chartsH - minPane));

    auto view = [&](bool spectrum) {
        ChartView v;
        if (!n)
        {
            v.id = spectrum ? "##spectrum" : "##time";
            v.placeholder = liveVanished_ ? Placeholder::Vanished : Placeholder::NoSignal;
        }
        else
            v = chartForFeed(spectrum ? "##spectrum" : "##time", n->name, feed, spectrum, reconnecting, liveHistory_);
        v.levelMin = levelMin_;
        v.levelMax = levelMax_;
        return v;
    };
    drawChart(view(false), ImVec2(rest.x, topH));
    float pos = topH;
    if (ui::splitter("##chartsplit", false, split, rest.x, &pos, minPane, minPane + rowH, chartsH + rowH))
    {
        liveChartsFrac_ = pos / chartsH;
        settings_.setDouble("layout/liveCharts", std::round(liveChartsFrac_ * 10000.0) / 10000.0);
        saveSettings();
    }
    else if (ImGui::IsItemActive())
        liveChartsFrac_ = pos / chartsH;

    ImGui::AlignTextToFramePadding();
    ui::text(Tok::TextDim, "Range");
    ImGui::SameLine();
    auto rangeField = [&](const char* id, std::string& text, bool lower) {
        const bool active = ImGui::GetActiveID() == ImGui::GetID(id);
        if (!active && levelMessage_.empty())
            text = fmt_util::plain(lower ? levelMin_ : levelMax_);
        ImGui::SetNextItemWidth(theme::pt(60));
        const bool enter = ImGui::InputText(id, &text, ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::IsItemActivated())
            levelMessage_.clear();
        if (enter || (ImGui::IsItemDeactivated() && !ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
        {
            auto v = fmt_util::parseDouble(text);
            const double lo = lower && v ? *v : levelMin_;
            const double hi = !lower && v ? *v : levelMax_;
            if (!v)
                levelMessage_ = "\"" + text + "\" is not a number.";
            else if (lo >= hi)
                levelMessage_ = "The lower limit must be below the upper limit.";
            else
            {
                levelMin_ = lo;
                levelMax_ = hi;
                levelMessage_.clear();
                settings_.setDouble("spectrum/levelMin", levelMin_);
                settings_.setDouble("spectrum/levelMax", levelMax_);
                saveSettings();
            }
        }
    };
    rangeField("##lmin", levelMinText_, true);
    ImGui::SameLine();
    ui::text(Tok::TextDim, "to");
    ImGui::SameLine();
    rangeField("##lmax", levelMaxText_, false);
    ImGui::SameLine();
    ui::text(Tok::TextDim, "dBFS");
    ImGui::SameLine();
    if (ui::button("Reset"))
    {
        levelMin_ = -100.0;
        levelMax_ = 0.0;
        levelMessage_.clear();
        levelMinText_ = "-100";
        levelMaxText_ = "0";
        settings_.setDouble("spectrum/levelMin", levelMin_);
        settings_.setDouble("spectrum/levelMax", levelMax_);
        saveSettings();
    }
    ImGui::SameLine(0, theme::pt(16));
    ui::text(Tok::TextDim, "Lines");
    ImGui::SameLine();
    {
        const bool active = ImGui::GetActiveID() == ImGui::GetID("##lines");
        if (!active)
            linesText_ = std::to_string(lines_);
        ImGui::SetNextItemWidth(theme::pt(64));
        const bool enter = ImGui::InputText("##lines", &linesText_, ImGuiInputTextFlags_EnterReturnsTrue);
        auto apply = [&](size_t v) {
            lines_ = v;
            linesText_ = std::to_string(lines_);
            settings_.setInt("spectrum/lines", static_cast<long long>(lines_));
            saveSettings();
            selectionPending_ = true;
        };
        if (enter || (ImGui::IsItemDeactivated() && !ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
        {
            if (auto v = fmt_util::parseDouble(linesText_))
                apply(snapLines(*v));
            else
                linesText_ = std::to_string(lines_);
        }
        ImGui::SameLine(0, 0);
        if (ImGui::ArrowButton("##linesdrop", ImGuiDir_Down))
            ImGui::OpenPopup("##linechoices");
        if (ImGui::BeginPopup("##linechoices"))
        {
            ui::escapeClosesPopup();
            for (size_t c : kLineChoices)
                if (ImGui::Selectable(std::to_string(c).c_str(), c == lines_))
                    apply(c);
            ImGui::EndPopup();
        }
    }
    if (!levelMessage_.empty())
    {
        ImGui::SameLine(0, theme::pt(12));
        ui::text(Tok::ErrText, levelMessage_);
    }
    drawChart(view(true), ImVec2(rest.x, std::max(minPane, ImGui::GetContentRegionAvail().y)));
    ImGui::EndChild();
}
