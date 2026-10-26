#include "app.h"
#include "format.h"
#include "ui.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <imgui_stdlib.h>
#include <nfd.h>
#include <sstream>
#include <string>

namespace
{
bool beginModal(const char* id, bool wanted, float width, ImGuiWindowFlags extra = 0)
{
    if (wanted && !ImGui::IsPopupOpen(id))
        ImGui::OpenPopup(id);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, vp->WorkSize.y * 0.85f));
    if (!ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | extra))
        return false;
    if (!wanted)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return false;
    }
    return true;
}

void closeModal(ModalKind& modal)
{
    modal = ModalKind::None;
    ImGui::CloseCurrentPopup();
}

bool escapePressed()
{
    return ImGui::IsKeyPressed(ImGuiKey_Escape, false);
}

void rightAlignButtons(float width)
{
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, avail - width));
}

std::string ratioText(const daq::RatioPtr& r)
{
    return r.assigned() ? std::to_string(r.getNumerator()) + "/" + std::to_string(r.getDenominator()) : std::string();
}

std::string parametersText(const daq::BaseObjectPtr& dict)
{
    std::string out;
    for (const auto& [k, v] : sdk::dictItems(dict))
        out += (out.empty() ? "" : ", ") + sdk::toText(k) + " = " + sdk::toText(v);
    return out.empty() ? std::string() : " (" + out + ")";
}

std::string ruleText(const daq::DataRulePtr& rule)
{
    const char* names[] = {"Other", "Linear", "Constant", "Explicit"};
    const int t = static_cast<int>(rule.getType());
    return std::string(t >= 0 && t < 4 ? names[t] : "Other") + parametersText(rule.getParameters());
}

std::string scalingText(const daq::ScalingPtr& scaling)
{
    const std::string type = scaling.getType() == daq::ScalingType::Linear ? "Linear" : "Other";
    return type + parametersText(scaling.getParameters()) + ", input " + sdk::sampleTypeName(scaling.getInputSampleType());
}

void descriptorRows(std::vector<InfoRow>& rows, const daq::DataDescriptorPtr& d)
{
    if (!d.assigned())
    {
        rows.push_back({"Descriptor", "None published yet"});
        return;
    }
    rows.push_back({"Name", sdk::str(d.getName())});
    rows.push_back({"Sample type", sdk::sampleTypeName(d.getSampleType())});
    rows.push_back({"Unit", sdk::unitSymbol(d.getUnit())});
    const auto range = d.getValueRange();
    rows.push_back({"Value range", range.assigned() ? fmt_util::sig(static_cast<double>(range.getLowValue())) + " … " +
                                                         fmt_util::sig(static_cast<double>(range.getHighValue()))
                                                   : std::string()});
    const auto rule = d.getRule();
    rows.push_back({"Rule", rule.assigned() ? ruleText(rule) : std::string()});
    const auto dims = sdk::listItems(d.getDimensions());
    rows.push_back({"Dimensions", std::to_string(dims.size())});
    for (size_t i = 0; i < dims.size(); ++i)
        if (auto dim = dims[i].asPtrOrNull<daq::IDimension>(); dim.assigned())
            rows.push_back({"Dimension " + std::to_string(i + 1),
                            sdk::str(dim.getName()) + " (" + std::to_string(dim.getSize()) + " values, " +
                                sdk::unitSymbol(dim.getUnit()) + ")"});
    rows.push_back({"Tick resolution", ratioText(d.getTickResolution())});
    rows.push_back({"Origin", sdk::str(d.getOrigin())});
    const auto scaling = d.getPostScaling();
    if (scaling.assigned())
        rows.push_back({"Post scaling", scalingText(scaling)});
    for (const auto& [k, v] : sdk::dictItems(d.getMetadata()))
        rows.push_back({"Metadata " + sdk::toText(k), sdk::toText(v)});
}
}

void App::openModal(ModalKind kind)
{
    if (modal_ != ModalKind::None)
        return;
    modal_ = kind;
}

void App::openInfo(int initialTab)
{
    const Node* n = model_.at(configIndex_);
    if (!n || modal_ != ModalKind::None)
        return;
    infoSubjectId_ = n->globalId;
    infoTitle_ = n->name;
    infoTabs_.clear();
    infoInitialTab_ = initialTab;
    infoSelectTab_ = true;
    modal_ = ModalKind::Info;
    selectionPending_ = true;
}

void App::readInfo()
{
    if (modal_ != ModalKind::Info)
        return;
    const Node* n = nullptr;
    for (const auto& node : model_.nodes)
        if (node.globalId == infoSubjectId_)
        {
            n = &node;
            break;
        }
    if (!n || !n->component.assigned())
        return;
    std::vector<InfoTab> tabs;
    std::vector<std::string> errors;
    auto guarded = [&](const char* what, auto&& f) {
        std::string err;
        if (!sdk::guard(f, err))
            errors.push_back(std::string(what) + ": " + err);
    };
    const daq::ComponentPtr c = n->component;
    InfoTab attrs{"Attributes", {}};
    guarded("Attributes", [&] {
        attrs.rows.push_back({"Name", sdk::str(c.getName())});
        attrs.rows.push_back({"Local id", sdk::str(c.getLocalId())});
        attrs.rows.push_back({"Global id", sdk::str(c.getGlobalId())});
        attrs.rows.push_back({"Active", c.getActive() ? "True" : "False"});
        attrs.rows.push_back({"Visible", c.getVisible() ? "True" : "False"});
        attrs.rows.push_back({"Description", sdk::str(c.getDescription())});
        std::string tags;
        const auto t = c.getTags();
        if (t.assigned())
            for (const auto& tag : sdk::listItems(t.getList()))
                tags += (tags.empty() ? "" : ", ") + sdk::toText(tag);
        attrs.rows.push_back({"Tags", tags});
    });
    tabs.push_back(std::move(attrs));

    InfoTab statuses{"Statuses", {}};
    guarded("Statuses", [&] {
        const auto container = c.getStatusContainer();
        if (!container.assigned())
            return;
        for (const auto& [k, v] : sdk::dictItems(container.getStatuses()))
        {
            const std::string value = sdk::toText(v);
            const std::string message = sdk::str(container.getStatusMessage(k.asPtr<daq::IString>()));
            statuses.rows.push_back({sdk::toText(k), message.empty() ? value : value + " — " + message,
                                     theme::severityFromName(value.c_str())});
        }
    });
    if (!statuses.rows.empty())
        tabs.push_back(std::move(statuses));

    if (auto device = c.asPtrOrNull<daq::IDevice>(); device.assigned())
    {
        InfoTab info{"Device info", {}};
        InfoTab conn{"Connections", {}};
        InfoTab domain{"Domain", {}};
        guarded("Device info", [&] {
            const auto di = device.getInfo();
            if (!di.assigned())
                return;
            for (const auto& p : sdk::elements<daq::IProperty>(di.getAllProperties()))
            {
                const std::string name = sdk::str(p.getName());
                if (name == "serverCapabilities")
                    continue;
                std::string value;
                std::string err;
                if (!sdk::guard([&] { value = sdk::toText(di.getPropertyValue(name)); }, err))
                    value = "<" + err + ">";
                info.rows.push_back({name, value});
            }
            for (const auto& cap : sdk::elements<daq::IServerCapability>(di.getServerCapabilities()))
            {
                std::string type;
                switch (cap.getProtocolType())
                {
                    case daq::ProtocolType::Configuration: type = "Configuration"; break;
                    case daq::ProtocolType::Streaming: type = "Streaming"; break;
                    case daq::ProtocolType::ConfigurationAndStreaming: type = "Configuration and streaming"; break;
                    default: type = "Unknown"; break;
                }
                conn.rows.push_back({sdk::str(cap.getProtocolName()), type + " — " + sdk::str(cap.getConnectionString())});
            }
        });
        guarded("Connection statuses", [&] {
            const auto container = device.getConnectionStatusContainer();
            if (!container.assigned())
                return;
            for (const auto& [k, v] : sdk::dictItems(container.getStatuses()))
            {
                const std::string message = sdk::str(container.getStatusMessage(k.asPtr<daq::IString>()));
                conn.rows.push_back({sdk::toText(k), sdk::toText(v) + (message.empty() ? "" : " — " + message)});
            }
        });
        guarded("Domain", [&] {
            const auto d = device.getDomain();
            if (!d.assigned())
                return;
            domain.rows.push_back({"Tick resolution", ratioText(d.getTickResolution())});
            domain.rows.push_back({"Origin", sdk::str(d.getOrigin())});
            domain.rows.push_back({"Unit", sdk::unitSymbol(d.getUnit())});
        });
        for (auto* t : {&info, &conn, &domain})
            if (!t->rows.empty())
                tabs.push_back(std::move(*t));
    }
    if (auto signal = c.asPtrOrNull<daq::ISignal>(); signal.assigned())
    {
        InfoTab desc{"Descriptor", {}};
        guarded("Descriptor", [&] {
            desc.rows.push_back({"Signal", "", Severity::None, true});
            descriptorRows(desc.rows, signal.getDescriptor());
            const auto domain = signal.getDomainSignal();
            if (domain.assigned())
            {
                desc.rows.push_back({"Domain signal", sdk::str(domain.getName()), Severity::None, true});
                descriptorRows(desc.rows, domain.getDescriptor());
            }
        });
        tabs.push_back(std::move(desc));
    }
    if (deviceStateOf(*n) != DevState::Connected && !errors.empty() && !infoTabs_.empty())
        return;
    reportReadErrors(errors);
    infoTitle_ = n->name;
    infoTabs_ = std::move(tabs);
}

void App::drawModals()
{
    if (modal_ == ModalKind::None && !errors_.empty())
    {
        currentError_ = errors_.front();
        errors_.pop_front();
        modal_ = ModalKind::Error;
    }
    drawErrorModal();
    drawAddDeviceModal();
    drawAddFunctionBlockModal();
    drawConfirmModal();
    drawInfoModal();
    drawCallableModal();
    drawInspectModal();
    drawBusyModal();
}

void App::drawErrorModal()
{
    const std::string id = currentError_.title + "###error";
    if (!beginModal(id.c_str(), modal_ == ModalKind::Error, theme::pt(560)))
        return;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::colorV(Tok::Field));
    const ImGuiStyle& style = ImGui::GetStyle();
    const float wrap = ImGui::GetContentRegionAvail().x - style.WindowPadding.x * 2 - style.ScrollbarSize;
    const float textH = ImGui::CalcTextSize(currentError_.text.c_str(), nullptr, false, wrap).y + style.WindowPadding.y * 2;
    ImGui::BeginChild("##errtext", ImVec2(0, std::clamp(textH, theme::pt(60), theme::pt(320))), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    ui::copyable("##errcopy", currentError_.text, Tok::Text, true);
    ImGui::EndChild();
    rightAlignButtons(ui::buttonWidth("Copy") + ui::buttonWidth("Close") + ImGui::GetStyle().ItemSpacing.x);
    if (ui::button("Copy"))
        ImGui::SetClipboardText(currentError_.text.c_str());
    ImGui::SameLine();
    if (ui::button("Close") || escapePressed())
        closeModal(modal_);
    ImGui::EndPopup();
}

void App::drawAddDeviceModal()
{
    if (!beginModal("Add device###adddevice", modal_ == ModalKind::AddDevice, theme::pt(460)))
        return;
    ImGui::TextUnformatted("Connection string");
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputText("##conn", &addDeviceText_, ImGuiInputTextFlags_EnterReturnsTrue);
    rightAlignButtons(ui::buttonWidth("Connect") + ui::buttonWidth("Cancel") + ImGui::GetStyle().ItemSpacing.x);
    const bool connect = ui::button("Connect", !addDeviceText_.empty()) || (enter && !addDeviceText_.empty());
    ImGui::SameLine();
    const bool cancel = ui::button("Cancel") || escapePressed();
    if (connect)
    {
        const std::string conn = addDeviceText_;
        DeviceEntry* e = entry(conn);
        if (!e)
        {
            DeviceEntry fresh;
            fresh.connStr = conn;
            fresh.name = conn;
            entries_.push_back(fresh);
            bumpRegistry();
            e = &entries_.back();
        }
        if (e->state == DevState::Disconnected)
            connectDevice(conn, false);
        closeModal(modal_);
    }
    else if (cancel)
        closeModal(modal_);
    ImGui::EndPopup();
}

void App::drawAddFunctionBlockModal()
{
    const char* id = addFbForInstance_ ? "Add instance###addfb" : "Add function block###addfb";
    if (!beginModal(id, modal_ == ModalKind::AddFunctionBlock, theme::pt(420)))
        return;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::colorV(Tok::Panel));
    ImGui::BeginChild("##types", ImVec2(0, std::min(theme::pt(320), ui::rowHeight() * (addFbTypes_.size() + 1))),
                      ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    for (size_t i = 0; i < addFbTypes_.size(); ++i)
    {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Selectable(addFbTypes_[i].name.c_str(), addFbChoice_ == static_cast<int>(i)))
            addFbChoice_ = static_cast<int>(i);
        ui::itemTooltip(addFbTypes_[i].description.empty() ? addFbTypes_[i].id : addFbTypes_[i].description);
        ImGui::PopID();
    }
    ImGui::EndChild();
    rightAlignButtons(ui::buttonWidth("Accept") + ui::buttonWidth("Cancel") + ImGui::GetStyle().ItemSpacing.x);
    const bool accept = ui::button("Accept", addFbChoice_ >= 0);
    ImGui::SameLine();
    const bool cancel = ui::button("Cancel") || escapePressed();
    if (accept && addFbChoice_ >= 0 && static_cast<size_t>(addFbChoice_) < addFbTypes_.size())
    {
        const std::string typeId = addFbTypes_[static_cast<size_t>(addFbChoice_)].id;
        daq::ComponentPtr target = addFbTarget_;
        CmdResult seed;
        seed.title = addFbForInstance_ ? "Adding an instance failed" : "Adding the function block failed";
        post(addFbForInstance_ ? Cmd::AddInstance : Cmd::AddFunctionBlock,
             addFbForInstance_ ? "addinstance:" + addFbTargetId_ : "addfb",
             [target, typeId](CmdResult&) {
                 if (auto dev = target.asPtrOrNull<daq::IDevice>(); dev.assigned())
                     dev.addFunctionBlock(typeId);
                 else
                     target.asPtr<daq::IFunctionBlock>().addFunctionBlock(typeId);
             },
             seed);
        closeModal(modal_);
    }
    else if (cancel)
        closeModal(modal_);
    ImGui::EndPopup();
}

void App::drawConfirmModal()
{
    if (!beginModal("Confirm###confirm", modal_ == ModalKind::Confirm, theme::pt(420)))
        return;
    ImGui::TextWrapped("%s", confirmText_.c_str());
    rightAlignButtons(ui::buttonWidth("Remove") + ui::buttonWidth("Cancel") + ImGui::GetStyle().ItemSpacing.x);
    const bool ok = ui::button("Remove");
    ImGui::SameLine();
    const bool cancel = ui::button("Cancel") || escapePressed();
    if (ok)
    {
        if (confirmAction_)
            confirmAction_();
        confirmAction_ = nullptr;
        closeModal(modal_);
    }
    else if (cancel)
    {
        confirmAction_ = nullptr;
        closeModal(modal_);
    }
    ImGui::EndPopup();
}

void App::drawInfoModal()
{
    const std::string id = infoTitle_ + "###info";
    if (!beginModal(id.c_str(), modal_ == ModalKind::Info, theme::pt(620)))
        return;
    if (infoTabs_.empty())
        ui::text(Tok::TextDisabled, "Reading…");
    else if (ImGui::BeginTabBar("##infotabs"))
    {
        for (size_t t = 0; t < infoTabs_.size(); ++t)
        {
            const InfoTab& tab = infoTabs_[t];
            ImGuiTabItemFlags flags = 0;
            const bool wanted = infoSelectTab_ && ((infoInitialTab_ == 1 && tab.title == "Statuses") ||
                                                   (infoInitialTab_ != 1 && t == 0));
            if (wanted)
                flags |= ImGuiTabItemFlags_SetSelected;
            if (ImGui::BeginTabItem(tab.title.c_str(), nullptr, flags))
            {
                ImGui::BeginChild("##tabbody", ImVec2(0, std::min(theme::pt(420), ImGui::GetMainViewport()->WorkSize.y * 0.55f)),
                                  ImGuiChildFlags_None);
                if (ImGui::BeginTable("##kv", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
                {
                    ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, theme::pt(170));
                    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
                    for (size_t r = 0; r < tab.rows.size(); ++r)
                    {
                        const InfoRow& row = tab.rows[r];
                        ImGui::PushID(static_cast<int>(r));
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ui::copyable("##k", row.key, row.header ? Tok::Accent : Tok::TextDim, true);
                        ImGui::TableSetColumnIndex(1);
                        ui::copyable("##v", row.value, row.tone == Severity::None ? Tok::Text : theme::severityText(row.tone),
                                     true);
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
        }
        infoSelectTab_ = false;
        ImGui::EndTabBar();
    }
    rightAlignButtons(ui::buttonWidth("Close"));
    if (ui::button("Close") || escapePressed())
        closeModal(modal_);
    ImGui::EndPopup();
}

void App::drawValueTree(const ValueNode& node, const std::string& id, int depth)
{
    ImGui::PushID(id.c_str());
    if (node.container)
    {
        ImGui::SetNextItemOpen(depth < 1, ImGuiCond_Once);
        const bool open = ImGui::TreeNodeEx("##node", ImGuiTreeNodeFlags_SpanAvailWidth, "%s: %s", node.label.c_str(),
                                            node.value.c_str());
        ui::copyMenuForLastItem("##nodecopy", node.label + ": " + node.value);
        if (open)
        {
            for (size_t i = 0; i < node.children.size(); ++i)
                drawValueTree(node.children[i], std::to_string(i), depth + 1);
            ImGui::TreePop();
        }
    }
    else
    {
        ImGui::Indent(theme::pt(4));
        ui::copyable("##name", node.label + ":", Tok::TextDim, false);
        ImGui::SameLine();
        ui::copyable("##value", node.value, Tok::Text, true);
        ImGui::Unindent(theme::pt(4));
    }
    ImGui::PopID();
}

void App::drawCallableModal()
{
    const std::string id = callable_.title + "###callable";
    if (!beginModal(id.c_str(), modal_ == ModalKind::Callable, theme::pt(480)))
        return;
    const PropRow& row = callable_.row;
    for (size_t i = 0; i < row.args.size(); ++i)
    {
        ImGui::PushID(static_cast<int>(i));
        const ArgSpec& a = row.args[i];
        std::string type = sdk::coreTypeName(a.type);
        if (a.type == daq::ctList)
            type += " of " + sdk::coreTypeName(a.itemType) + ", comma-separated";
        ui::text(Tok::Text, (a.name.empty() ? "Argument " + std::to_string(i + 1) : a.name) + " (" + type + ")");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::IsWindowAppearing() && i == 0)
            ImGui::SetKeyboardFocusHere();
        if (!callable_.argError[i].empty())
            ImGui::PushStyleColor(ImGuiCol_Border, theme::colorV(Tok::ErrText));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, callable_.argError[i].empty() ? 0.0f : std::max(1.0f, theme::pt(1)));
        if (ImGui::InputText("##arg", &callable_.argText[i]))
            callable_.argError[i].clear();
        ImGui::PopStyleVar();
        if (!callable_.argError[i].empty())
        {
            ImGui::PopStyleColor();
            ImGui::PushTextWrapPos(0.0f);
            ui::text(Tok::ErrText, callable_.argError[i]);
            ImGui::PopTextWrapPos();
        }
        ImGui::PopID();
    }
    if (!row.args.empty())
    {
        if (ui::button("Call", true, callable_.busy))
            invokeCallable(callable_);
    }
    if (callable_.busy)
        ui::text(Tok::TextDim, "Running…");
    else if (callable_.hasOutcome)
    {
        ImGui::Separator();
        if (!callable_.ok)
            ui::copyable("##callerr", callable_.error, Tok::ErrText, true);
        else if (row.type == daq::ctProc)
            ui::copyable("##callok", "Succeeded", Tok::OkText, false);
        else
            drawValueTree(callable_.result, "result", 0);
    }
    rightAlignButtons(ui::buttonWidth("Close"));
    if (ui::button("Close") || escapePressed())
        closeModal(modal_);
    ImGui::EndPopup();
}

void App::drawInspectModal()
{
    const std::string id = inspectTitle_ + "###inspect";
    if (!beginModal(id.c_str(), modal_ == ModalKind::Inspect, theme::pt(480)))
        return;
    ImGui::BeginChild("##inspect", ImVec2(0, theme::pt(320)));
    drawValueTree(inspectTree_, "root", 0);
    ImGui::EndChild();
    rightAlignButtons(ui::buttonWidth("Close"));
    if (ui::button("Close") || escapePressed())
        closeModal(modal_);
    ImGui::EndPopup();
}

void App::drawBusyModal()
{
    const char* id = "###busy";
    const bool wanted = modal_ == ModalKind::Busy;
    if (wanted && !ImGui::IsPopupOpen(id))
        ImGui::OpenPopup(id);
    const ImVec2 size(theme::pt(320), ImGui::GetTextLineHeight() + theme::pt(40));
    // The popup only blocks input. Dear ImGui does not draw a new popup's contents on the frame it
    // appears, and a fast load or save may last only that frame, so the dialog's face is drawn on the
    // foreground list, where it shows on the first frame.
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size);
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        if (!wanted)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!wanted)
        return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    const ImVec2 c = vp->GetCenter();
    const ImVec2 a(c.x - size.x * 0.5f, c.y - size.y * 0.5f), b(c.x + size.x * 0.5f, c.y + size.y * 0.5f);
    fg->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), theme::color(Tok::Background, 0.55f));
    fg->AddRectFilled(a, b, theme::color(Tok::Panel), ImGui::GetStyle().WindowRounding);
    fg->AddRect(a, b, theme::color(Tok::Separator), ImGui::GetStyle().WindowRounding);
    const ImVec2 ts = ImGui::CalcTextSize(busyText_.c_str());
    fg->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), theme::color(Tok::Text), busyText_.c_str());
    busyDrawn_ = true;
    if (busyDone_)
        modal_ = ModalKind::None;
}

void App::runPendingFileDialog()
{
    if (fileAction_ == FileAction::None)
        return;
    const FileAction action = fileAction_;
    fileAction_ = FileAction::None;
    daq::DevicePtr device = fileDevice_;
    fileDevice_ = nullptr;
    if (modal_ != ModalKind::None || !device.assigned())
        return;
    nfdu8filteritem_t filter[1] = {{"Configuration", "json"}};
    nfdu8char_t* out = nullptr;
    const nfdresult_t result = action == FileAction::Load ? NFD_OpenDialogU8(&out, filter, 1, nullptr)
                                                          : NFD_SaveDialogU8(&out, filter, 1, nullptr, "configuration.json");
    if (result == NFD_ERROR)
    {
        const char* err = NFD_GetError();
        showError(action == FileAction::Load ? "Load configuration failed" : "Save configuration failed",
                  err ? err : "The file dialog failed.");
        return;
    }
    if (result != NFD_OKAY || !out)
        return;
    const std::string path = out;
    NFD_FreePathU8(out);
    CmdResult seed;
    if (action == FileAction::Load)
    {
        busyText_ = "Loading configuration…";
        seed.title = "Load configuration failed";
        post(Cmd::LoadConfig, "config", [device, path](CmdResult&) {
            std::ifstream in(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
            if (!in)
                throw std::runtime_error("Cannot open " + path);
            std::stringstream ss;
            ss << in.rdbuf();
            device.loadConfiguration(ss.str());
        }, seed);
    }
    else
    {
        busyText_ = "Saving configuration…";
        seed.title = "Save configuration failed";
        post(Cmd::SaveConfig, "config", [device, path](CmdResult&) {
            const std::string text = sdk::str(device.saveConfiguration());
            std::ofstream outFile(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary | std::ios::trunc);
            if (!outFile)
                throw std::runtime_error("Cannot write " + path);
            outFile << text;
            outFile.flush();
            if (!outFile)
                throw std::runtime_error("Writing " + path + " failed");
        }, seed);
    }
    busyDrawn_ = false;
    busyDone_ = false;
    modal_ = ModalKind::Busy;
}
