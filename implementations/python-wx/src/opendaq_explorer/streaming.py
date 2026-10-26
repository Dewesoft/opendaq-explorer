"""Readers, the reaper, the reader pool and the per-signal feeds the charts draw from."""

from __future__ import annotations

import collections
import queue
import threading
from dataclasses import dataclass
from typing import Any, Callable

import numpy as np
import opendaq as daq

from . import sdk
from .sdk import DescInfo

READ_CHUNK = 8192
READ_TIMEOUT_MS = 50
VALUE_POLL_S = 0.05
BUFFER_CAP = 1_000_000
JOIN_BOUND_S = 2.0
LEVEL_FLOOR_DB = -200.0


@dataclass
class TimeBase:
    tick: float
    origin: float


def timebase_of(desc: DescInfo | None) -> TimeBase:
    if desc is None or desc.tick is None or desc.tick[1] == 0:
        return TimeBase(1.0, 0.0)
    return TimeBase(desc.tick[0] / desc.tick[1], desc.origin)


class SampleBuffer:
    """What one reader thread hands to the interface thread, guarded by a lock."""

    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.chunks: collections.deque[tuple[np.ndarray, np.ndarray]] = collections.deque()
        self.count = 0
        self.jump = False
        self.event = False
        self.failed = ""
        self.last_value: Any = None
        self.last_time: float | None = None
        self.has_value = False

    def append(self, t: np.ndarray, v: np.ndarray, jump: bool) -> None:
        with self.lock:
            if jump:
                self.chunks.clear()
                self.count = 0
                self.jump = True
            self.chunks.append((t, v))
            self.count += len(t)
            while self.count > BUFFER_CAP and len(self.chunks) > 1:
                old = self.chunks.popleft()
                self.count -= len(old[0])

    def set_value(self, value: Any, when: float | None) -> None:
        with self.lock:
            self.last_value, self.last_time, self.has_value = value, when, True

    def drain(self) -> tuple[list[tuple[np.ndarray, np.ndarray]], bool, bool, str, Any]:
        with self.lock:
            chunks = list(self.chunks)
            self.chunks.clear()
            self.count = 0
            jump, event, failed = self.jump, self.event, self.failed
            self.jump = self.event = False
            value = (self.last_value, self.last_time) if self.has_value else None
            self.has_value = False
        return chunks, jump, event, failed, value


class Reader(threading.Thread):
    """One thread per shown signal; it creates its SDK reader on itself and only reads."""

    def __init__(self, signal: Any, kind: str, timebase: TimeBase, type_manager: Any, array: bool) -> None:
        super().__init__(name=f"reader-{kind}", daemon=True)
        self.signal = signal
        self.kind = kind
        self.timebase = timebase
        self.type_manager = type_manager
        self.array = array
        self.halt = threading.Event()
        self.buffer = SampleBuffer()

    def run(self) -> None:
        try:
            if self.kind == "time":
                self._run_time()
            else:
                self._run_value()
        except Exception as exc:
            with self.buffer.lock:
                self.buffer.failed = sdk_error(exc)

    def _run_time(self) -> None:
        reader = daq.StreamReader(
            self.signal,
            value_type=daq.SampleType.Float64,
            domain_type=daq.SampleType.Int64,
            timeout_type=daq.ReadTimeoutType.All,
            skip_events=0,
        )
        last_tick: int | None = None
        while not self.halt.is_set():
            values, ticks, status = reader.read_with_domain(READ_CHUNK, READ_TIMEOUT_MS, return_status=True)
            rs = status.read_status
            if rs == daq.ReadStatus.Event:
                with self.buffer.lock:
                    self.buffer.event = True
            elif rs == daq.ReadStatus.Fail:
                with self.buffer.lock:
                    self.buffer.failed = "The reader reported a read failure."
                return
            n = min(len(values), len(ticks))
            if n == 0:
                if rs != daq.ReadStatus.Ok:
                    self.halt.wait(READ_TIMEOUT_MS / 1000)
                continue
            ticks = np.asarray(ticks[:n], dtype=np.int64)
            values = np.asarray(values[:n], dtype=np.float64)
            jump = last_tick is not None and int(ticks[0]) < last_tick
            back = np.flatnonzero(np.diff(ticks) < 0)
            if len(back):
                jump = True
                start = int(back[-1]) + 1
                ticks, values = ticks[start:], values[start:]
            last_tick = int(ticks[-1])
            tb = self.timebase
            times = tb.origin + ticks.astype(np.float64) * tb.tick
            self.buffer.append(times, values.copy(), jump)

    def _run_value(self) -> None:
        reader = daq.PacketReader(self.signal)
        while not self.halt.is_set():
            packets = reader.read_all()
            newest = None
            for p in packets or []:
                if p.type == daq.PacketType.Event:
                    with self.buffer.lock:
                        self.buffer.event = True
                elif p.type == daq.PacketType.Data:
                    newest = p
            if newest is not None:
                dp = sdk.cast(daq.IDataPacket, newest)
                if dp is not None and dp.sample_count > 0:
                    raw = dp.get_last_value(self.type_manager)
                    when = None
                    dom = sdk.cast(daq.IDataPacket, dp.domain_packet)
                    if dom is not None and dom.sample_count > 0:
                        tick = sdk.number(dom.get_last_value())
                        if tick is not None:
                            tb = self.timebase
                            when = tb.origin + tick * tb.tick
                    if self.array:
                        plain = sdk.to_plain(raw)
                        value: Any = np.asarray(
                            [x if isinstance(x, (int, float)) else np.nan for x in (plain if isinstance(plain, list) else [])],
                            dtype=np.float64,
                        )
                    else:
                        value = sdk.to_plain(raw)
                    self.buffer.set_value(value, when)
            self.halt.wait(VALUE_POLL_S)


def sdk_error(exc: BaseException) -> str:
    return str(exc).strip() or type(exc).__name__


class Reaper:
    """Joins stopped readers off the interface thread, then releases their signal references."""

    def __init__(self, report: Callable[[str], None]) -> None:
        self._queue: queue.Queue[Reader | None] = queue.Queue()
        self._report = report
        self.shutting_down = False
        self._thread = threading.Thread(target=self._run, name="reaper", daemon=True)
        self._thread.start()

    def hand(self, reader: Reader) -> None:
        reader.halt.set()
        self._queue.put(reader)

    def _run(self) -> None:
        while True:
            reader = self._queue.get()
            if reader is None:
                return
            reader.join(JOIN_BOUND_S)
            if reader.is_alive():
                if not self.shutting_down:
                    self._report(f"A reader for a signal did not stop within {JOIN_BOUND_S:g} seconds and was abandoned.")
                continue
            reader.signal = None
            reader.type_manager = None

    def stop(self, deadline_s: float) -> None:
        """Join every queued reader within its bound; abandoned ones are left to exit by themselves."""
        self.shutting_down = True
        self._queue.put(None)
        self._thread.join(deadline_s)


@dataclass
class Spec:
    """What the refresh wants a consumer to show for one signal."""

    signal: Any
    gid: str
    name: str
    desc: DescInfo | None
    history: float
    lines: int | None
    device_conn: str


class Spectrum:
    def __init__(self, lines: int) -> None:
        self.lines = lines
        self.buf = np.empty(0, dtype=np.float64)
        self.since = 0
        self.freqs: np.ndarray | None = None
        self.levels: np.ndarray | None = None
        self.peak: int = -1
        self.nyquist = 0.0
        self.has_fullscale = True

    @property
    def n(self) -> int:
        return 2 * self.lines

    def set_lines(self, lines: int) -> None:
        if lines != self.lines:
            self.lines = lines
            self.buf = self.buf[-self.n :]
            self.since = 0

    def clear(self) -> None:
        self.buf = np.empty(0, dtype=np.float64)
        self.since = 0
        self.freqs = self.levels = None
        self.peak = -1

    def push(self, v: np.ndarray) -> None:
        self.buf = np.concatenate((self.buf, v))[-self.n :]
        self.since += len(v)

    def due(self) -> bool:
        return len(self.buf) >= self.n and (self.freqs is None or self.since >= self.n // 4)

    def compute(self, rate: float | None, full_scale: float | None) -> None:
        n = self.n
        x = self.buf[-n:]
        w = np.blackman(n)
        spec = np.abs(np.fft.rfft(x * w))
        amp = spec * 2.0 / np.sum(w)
        amp[0] /= 2.0
        amp[-1] /= 2.0
        fs = full_scale if full_scale else 1.0
        with np.errstate(divide="ignore"):
            levels = 20.0 * np.log10(amp / fs)
        levels = np.maximum(levels, LEVEL_FLOOR_DB)
        sample_rate = rate or 0.0
        self.freqs = np.arange(len(amp)) * (sample_rate / n)
        self.levels = levels
        self.nyquist = sample_rate / 2.0
        self.peak = int(np.argmax(levels[1:]) + 1) if len(levels) > 1 else -1
        self.has_fullscale = full_scale is not None
        self.since = 0


class Feed:
    """A consumer's view of one signal: the rolling window, rate, spectrum or last value."""

    def __init__(self, key: tuple[str, str], spec: Spec) -> None:
        self.key = key
        self.spec = spec
        self.reader: Reader | None = None
        self.kind = "none"
        self.signature: tuple | None = None
        self.failed = ""
        self.timebase = timebase_of(spec.desc)
        self.t = np.empty(0, dtype=np.float64)
        self.v = np.empty(0, dtype=np.float64)
        self.vmin = np.inf
        self.vmax = -np.inf
        self.rate_t = np.empty(0, dtype=np.float64)
        self.rate: float | None = None
        self.spectrum = Spectrum(spec.lines) if spec.lines else None
        self.value: Any = None
        self.value_time: float | None = None
        self.has_data = False
        self.reconnecting = False
        self.event_seen = False

    @property
    def desc(self) -> DescInfo | None:
        return self.spec.desc

    def clear(self) -> None:
        self.t = np.empty(0, dtype=np.float64)
        self.v = np.empty(0, dtype=np.float64)
        self.vmin, self.vmax = np.inf, -np.inf
        self.rate_t = np.empty(0, dtype=np.float64)
        self.rate = None
        self.value = None
        self.value_time = None
        self.has_data = False
        if self.spectrum is not None:
            self.spectrum.clear()

    def append(self, t: np.ndarray, v: np.ndarray) -> None:
        if len(t) == 0:
            return
        self.t = np.concatenate((self.t, t))
        self.v = np.concatenate((self.v, v))
        finite = v[np.isfinite(v)]
        if len(finite):
            self.vmin = min(self.vmin, float(finite.min()))
            self.vmax = max(self.vmax, float(finite.max()))
        self.rate_t = np.concatenate((self.rate_t, t))
        self.rate_t = self.rate_t[np.searchsorted(self.rate_t, self.rate_t[-1] - 1.0) :]
        if len(self.rate_t) >= 2 and self.rate_t[-1] > self.rate_t[0]:
            self.rate = (len(self.rate_t) - 1) / (self.rate_t[-1] - self.rate_t[0])
        if self.spectrum is not None:
            self.spectrum.push(v)
        self.has_data = True
        self.evict()

    def evict(self) -> None:
        if len(self.t) == 0:
            return
        cut = int(np.searchsorted(self.t, self.t[-1] - self.spec.history))
        if cut <= 0:
            return
        gone = self.v[:cut]
        self.t, self.v = self.t[cut:], self.v[cut:]
        finite = gone[np.isfinite(gone)]
        if len(finite) and (finite.min() <= self.vmin or finite.max() >= self.vmax):
            rest = self.v[np.isfinite(self.v)]
            self.vmin = float(rest.min()) if len(rest) else np.inf
            self.vmax = float(rest.max()) if len(rest) else -np.inf


class ReaderPool:
    """Readers keyed by consumer and signal id, reconciled against what the refresh shows."""

    def __init__(self, reaper: Reaper, type_manager: Callable[[], Any]) -> None:
        self.feeds: dict[tuple[str, str], Feed] = {}
        self.reaper = reaper
        self.type_manager = type_manager

    def reconcile(self, wanted: dict[tuple[str, str], Spec]) -> None:
        """Start readers for new keys before stopping the ones no longer shown, so charts switch without a gap."""
        gone = [key for key in self.feeds if key not in wanted]
        for key, spec in wanted.items():
            feed = self.feeds.get(key)
            if feed is None:
                feed = Feed(key, spec)
                self.feeds[key] = feed
            else:
                self._update(feed, spec)
            self._ensure_reader(feed)
        for key in gone:
            self._stop(self.feeds.pop(key))

    def _update(self, feed: Feed, spec: Spec) -> None:
        old = feed.spec
        feed.spec = spec
        if spec.lines and feed.spectrum is not None:
            feed.spectrum.set_lines(spec.lines)
        elif spec.lines and feed.spectrum is None:
            feed.spectrum = Spectrum(spec.lines)
        new_sig = spec.desc.signature if spec.desc else None
        if feed.signature is not None and new_sig != feed.signature:
            self._stop_reader(feed)
            feed.clear()
        elif feed.failed:
            self._stop_reader(feed)
        tb = timebase_of(spec.desc)
        feed.timebase = tb
        if feed.reader is not None:
            feed.reader.timebase = tb
        if old.history != spec.history:
            feed.evict()

    def _ensure_reader(self, feed: Feed) -> None:
        if feed.reader is not None or feed.failed:
            return
        desc = feed.spec.desc
        if desc is None:
            feed.kind = "none"
            return
        kind = "time" if desc.time_series else "value"
        feed.kind = "array" if (kind == "value" and desc.array) else kind
        feed.signature = desc.signature
        reader = Reader(feed.spec.signal, kind, feed.timebase, self.type_manager(), desc.array)
        feed.reader = reader
        reader.start()

    def _stop_reader(self, feed: Feed) -> None:
        if feed.reader is not None:
            self.reaper.hand(feed.reader)
            feed.reader = None
        feed.failed = ""
        feed.signature = None

    def _stop(self, feed: Feed) -> None:
        self._stop_reader(feed)

    def stop_all(self) -> None:
        for feed in self.feeds.values():
            self._stop_reader(feed)
        self.feeds.clear()

    def running(self) -> bool:
        return any(f.reader is not None for f in self.feeds.values())

    def drain(self) -> bool:
        """Move every reader's samples into its feed; True when anything arrived."""
        got = False
        for feed in self.feeds.values():
            r = feed.reader
            if r is None:
                continue
            chunks, jump, event, failed, value = r.buffer.drain()
            if event:
                feed.event_seen = True
            if jump:
                feed.clear()
            for t, v in chunks:
                feed.append(t, v)
                got = True
            if value is not None:
                feed.value, feed.value_time = value
                feed.has_data = True
                got = True
            if failed:
                feed.failed = failed
                self.reaper.hand(r)
                feed.reader = None
            if feed.spectrum is not None and feed.kind == "time" and feed.spectrum.due():
                feed.spectrum.compute(feed.rate, feed.desc.full_scale if feed.desc else None)
        return got

    def feed(self, consumer: str, key: str) -> Feed | None:
        return self.feeds.get((consumer, key))


def decimate(t: np.ndarray, v: np.ndarray, t0: float, t1: float, columns: int) -> tuple[np.ndarray, np.ndarray, bool]:
    """Min and max per pixel column in time order when the window holds more than two samples per column."""
    lo = int(np.searchsorted(t, t0))
    tt, vv = t[lo:], v[lo:]
    if columns <= 0 or len(tt) <= 2 * columns:
        return tt, vv, False
    edges_t = t0 + (t1 - t0) * np.arange(columns + 1) / columns
    edges = np.searchsorted(tt, edges_t[:-1])
    counts = np.diff(np.append(edges, len(tt)))
    keep = counts > 0
    starts = edges[keep]
    mins = np.minimum.reduceat(vv, starts)
    maxs = np.maximum.reduceat(vv, starts)
    ends = np.append(starts[1:], len(tt)) - 1
    rising = vv[starts] <= vv[ends]
    centers = (edges_t[:-1][keep] + edges_t[1:][keep]) / 2.0
    first = np.where(rising, mins, maxs)
    second = np.where(rising, maxs, mins)
    out_t = np.repeat(centers, 2)
    out_v = np.empty(len(out_t), dtype=np.float64)
    out_v[0::2] = first
    out_v[1::2] = second
    return out_t, out_v, True
