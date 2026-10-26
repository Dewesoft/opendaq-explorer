#include "chart.h"
#include "format.h"
#include "theme.h"
#include "ui.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
struct Point
{
    double x;
    double y;
};

struct Plot
{
    ImVec2 min;
    ImVec2 max;
    double x0 = 0, x1 = 1, y0 = 0, y1 = 1;

    float px(double x) const
    {
        return min.x + static_cast<float>((x - x0) / (x1 - x0)) * (max.x - min.x);
    }
    float py(double y) const
    {
        return max.y - static_cast<float>((y - y0) / (y1 - y0)) * (max.y - min.y);
    }
    double xAt(float sx) const
    {
        return x0 + (sx - min.x) / (max.x - min.x) * (x1 - x0);
    }
    float width() const
    {
        return max.x - min.x;
    }
    float height() const
    {
        return max.y - min.y;
    }
};

// Value axis that follows the data with a margin and never collapses below a fraction of
// full scale, or of the magnitude when there is no full scale.
void valueRange(double lo, double hi, const DescriptorInfo& d, double& outLo, double& outHi)
{
    const double magnitude = std::max(std::abs(lo), std::abs(hi));
    const double reference = d.hasRange && d.fullScale() > 0.0 ? d.fullScale() : (magnitude > 0.0 ? magnitude : 1.0);
    const double minSpan = reference * 0.02;
    double span = hi - lo;
    double mid = (hi + lo) * 0.5;
    if (span < minSpan)
        span = minSpan;
    span *= 1.1;
    outLo = mid - span * 0.5;
    outHi = mid + span * 0.5;
}

std::vector<Point> decimate(const std::vector<Point>& pts, const Plot& plot, bool& decimated)
{
    const int columns = std::max(1, static_cast<int>(plot.width()));
    decimated = pts.size() > static_cast<size_t>(columns) * 2;
    if (!decimated)
        return pts;
    std::vector<Point> out;
    out.reserve(static_cast<size_t>(columns) * 2);
    size_t i = 0;
    for (int c = 0; c < columns && i < pts.size(); ++c)
    {
        const double edge = plot.x0 + (plot.x1 - plot.x0) * (c + 1) / columns;
        size_t start = i;
        size_t mn = i, mx = i;
        while (i < pts.size() && (pts[i].x < edge || c == columns - 1))
        {
            if (pts[i].y < pts[mn].y)
                mn = i;
            if (pts[i].y > pts[mx].y)
                mx = i;
            ++i;
        }
        if (i == start)
            continue;
        if (mn <= mx)
        {
            out.push_back(pts[mn]);
            if (mx != mn)
                out.push_back(pts[mx]);
        }
        else
        {
            out.push_back(pts[mx]);
            out.push_back(pts[mn]);
        }
    }
    return out;
}

float labelWidth(const std::vector<double>& ticks, int digits)
{
    float w = 0.0f;
    for (double t : ticks)
        w = std::max(w, ImGui::CalcTextSize(fmt_util::sig(t, digits).c_str()).x);
    return w;
}

void drawFrame(ImDrawList* dl, const Plot& plot)
{
    dl->AddRect(plot.min, plot.max, theme::color(Tok::Separator), 0.0f, 0, std::max(1.0f, theme::pt(1.0f)));
}

void drawYAxis(ImDrawList* dl, const Plot& plot, const std::vector<double>& ticks, const std::string& unit)
{
    const float th = ImGui::GetTextLineHeight();
    const ImU32 grid = theme::color(Tok::Grid);
    const ImU32 dim = theme::color(Tok::TextDim);
    for (double t : ticks)
    {
        const float y = plot.py(t);
        dl->AddLine(ImVec2(plot.min.x, y), ImVec2(plot.max.x, y), grid, 1.0f);
        if (!unit.empty() && y - th * 0.5f < plot.min.y + th)
            continue;
        const std::string s = fmt_util::sig(t, 6);
        const ImVec2 sz = ImGui::CalcTextSize(s.c_str());
        dl->AddText(ImVec2(plot.min.x - sz.x - theme::pt(4), std::clamp(y - sz.y * 0.5f, plot.min.y, plot.max.y - sz.y)),
                    dim, s.c_str());
    }
    if (!unit.empty())
    {
        const ImVec2 sz = ImGui::CalcTextSize(unit.c_str());
        dl->AddText(ImVec2(plot.min.x - sz.x - theme::pt(4), plot.min.y), dim, unit.c_str());
    }
}

// Numeric x ticks with a unit label at the right end; tick labels that would collide with it are dropped.
void drawXAxisNumeric(ImDrawList* dl, const Plot& plot, double scale, const std::string& unit)
{
    const ImU32 grid = theme::color(Tok::Grid);
    const ImU32 dim = theme::color(Tok::TextDim);
    const float y = plot.max.y + theme::pt(3);
    const ImVec2 unitSize = ImGui::CalcTextSize(unit.c_str());
    const float unitLeft = plot.max.x - unitSize.x;
    if (!unit.empty())
        dl->AddText(ImVec2(unitLeft, y), dim, unit.c_str());
    const int maxTicks = std::max(2, static_cast<int>(plot.width() / theme::pt(80)));
    float lastRight = -1e9f;
    for (double t : fmt_util::niceTicks(plot.x0 / scale, plot.x1 / scale, maxTicks))
    {
        const float x = plot.px(t * scale);
        dl->AddLine(ImVec2(x, plot.min.y), ImVec2(x, plot.max.y), grid, 1.0f);
        const std::string s = fmt_util::sig(t, 6);
        const ImVec2 sz = ImGui::CalcTextSize(s.c_str());
        const float left = std::clamp(x - sz.x * 0.5f, plot.min.x, plot.max.x - sz.x);
        if (left < lastRight + theme::pt(6) || (!unit.empty() && left + sz.x > unitLeft - theme::pt(6)))
            continue;
        dl->AddText(ImVec2(left, y), dim, s.c_str());
        lastRight = left + sz.x;
    }
}

void drawCursor(ImDrawList* dl, const Plot& plot, const Point& p)
{
    const float x = plot.px(p.x);
    dl->AddLine(ImVec2(x, plot.min.y), ImVec2(x, plot.max.y), theme::color(Tok::TextDim), std::max(1.0f, theme::pt(1.0f)));
    dl->AddCircleFilled(ImVec2(x, plot.py(p.y)), theme::pt(3.5f), theme::color(Tok::Accent), 16);
}

void drawReadout(ImDrawList* dl, const Plot& plot, const std::string& name, const std::string& extra)
{
    std::string s = name;
    if (!extra.empty())
        s += "    " + extra;
    s = ui::ellipsize(s, plot.width() - theme::pt(12));
    dl->AddText(ImVec2(plot.min.x + theme::pt(6), plot.min.y + theme::pt(4)), theme::color(Tok::TextDim), s.c_str());
}

const Point* nearestByX(const std::vector<Point>& pts, double x)
{
    if (pts.empty())
        return nullptr;
    auto it = std::lower_bound(pts.begin(), pts.end(), x, [](const Point& p, double v) { return p.x < v; });
    if (it == pts.end())
        return &pts.back();
    if (it == pts.begin())
        return &*it;
    auto prev = it - 1;
    return (x - prev->x) <= (it->x - x) ? &*prev : &*it;
}

// In a decimated series a column holds its minimum and maximum; snap to whichever is closer to the pointer.
const Point* nearestDecimated(const std::vector<Point>& pts, const Plot& plot, ImVec2 mouse)
{
    const Point* best = nearestByX(pts, plot.xAt(mouse.x));
    if (!best)
        return nullptr;
    const float column = std::floor(plot.px(best->x));
    const Point* pick = best;
    float bestDy = std::abs(plot.py(best->y) - mouse.y);
    for (const Point& p : pts)
    {
        if (std::floor(plot.px(p.x)) != column)
            continue;
        const float dy = std::abs(plot.py(p.y) - mouse.y);
        if (dy < bestDy)
        {
            bestDy = dy;
            pick = &p;
        }
    }
    return pick;
}

void polyline(ImDrawList* dl, const Plot& plot, const std::vector<Point>& pts)
{
    if (pts.size() < 2)
        return;
    // Separate segments: polyline joins degenerate into spikes on sharp zig-zags such as a toggling
    // signal, and the point count is already bounded by the plot width.
    const ImU32 col = theme::color(Tok::Accent);
    const float width = std::max(1.0f, theme::pt(1.5f));
    ImVec2 prev(plot.px(pts[0].x), plot.py(pts[0].y));
    for (size_t i = 1; i < pts.size(); ++i)
    {
        const ImVec2 cur(plot.px(pts[i].x), plot.py(pts[i].y));
        dl->AddLine(prev, cur, col, width);
        prev = cur;
    }
}

Plot layout(ImVec2 pos, ImVec2 size, float leftLabel)
{
    const float th = ImGui::GetTextLineHeight();
    Plot plot;
    plot.min = ImVec2(pos.x + leftLabel + theme::pt(8), pos.y + theme::pt(4));
    plot.max = ImVec2(pos.x + size.x - theme::pt(8), pos.y + size.y - th - theme::pt(6));
    if (plot.max.x < plot.min.x + 10)
        plot.max.x = plot.min.x + 10;
    if (plot.max.y < plot.min.y + 10)
        plot.max.y = plot.min.y + 10;
    return plot;
}

void drawTime(ImDrawList* dl, const ChartView& v, ImVec2 pos, ImVec2 size, bool hovered, ImVec2 mouse)
{
    Feed& f = *v.feed;
    auto& w = f.window;
    const double tEnd = w.t.back();
    const double tStart = tEnd - v.history;
    double lo, hi;
    w.extremes(lo, hi);
    double y0, y1;
    valueRange(lo, hi, f.descriptor, y0, y1);
    const float th = ImGui::GetTextLineHeight();
    const int maxY = std::max(2, static_cast<int>((size.y - th * 2) / (th * 2.2f)));
    const auto yTicks = fmt_util::niceTicks(y0, y1, maxY);
    const float left = std::max(labelWidth(yTicks, 6), ImGui::CalcTextSize(f.descriptor.unit.c_str()).x);
    Plot plot = layout(pos, size, left);
    plot.x0 = tStart;
    plot.x1 = tEnd;
    plot.y0 = y0;
    plot.y1 = y1;

    drawYAxis(dl, plot, yTicks, f.descriptor.unit);

    const ImU32 grid = theme::color(Tok::Grid);
    const ImU32 dim = theme::color(Tok::TextDim);
    const float labelY = plot.max.y + theme::pt(3);
    const std::string leftLabel = fmt_util::timeOfDay(tStart);
    const std::string rightLabel = fmt_util::timeOfDay(tEnd);
    const ImVec2 lsz = ImGui::CalcTextSize(leftLabel.c_str());
    const ImVec2 rsz = ImGui::CalcTextSize(rightLabel.c_str());
    dl->AddText(ImVec2(plot.min.x, labelY), dim, leftLabel.c_str());
    dl->AddText(ImVec2(plot.max.x - rsz.x, labelY), dim, rightLabel.c_str());
    const double step = fmt_util::niceStep(v.history, std::max(2, static_cast<int>(plot.width() / theme::pt(90))));
    for (double t = std::ceil(tStart / step) * step; t <= tEnd; t += step)
    {
        const float x = plot.px(t);
        dl->AddLine(ImVec2(x, plot.min.y), ImVec2(x, plot.max.y), grid, 1.0f);
        const std::string s = fmt_util::secondsMillis(t);
        const ImVec2 sz = ImGui::CalcTextSize(s.c_str());
        const float l = x - sz.x * 0.5f;
        if (l < plot.min.x + lsz.x + theme::pt(6) || l + sz.x > plot.max.x - rsz.x - theme::pt(6))
            continue;
        dl->AddText(ImVec2(l, labelY), dim, s.c_str());
    }

    std::vector<Point> pts;
    auto first = std::lower_bound(w.t.begin(), w.t.end(), tStart);
    pts.reserve(static_cast<size_t>(w.t.end() - first));
    for (auto it = first; it != w.t.end(); ++it)
        pts.push_back({*it, w.v[static_cast<size_t>(it - w.t.begin())]});
    bool decimated = false;
    const auto drawn = decimate(pts, plot, decimated);

    dl->PushClipRect(plot.min, plot.max, true);
    polyline(dl, plot, drawn);
    if (!decimated)
    {
        // A sample gets a marker only where it stands visibly apart from its neighbours on screen.
        const float gap = theme::pt(6);
        for (size_t i = 0; i < drawn.size(); ++i)
        {
            const float x = plot.px(drawn[i].x);
            const bool apartPrev = i == 0 || x - plot.px(drawn[i - 1].x) >= gap;
            const bool apartNext = i + 1 == drawn.size() || plot.px(drawn[i + 1].x) - x >= gap;
            if (apartPrev && apartNext)
                dl->AddCircleFilled(ImVec2(x, plot.py(drawn[i].y)), theme::pt(2.5f), theme::color(Tok::Accent), 12);
        }
    }
    std::string extra;
    if (hovered && mouse.x >= plot.min.x && mouse.x <= plot.max.x && mouse.y >= plot.min.y && mouse.y <= plot.max.y)
    {
        const Point* p = decimated ? nearestDecimated(drawn, plot, mouse) : nearestByX(drawn, plot.xAt(mouse.x));
        if (p)
        {
            drawCursor(dl, plot, *p);
            extra = fmt_util::timeOfDay(p->x) + "    " + fmt_util::value(p->y, f.descriptor.unit);
        }
    }
    drawReadout(dl, plot, v.name, extra);
    dl->PopClipRect();
    drawFrame(dl, plot);
}

void drawSpectrum(ImDrawList* dl, const ChartView& v, ImVec2 pos, ImVec2 size, bool hovered, ImVec2 mouse)
{
    const Spectrum& s = v.feed->spectrum;
    const float th = ImGui::GetTextLineHeight();
    const std::string levelUnit = s.fullScale ? "dBFS" : "dB";
    const int maxY = std::max(2, static_cast<int>((size.y - th * 2) / (th * 2.2f)));
    const auto yTicks = fmt_util::niceTicks(v.levelMin, v.levelMax, maxY);
    const float left = std::max(labelWidth(yTicks, 6), ImGui::CalcTextSize(levelUnit.c_str()).x);
    Plot plot = layout(pos, size, left);
    plot.x0 = 0.0;
    plot.x1 = s.nyquist > 0 ? s.nyquist : 1.0;
    plot.y0 = v.levelMin;
    plot.y1 = v.levelMax;
    const bool kilo = s.nyquist >= 2000.0;
    drawYAxis(dl, plot, yTicks, levelUnit);
    drawXAxisNumeric(dl, plot, kilo ? 1000.0 : 1.0, kilo ? "kHz" : "Hz");

    std::vector<Point> pts;
    pts.reserve(s.levels.size());
    const double binHz = s.levels.size() > 1 ? s.nyquist / static_cast<double>(s.levels.size() - 1) : 0.0;
    for (size_t k = 0; k < s.levels.size(); ++k)
        pts.push_back({k * binHz, static_cast<double>(s.levels[k])});
    bool decimated = false;
    const auto drawn = decimate(pts, plot, decimated);

    dl->PushClipRect(plot.min, plot.max, true);
    polyline(dl, plot, drawn);
    std::string extra;
    if (hovered && mouse.x >= plot.min.x && mouse.x <= plot.max.x && mouse.y >= plot.min.y && mouse.y <= plot.max.y)
    {
        const Point* p = nearestByX(pts, plot.xAt(mouse.x));
        if (p)
        {
            drawCursor(dl, plot, *p);
            extra = fmt_util::frequency(p->x, kilo) + "    " + fmt_util::level(p->y, s.fullScale);
        }
    }
    if (s.peak > 0 && static_cast<size_t>(s.peak) < pts.size())
    {
        const Point& pk = pts[static_cast<size_t>(s.peak)];
        const ImVec2 m(plot.px(pk.x), plot.py(std::clamp(pk.y, plot.y0, plot.y1)));
        dl->AddCircleFilled(m, theme::pt(3.5f), theme::color(Tok::Accent), 16);
        const std::string label = "peak " + fmt_util::frequency(pk.x, kilo, 3) + "  " + fmt_util::level(pk.y, s.fullScale, 3);
        const ImVec2 sz = ImGui::CalcTextSize(label.c_str());
        const float readoutBottom = plot.min.y + theme::pt(4) + th + theme::pt(4);
        float lx = m.x + theme::pt(8);
        if (lx + sz.x > plot.max.x - theme::pt(4))
            lx = m.x - theme::pt(8) - sz.x;
        lx = std::clamp(lx, plot.min.x + theme::pt(4), std::max(plot.min.x + theme::pt(4), plot.max.x - sz.x - theme::pt(4)));
        float ly = std::clamp(m.y - sz.y * 0.5f, readoutBottom, std::max(readoutBottom, plot.max.y - sz.y - theme::pt(2)));
        dl->AddText(ImVec2(lx, ly), theme::color(Tok::Accent), label.c_str());
    }
    drawReadout(dl, plot, v.name, extra);
    dl->PopClipRect();
    drawFrame(dl, plot);
}

void drawArray(ImDrawList* dl, const ChartView& v, ImVec2 pos, ImVec2 size, bool hovered, ImVec2 mouse)
{
    const Feed& f = *v.feed;
    const auto& vals = f.arrayValues;
    const auto& d = f.descriptor;
    const bool useDim = d.dimensionValues.size() == vals.size();
    std::vector<Point> pts;
    pts.reserve(vals.size());
    double lo = vals.empty() ? 0.0 : vals[0], hi = lo;
    for (size_t i = 0; i < vals.size(); ++i)
    {
        pts.push_back({useDim ? d.dimensionValues[i] : static_cast<double>(i), vals[i]});
        lo = std::min(lo, vals[i]);
        hi = std::max(hi, vals[i]);
    }
    std::sort(pts.begin(), pts.end(), [](const Point& a, const Point& b) { return a.x < b.x; });
    double y0, y1;
    valueRange(lo, hi, d, y0, y1);
    const float th = ImGui::GetTextLineHeight();
    const int maxY = std::max(2, static_cast<int>((size.y - th * 2) / (th * 2.2f)));
    const auto yTicks = fmt_util::niceTicks(y0, y1, maxY);
    const float left = std::max(labelWidth(yTicks, 6), ImGui::CalcTextSize(d.unit.c_str()).x);
    Plot plot = layout(pos, size, left);
    plot.x0 = pts.empty() ? 0.0 : pts.front().x;
    plot.x1 = pts.size() > 1 ? pts.back().x : plot.x0 + 1.0;
    plot.y0 = y0;
    plot.y1 = y1;
    std::string axisLabel = d.dimensionName.empty() ? "Index" : d.dimensionName;
    if (!d.dimensionUnit.empty())
        axisLabel += " (" + d.dimensionUnit + ")";
    drawYAxis(dl, plot, yTicks, d.unit);
    drawXAxisNumeric(dl, plot, 1.0, axisLabel);
    bool decimated = false;
    const auto drawn = decimate(pts, plot, decimated);
    dl->PushClipRect(plot.min, plot.max, true);
    polyline(dl, plot, drawn);
    std::string extra;
    if (hovered && mouse.x >= plot.min.x && mouse.x <= plot.max.x && mouse.y >= plot.min.y && mouse.y <= plot.max.y)
    {
        const Point* p = nearestByX(pts, plot.xAt(mouse.x));
        if (p)
        {
            drawCursor(dl, plot, *p);
            extra = fmt_util::value(p->x, d.dimensionUnit) + "    " + fmt_util::value(p->y, d.unit);
        }
    }
    drawReadout(dl, plot, v.name, extra);
    dl->PopClipRect();
    drawFrame(dl, plot);
}

void drawValue(ImDrawList* dl, const ChartView& v, ImVec2 pos, ImVec2 size)
{
    const Feed& f = *v.feed;
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    dl->AddRect(pos, max, theme::color(Tok::Separator), 0.0f, 0, std::max(1.0f, theme::pt(1.0f)));
    dl->PushClipRect(pos, max, true);
    const float pad = theme::pt(8);
    const float width = size.x - pad * 2;
    float y = pos.y + theme::pt(4);
    dl->AddText(ImVec2(pos.x + pad, y), theme::color(Tok::TextDim), ui::ellipsize(v.name, width).c_str());
    y += ImGui::GetTextLineHeight() + theme::pt(6);
    ImFont* large = ui::largeFont();
    const float largeSize = large->FontSize;
    const size_t lines = f.valueLines.size();
    const float timeH = f.valueHasTime ? ImGui::GetTextLineHeight() + theme::pt(4) : 0.0f;
    const bool fitsLarge = largeSize * static_cast<float>(lines) <= max.y - y - timeH;
    ImFont* font = fitsLarge ? large : ImGui::GetFont();
    const float fs = fitsLarge ? largeSize : ImGui::GetFontSize();
    for (const auto& line : f.valueLines)
    {
        ImGui::PushFont(font);
        const std::string shown = ui::ellipsize(line, width);
        ImGui::PopFont();
        dl->AddText(font, fs, ImVec2(pos.x + pad, y), theme::color(Tok::Text), shown.c_str());
        y += fs;
    }
    if (f.valueHasTime)
        dl->AddText(ImVec2(pos.x + pad, y + theme::pt(4)), theme::color(Tok::TextDim),
                    fmt_util::timeOfDay(f.valueTime).c_str());
    dl->PopClipRect();
}

std::string placeholderText(const ChartView& v)
{
    switch (v.placeholder)
    {
        case Placeholder::NoSignal: return "Select a signal";
        case Placeholder::Waiting: return "Waiting for samples…";
        case Placeholder::Collecting:
        {
            const Spectrum& s = v.feed->spectrum;
            return "Collecting samples… " + std::to_string(std::min(s.input.size(), s.windowSize())) + " of " +
                   std::to_string(s.windowSize());
        }
        case Placeholder::Failed: return "Cannot read signal";
        case Placeholder::NoSpectrum: return "No spectrum for this signal";
        case Placeholder::Vanished: return "Signal no longer available";
        default: return std::string();
    }
}
}

ChartView chartForFeed(const std::string& id, const std::string& name, Feed* feed, bool spectrumSlot,
                       bool reconnecting, double history)
{
    ChartView v;
    v.id = id;
    v.name = name;
    v.feed = feed;
    v.reconnecting = reconnecting;
    v.history = history;
    if (!feed || !feed->descriptor.present)
    {
        v.placeholder = Placeholder::Waiting;
        v.feed = nullptr;
        return v;
    }
    const auto& d = feed->descriptor;
    if (d.kind() == ReaderKind::TimeSeries)
        v.mode = spectrumSlot ? ChartMode::Spectrum : ChartMode::Time;
    else
        v.mode = d.isArray() ? ChartMode::Array : ChartMode::Value;
    if (spectrumSlot && d.kind() != ReaderKind::TimeSeries)
    {
        v.placeholder = Placeholder::NoSpectrum;
        return v;
    }
    if (feed->failed)
    {
        v.placeholder = Placeholder::Failed;
        v.failure = feed->failure;
        return v;
    }
    switch (v.mode)
    {
        case ChartMode::Time:
            if (feed->window.t.empty())
                v.placeholder = Placeholder::Waiting;
            break;
        case ChartMode::Spectrum:
            if (feed->spectrum.levels.empty())
                v.placeholder = Placeholder::Collecting;
            break;
        case ChartMode::Array:
            if (feed->arrayValues.empty())
                v.placeholder = Placeholder::Waiting;
            break;
        case ChartMode::Value:
            if (!feed->hasValue)
                v.placeholder = Placeholder::Waiting;
            break;
    }
    return v;
}

void drawChart(const ChartView& v, ImVec2 size)
{
    size.x = std::max(size.x, theme::pt(60));
    size.y = std::max(size.y, theme::pt(40));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(v.id.c_str(), size);
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(pos, max, theme::color(Tok::Background));
    dl->PushClipRect(pos, max, true);

    if (v.placeholder != Placeholder::None)
    {
        const Plot plot = layout(pos, size, 0.0f);
        drawFrame(dl, plot);
        ui::centeredText(plot.min, plot.max, Tok::TextDisabled, placeholderText(v));
        if (hovered && v.placeholder == Placeholder::Failed)
            ui::tooltip(v.failure);
    }
    else
    {
        switch (v.mode)
        {
            case ChartMode::Time: drawTime(dl, v, pos, size, hovered, mouse); break;
            case ChartMode::Spectrum: drawSpectrum(dl, v, pos, size, hovered, mouse); break;
            case ChartMode::Array: drawArray(dl, v, pos, size, hovered, mouse); break;
            case ChartMode::Value: drawValue(dl, v, pos, size); break;
        }
    }

    if (v.reconnecting)
    {
        const float th = ImGui::GetTextLineHeight();
        const float cy = (pos.y + max.y) * 0.5f;
        const ImVec2 bmin(pos.x + 1, cy - th);
        const ImVec2 bmax(max.x - 1, cy + th);
        dl->AddRectFilled(bmin, bmax, theme::color(Tok::Panel));
        ui::centeredText(bmin, bmax, Tok::TextDim, "Connection lost, reconnecting…");
    }
    dl->PopClipRect();
}
