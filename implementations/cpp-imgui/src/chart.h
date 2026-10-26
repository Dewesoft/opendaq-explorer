#pragma once
#include "streaming.h"
#include <imgui.h>
#include <string>

enum class ChartMode
{
    Time,
    Spectrum,
    Array,
    Value
};

enum class Placeholder
{
    None,
    NoSignal,
    Waiting,
    Collecting,
    Failed,
    NoSpectrum,
    Vanished
};

// Everything one chart needs for a frame; the chart reads samples only from the feed.
struct ChartView
{
    std::string id;
    std::string name;
    ChartMode mode = ChartMode::Time;
    Feed* feed = nullptr;
    Placeholder placeholder = Placeholder::None;
    std::string failure;
    bool reconnecting = false;
    double history = 1.0;
    double levelMin = -100.0;
    double levelMax = 0.0;
};

// Picks the mode and placeholder for a slot from the feed's state.
ChartView chartForFeed(const std::string& id, const std::string& name, Feed* feed, bool spectrumSlot,
                       bool reconnecting, double history);

void drawChart(const ChartView& view, ImVec2 size);
