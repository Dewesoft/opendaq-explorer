# 03 UX: Live View tab

Requirement area: `REQ-LIVE`

Live View is for watching one signal closely: a rolling time chart above a spectrum, both fed by the same reader. The left side is a tree of every active value signal the connected devices expose. Everything about how the two charts draw, snap and read out is defined in the [charts page](04-charts.md); this page says which signal they show and how the tab behaves around them.

## Layout

![Live View wireframe](../figures/wire-live-view.svg)

**REQ-LIVE-01** The tab is a horizontal split: a signal tree on the left, titled "Signals", with a default width of 280 points, and a chart area that takes the remaining width. The chart area is a vertical split with the time chart above and the spectrum below, default 1:1. Both splitter positions persist.

## Signal tree

**REQ-LIVE-02** The tree shows every connected device as a root, in the order of the Devices tab. Under each device: its channels, each with its value signals as children; its function blocks, recursively, each with its output value signals as children; its sub-devices, recursively, under these same rules; and, for a device with no channels, its value signals directly. Domain signals, signals marked not visible and signals that are not active are never listed. A channel or function block with no listed signal beneath it is omitted. A selected signal that becomes inactive is deselected and its charts return to the no-signal state.

**REQ-LIVE-03** Rows use the node glyphs, the row anatomy and the gestures of the Configuration tree, without status dots: a click selects, the disclosure triangle or a double click toggles expansion. Clicking a signal row selects that signal. Clicking a channel or function block row selects the first value signal beneath it. Clicking a device row selects nothing.

**REQ-LIVE-04** Selecting a signal starts the reader for it and feeds both charts. Selecting another signal stops the previous reader after the new one is started, so the charts switch without a gap in rendering. The charts clear when the signal changes.

**REQ-LIVE-05** Expansion state persists per node path, with devices, channels and function blocks expanded by default.

## Selection sync

**REQ-LIVE-06** When the shared selection identity changes on another tab, the tree selects: the signal itself when the identity names a signal in the tree; the first value signal beneath it when it names a channel or function block; nothing new when it names a device or anything else. Selecting a signal here publishes its identity in turn. A guard prevents the two directions from feeding each other.

**REQ-LIVE-07** After every refresh the selected signal is re-selected by identity. If the signal no longer exists the selection is cleared, the reader is stopped, and both charts show "Signal no longer available" rather than the empty-chart placeholder. Clearing a selection because a signal vanished is remembered until the user selects again, since otherwise the chart cannot tell that case from never having had a signal.

## Time chart

**REQ-LIVE-08** The upper chart is the chart component in time mode. Above it sits a control row with a History control, default 1 second, that applies to this chart alone and persists. Its readout, cursor, scaling and placeholders are those of the chart component.

## Spectrum

**REQ-LIVE-09** The lower chart is the chart component in spectrum mode, computed from the same samples as the time chart. Above it sits a control row: "Range", a field for the lower limit, "to", a field for the upper limit, "dBFS", a Reset button, and a Lines control that applies to this chart alone. The range defaults are -100 and 0. The range fields commit on Enter or focus loss and are kept ordered: a lower limit at or above the upper one is rejected with an inline message. All values persist and Reset restores the range defaults.

**REQ-LIVE-10** Until the first spectrum is available the chart shows the awaiting-data placeholder with progress, "Collecting samples… 812 of 2048", so a slow signal does not look broken.

## Behaviour under change

**REQ-LIVE-11** When the selected signal's device is Reconnecting, both charts show the connection-lost placeholder over their last content and the reader is kept. When the device is Connected again the charts resume without user action.

**REQ-LIVE-12** A refresh never restarts the reader while the selected signal still exists. Only selecting a different signal, or the signal disappearing, stops it.

**REQ-LIVE-13** When the signal's sample rate changes, the time axis keeps its window, the spectrum's frequency axis rescales to the new Nyquist frequency on the next spectrum, and the readout units follow. A backwards jump in the signal's time base clears both charts and they refill.

## States

| Situation | Tree | Charts |
|---|---|---|
| No devices connected | "No devices connected. Connect one on the Devices tab." | "Select a signal" |
| Devices connected, nothing selected | Tree | "Select a signal" |
| Signal selected, no samples yet | Tree | Time chart "Waiting for samples…", spectrum collecting with progress |
| Signal selected, device reconnecting | Subtree dimmed | Connection-lost placeholder over the last content |
| Selected signal removed | Tree without it | "Signal no longer available" |
