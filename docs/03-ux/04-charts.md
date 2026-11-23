# 03 UX: Charts

Requirement area: `REQ-CHART`

One chart component serves every place the application shows a signal: the preview panels on the Configuration tab and the two charts on Live View. It has four modes. Time mode is a rolling chart of the newest samples. Spectrum mode is a one-sided magnitude spectrum. Array mode draws the newest sample of a one-dimensional signal as a curve. Value mode replaces a chart with a large last-value label for signals that cannot be charted at all. The component draws what the streaming layer gives it; how samples are read, decimated and transformed is in the [streaming page](../04-architecture/05-streaming.md).

The wireframes on the Configuration and Live View pages show the intended proportions, placement and spacing. Where this page says "visibly", "small" or "does not overlap", the wireframe is the reference.

## Charts are readouts

**REQ-CHART-01** A chart offers no interaction beyond hovering. There is no pan, zoom, box select, context menu, legend, axis drag or axis highlight. Axis limits are supplied by the application every frame.

**REQ-CHART-02** Every chart draws on Background with Grid lines, a Separator frame, axis labels in TextDim and the trace in Accent.

## Cursor and readout

**REQ-CHART-03** While the pointer is over the plot area a cursor is shown: a vertical line in TextDim through the snapped point and a filled marker in Accent on the trace at that point. Nothing else appears on hover. Everything drawn over a plot, cursor, markers and labels alike, stays inside the plot area.

**REQ-CHART-04** In time mode the cursor snaps to the sample nearest the pointer in time; where the trace is decimated it snaps to whichever of that column's minimum and maximum is closer to the pointer. In spectrum and array mode it snaps to the nearest bin or point.

**REQ-CHART-05** The top-left corner of the plot area carries the readout in TextDim: the series name, which is the signal's own name as the trees show it, and while hovered the snapped point's x and y values with units. When not hovered only the name is shown, so the line does not jump.

**REQ-CHART-06** Readout formats: time as absolute time of day in the machine's local time zone with millisecond precision; values with six significant figures, trailing zeros stripped, followed by the unit symbol when the descriptor has one; frequency in Hz, or in kHz when the Nyquist frequency is at least 2 kHz; level in dBFS, or in dB when the signal has no full-scale reference.

## Time mode

**REQ-CHART-07** The time axis shows absolute time, spans the history length and ends at the newest sample, so the newest sample sits at the right edge. Two fixed labels at the ends read the oldest and newest time in the window; their positions never move, only their values change. Between them, ticks stand at regular absolute-time intervals and travel right to left with the data, labelled with seconds and milliseconds only, and a tick that would collide with an end label carries no label.

**REQ-CHART-08** The value axis follows the data: it spans the minimum and maximum of the samples in the window with a small margin, and never collapses below a small fraction of the signal's full scale, or of the values' magnitude when the descriptor has no value range, so a flat signal keeps a sensible scale. The axis is labelled in the signal's unit: the unit symbol stands once, at the top of the axis, and a tick label that would collide with it is left out.

**REQ-CHART-09** The trace is drawn from a decimated series when the window holds more than two samples per pixel column, so drawing cost is bounded by plot width, never by sample rate.

**REQ-CHART-10** A sample is also drawn as a filled marker in Accent where it is visibly separate from its neighbours on screen; a lone sample always is. Spacing decides, never the sample count or the history length, so a synchronous channel never shows markers while its window fills, and an irregular signal shows them only in its sparse stretches.

## Chart controls

**REQ-CHART-11** History sets the time window. It is a field in seconds with a dropdown of suggested values, 0.1, 0.2, 0.5, 1, 2, 5, 10 and 20; a typed value is accepted and clamped to 0.1 to 20. The preview panels share one History value, default 0.5 seconds; the Live View time chart has its own, default 1 second. A change applies to the running charts without restarting their readers, and persists.

**REQ-CHART-12** Lines sets the spectrum's resolution, the number of spectral lines from 0 to the Nyquist frequency. It is a field with a dropdown of 128, 256, 512, 1024, 2048, 4096 and 8192; a typed value is snapped to the nearest power of two between 64 and 32768 and the field shows the value applied. The default is 1024. A change applies at the next spectrum computation, the previous spectrum staying on screen until then, and persists.

## Spectrum mode

**REQ-CHART-13** The frequency axis runs from 0 to the Nyquist frequency, labelled in the readout's unit. The level axis is fixed to the range the user set, in dBFS.

**REQ-CHART-14** A peak marker is always shown at the bin with the highest level, with a label in Accent reading its frequency and level in the readout formats but at three significant figures, because the label is read at a glance and the readout's six digits would crowd the plot. The label never covers the readout and never leaves the plot area. Only the spectrum the application computes itself has a peak marker; it does not depend on hovering.

**REQ-CHART-15** The spectrum is recomputed on a fixed hop defined in the streaming page, not on every frame that delivers samples.

## Value mode

**REQ-CHART-16** A signal is shown in value mode when it cannot be charted as a time series, which is to say whenever it does not meet the streaming page's test for a time-series reader: a domain signal, no dimensions and a numeric scalar sample type. Because the test says what a time series is, every other sample type falls into value mode, including the SDK's undefined and null kinds. Sample rate plays no part; a numeric signal with a domain is always charted, however slow or irregular. Value mode shows the series name in TextDim, the last value in Text at one and a half times the base text size, crisp at that size, and beneath it, when the signal has a domain, the time of that value in the readout format. A value with more lines than fit at that size is shown at the base size instead. The value updates on every frame that delivers a sample.

**REQ-CHART-17** Last values are formatted by kind: numeric as the readout value with unit; complex as "re + im i"; range as the two bounds separated by an ellipsis; struct as one "field: value" line per field, each value formatted by these rules; text as the text itself; binary as the text when it decodes as UTF-8 and otherwise as its byte count. A line that does not fit the panel's width is ellipsised.

## Array mode

**REQ-CHART-18** A signal whose descriptor has exactly one dimension and a numeric scalar sample type is shown in array mode: the newest sample drawn as a curve over the dimension, with the dimension's labels on the x axis, its name and unit as the axis label, and the value unit on the y axis. The x axis is fixed to the dimension's range, the y axis scales as in time mode, and the cursor and readout behave as in spectrum mode with the dimension's values in place of frequency. An array chart has no peak marker.

## Placeholders

**REQ-CHART-19** A chart that has no signal shows "Select a signal" centred in TextDisabled. A chart whose signal has produced nothing yet shows "Waiting for samples…", and so does a chart whose signal has published no descriptor and therefore has no reader yet: having no reader is not the same as having no signal, and the placeholder says the same thing either way. A spectrum that has not yet collected a full window shows "Collecting samples… N of M". A chart whose reader failed shows "Cannot read signal" with the reason in a tooltip. A spectrum slot holding a signal shown in array or value mode shows "No spectrum for this signal", since neither kind has one. Placeholders draw on the same frame and background as a live chart so the layout does not shift when data arrives.

**REQ-CHART-20** When the signal's device is Reconnecting the chart keeps its last content and draws "Connection lost, reconnecting…" centred over it in TextDim on a Panel band. The content resumes updating when the connection is restored.

**REQ-CHART-21** Axis tick values are round numbers, a power of ten times one, two or five, chosen within the span the axis computed; an axis never labels its own ends divided into equal parts, which yields values like 5.8 and 2.9 that read as unfinished. A numeric field shows a value with no more precision than it was given, so a range entered as -100 reads back as -100 rather than -100.0.
