# 04 Architecture — Persistence

Requirement area: `REQ-PERSIST`

Everything the application remembers between runs, in one table, with the rule for when it is written.

## Location and format

**REQ-PERSIST-01** Settings live in a per-user configuration directory, in a folder named `openDAQ/Explorer`: by default `%APPDATA%` on Windows, `~/Library/Application Support` on macOS, and `$XDG_CONFIG_HOME` or `~/.config` on Linux. An implementation whose settings facility resolves a different per-user location uses that one rather than fighting it. The file format is whatever that facility uses natively; the application depends on the keys and value types below, not on the format. Wherever the store lands, the implementation's README states its exact path on each platform, because the validation walkthrough seeds and clears it and cannot guess where it is.

**REQ-PERSIST-02** Writes are atomic: a reader never sees a partially written file. Where the stack's facility does not guarantee this, the implementation writes to a temporary file and renames.

## Keys

| Key | Type | Written when |
|---|---|---|
| `window/x`, `window/y`, `window/width`, `window/height` | Integers, points at the reference scale, converted with the scale factor of the display the window is on | Window move or resize ends |
| `window/maximized` | Bool | Maximise state changes |
| `shell/lastTab` | Tab name | Tab changes |
| `shell/theme` | `dark` or `light` | Theme combo changes |
| `devices/connected` | Ordered list of connection strings | Explicit connect or disconnect only |
| `selection/globalId`, `selection/name` | Strings | Shared selection identity changes |
| `layout/configColumns` | Two fractions of the width | Splitter drag ends |
| `layout/liveTree` | Fraction of the width | Splitter drag ends |
| `layout/liveCharts` | Fraction of the height | Splitter drag ends |
| `layout/instanceSections` | Fractions of the height per instance host, keyed by the host's global id | Splitter drag ends |
| `tree/config/expanded`, `tree/config/collapsed` | Lists of path keys | Expansion toggles, outside a rebuild |
| `tree/live/expanded`, `tree/live/collapsed` | Lists of path keys | Expansion toggles, outside a rebuild |
| `properties/collapsedGroups` | List of component global id plus property path | Group toggles |
| `spectrum/levelMin`, `spectrum/levelMax` | Numbers in dBFS | Range commit or Reset |
| `preview/history` | Seconds | History commit in the Configuration preview column |
| `live/history` | Seconds | History commit on Live View |
| `spectrum/lines` | Line count, a power of two | Lines commit on Live View |

**REQ-PERSIST-03** Splitter positions are stored as fractions, never as pixel counts, so a layout survives a change of window size or display scale.

**REQ-PERSIST-04** Property group state stores only collapsed groups, since expanded is the default; tree state stores both because defaults differ by node type.

## Write policy

**REQ-PERSIST-05** A setting is written when the user action that changes it completes, never during a rebuild, and never on a timer. Values that change continuously, such as a drag, are written when the gesture ends, or, where the toolkit reports no end of gesture, shortly after the last change.

**REQ-PERSIST-06** Expansion entries whose device is neither in the connected list nor connected are pruned on write: their keys open with the connection string, so the device is known from the key alone. Group and instance-section entries are keyed by global id, which names no device that is not connected, so they are not pruned and may accumulate. An instance-section entry is still dropped when its host is next shown with a different number of sections than the entry holds, since the fractions no longer describe anything. Only the host knows its section count, so until it is shown the entry is kept.

## Reading

**REQ-PERSIST-07** A missing key yields the default from the UX pages. An unknown key is ignored and preserved. A key whose value does not parse yields the default. A file that cannot be read at all, meaning the open fails or the settings facility rejects the contents whole rather than one entry at a time, is renamed aside with a `.corrupt` suffix and the application starts with defaults, reporting this once through the error dialog.
