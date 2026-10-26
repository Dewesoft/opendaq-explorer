# 04 Architecture — Streaming

Requirement area: `REQ-STRM`

Streaming turns a signal into what the chart component draws: a rolling window of timed samples, a rate estimate, a decimated trace, and for Live View a spectrum. Each shown signal has one reader thread; the reader pool starts and stops them as the set of shown signals changes. The numbers here that a user can observe, the spectrum scaling and the join bound, are requirements; everything else is bounded but the bound is the implementation's to choose.

## Reader

**REQ-STRM-01** A reader is one thread that creates the SDK stream reader for its signal on that thread and loops: read a bounded chunk with a short timeout of its own, append the converted samples to its buffer under a lock, check its stop flag. It makes no SDK call other than reading, where reading means taking samples or packets from its own stream or packet reader, waiting on that reader for data, and decoding what it took, including a packet's last value and its domain packet. That read is unconditional and is never gated on a count of available samples: a signal's descriptor arrives as an event at the head of the reader's queue, availability is counted only as far as that event, and nothing but a read consumes it, so a loop that waits for a non-zero count waits for ever and the chart never draws a sample.

**REQ-STRM-02** The buffer is bounded; when full, the oldest samples are dropped. The interface thread drains the buffer under the lock once per frame, taking everything it holds.

**REQ-STRM-03** The reader has an atomic stop flag. Stopping it hands it to a reaper thread, which joins it with a bound of about 2 seconds and only then releases the signal reference it reads; the interface thread never blocks on a join. It is never forcibly terminated. A thread whose join timed out is abandoned, and an abandoned thread owns everything it still touches until it exits.

Creating a stream reader on a remote signal can block well past the bound, so the abandoned case is not theoretical.

**REQ-STRM-04** A reader that cannot be created, or whose read fails, records the message and enters the Failed state. The chart shows the read-failure placeholder with the message in its tooltip. A failed reader is not retried until the next refresh recreates it.

A signal that reports no descriptor yet is not a failure. A newly added function block, or one whose port was just connected, publishes its output signals before their descriptors exist, so a descriptor read there returns nothing for a short while. Such a signal gets no reader and no failure state; its chart shows the awaiting-data placeholder and the next refresh tries again. Treating it as a failure leaves a permanent error on a signal that is about to work.

**REQ-STRM-05** There are two kinds of reader, and the kind follows the signal's current descriptor. A time-series reader serves a signal that has a domain signal, no dimensions, and a numeric scalar sample type; it reads values as floating point and domain values as integers. Every other signal gets a value reader: a packet reader that keeps only the last value of the newest data packet, decoded through the type manager, with that value's time when a domain packet accompanies it. A one-dimensional signal's last value is a vector and feeds array mode; anything else feeds value mode. A value reader never feeds a time series or a spectrum. The kind is re-evaluated on every refresh: when a descriptor change moves a signal to the other kind, for example a formula block's output gaining a domain signal once its formula is valid, the old reader is stopped and joined, the feed is emptied, and a reader of the new kind starts on the same feed, so the chart switches modes without the user reselecting anything.

**REQ-STRM-06** A reader inspects the status of every read. A descriptor reaches the reader as an event in the sample stream, and a reader created under an earlier descriptor may be unable to read anything after one. The reader only records that such an event arrived and reports it. It never recreates itself, because the first descriptor every reader receives arrives the same way: a reader that rebuilt on its own event would rebuild forever and no signal would ever draw.

The pool decides. On the next refresh it compares the descriptor a feed was built with against the signal's current one and, when the sample type, the dimensions or the presence of a domain signal differ, stops that reader and starts one against the current descriptor, clearing the feed's window and spectrum input because samples taken under the old descriptor cannot be mixed with the new ones. A reader built against an already-stale descriptor cannot linger, and a chart resumes on its own; the user never has to reselect the signal.

A device that switches an input stage or a range publishes a new descriptor for the signals it affects. Without this rule the reader is left with a stream it can no longer read, and the chart holds its last window until the user selects something else and comes back.

**REQ-STRM-07** Readers keep running while their device is Reconnecting. They read nothing and resume when data returns. The chart's connection-lost band is driven by the device state, not by the reader.

## Time base

**REQ-STRM-08** Each sample's time is absolute: the domain descriptor's origin, parsed from its ISO 8601 text into seconds since the Unix epoch, plus the domain value multiplied by the tick resolution. A descriptor without an origin counts from zero. When a domain value is smaller than the previous one the reader marks the drain as a time-base jump and consumers clear their windows.

**REQ-STRM-09** The tick resolution and origin are read from the domain signal's descriptor on the interface thread and handed to the reader; a descriptor change triggers a refresh that re-reads them, and the reader uses the new values from the next drain.

## Rate

**REQ-STRM-10** The sample rate is the reciprocal of the mean interval between consecutive samples over the most recent second of samples. It is unknown until at least two samples have arrived and is recomputed on every drain, so a rate change is reflected within a second. Tick resolution is never used as the rate: it is the clock period, not the sample period.

## Reader pool

**REQ-STRM-11** The pool is keyed by consumer and signal global id, with the signal's object identity as the key when the global id is empty. A refresh hands the pool the set of keys the tabs now show. The pool starts readers for new keys, stops and joins readers for keys no longer present, and updates the rest in place, window length and line count included, without restarting them.

## Rolling window

**REQ-STRM-12** A window is an ordered sequence of samples covering the newest history length. On each drain the new samples are appended and everything older than the newest time minus the history length is evicted from the front. The window tracks its minimum and maximum incrementally, rescanning only when an evicted sample was the current extreme. A time-base jump clears the window and its extremes.

## Decimation

**REQ-STRM-13** When the window holds more than two samples per pixel column of the plot, the trace is reduced to the minimum and the maximum of the samples falling in each column, in time order. Otherwise the raw samples are drawn. The decimated series is also what the cursor snaps to.

## Spectrum

**REQ-STRM-14** The spectrum keeps its own buffer of the newest N samples of the Live View signal, independent of the history window, which may hold fewer; N is twice the line count, 2048 by default. It is recomputed on a fixed hop of a fraction of N, not on every frame, and at most once per frame. A new line count trims the input to the newest N samples and restarts the hop; the previous spectrum remains until the next computation.

**REQ-STRM-15** The samples are multiplied by an N-point Blackman window and transformed with an N-point real FFT. Bin k's amplitude is the magnitude of X[k] times 2 divided by the sum of the window coefficients, except bins 0 and N/2 which are not doubled. Level is 20 times the base-10 logarithm of the amplitude divided by full scale, floored at -200 dB. Full scale is the larger absolute bound of the signal's value range; when the descriptor has no value range, full scale is 1 in the signal's unit and the chart labels the axis "dB". The peak is the bin with the highest level excluding bin 0.

## Bounds

**REQ-STRM-16** Memory per reader is bounded by the buffer cap plus the window, independent of sample rate. Drawing cost per chart is bounded by the plot width. Spectrum cost is bounded by the hop. No part of streaming grows with time.
