# 03 UX: Shell

Requirement area: `REQ-SHELL`

The shell is the window that holds the three tabs and everything the tabs share: the theme, the glyph set, scaling, how busy work and errors are presented, how modal dialogs behave, and which parts of the window state survive a restart. Every later UX page refers to this one instead of restating it.

## Window and tabs

![Shell wireframe](../figures/wire-shell.svg)

**REQ-SHELL-01** The application has one main window titled "openDAQ Explorer" with a tab strip across the top holding exactly three tabs, in this order: Devices, Configuration, Live View.

**REQ-SHELL-02** On launch the tab that was active when the application last closed is shown. On first launch, Devices is shown.

**REQ-SHELL-03** Window position, size and maximised state are restored on launch. A saved position that lies on no connected display is discarded and the window is centred on the primary display. Negative coordinates are valid positions, since displays to the left of or above the primary one have them. With nothing saved, the window opens at 1280 by 800 points at the reference scale, centred on the primary display.

**REQ-SHELL-04** The window should not shrink below 1024 by 640 points at the reference scale. Below that the Configuration tab cannot show its three columns legibly.

**REQ-SHELL-05** A tab that is not visible keeps its state. Its models continue to receive refreshes and its signal readers continue to run, so switching back shows current data immediately and a device removed while the tab was hidden has already released its readers. Only drawing is skipped.

## Theme

The theme is a table of named tokens with a dark and a light value each. Every control refers to a token by name and never to a colour, so switching between the two columns changes the whole window at once and nothing can drift between panels. The user picks the column; the application does not read the operating system's preference, because no cross-platform toolkit exposes it reliably and a wrong guess is worse than a default.

**REQ-SHELL-06** Every colour the application draws is one of the tokens in this table, referenced by name, and no other colour literal exists in the application's own code, in either theme. Only what the operating system draws on the application's behalf is outside this rule and is not themed: the window's title bar and resize border, the platform file dialog, the text caret, and the selection highlight inside a text field. Everything else the user sees is the application's own surface and follows the tokens, popups, context menus, tooltips and drop-down lists included, whether the application paints them itself or builds them from the UI library's own popup container. What it must not do is fall back to a platform menu or drop-down whose colours it cannot set.

| Token | Dark | Light | Used for |
|---|---|---|---|
| Background | `#1A1A1A` | `#F4F4F4` | Window body, chart canvas |
| Panel | `#242424` | `#FFFFFF` | Toolbars, popups, context menus, dialog bodies, list and tree backgrounds |
| Field | `#2A2A2A` | `#EAEAEA` | Editable input backgrounds, buttons |
| Accent | `#F97316` | `#F97316` | Selection, focus, headers, device names, signal trace, orange status dot, disclosure triangles |
| Text | `#EEEEEE` | `#1A1A1A` | Primary text |
| TextDim | `#CCCCCC` | `#4A4A4A` | Secondary text: connection strings, axis labels, series names |
| TextDisabled | `#888888` | `#9A9A9A` | Disabled controls, non-clickable menu items |
| ReadOnlyText | `#666666` | `#8C8C8C` | Text of read-only fields, on the Field background |
| ButtonText | `#C0C0C0` | `#333333` | Button labels in the normal state |
| Grid | `#333333` | `#E2E2E2` | Chart grid lines |
| Separator | `#3A3A3A` | `#D2D2D2` | Splitters, borders, chart frame |
| OkText / OkBody | `#6EE78B` / `#183520` | `#1E8E4A` / `#DFF5E6` | Status "Ok" and the Active state: text and border in OkText, body in OkBody |
| WarnText / WarnBody | `#F5D94E` / `#383012` | `#8A6D00` / `#FFF3C4` | Status "Warning" |
| ErrText / ErrBody | `#F87171` / `#3A1B1B` | `#C43C3C` / `#FBE3E3` | Status "Error", error messages, ports requiring a signal that have none |
| DotGreen | `#4CC38A` | `#2FA46F` | Active component, connected device |
| DotOrange | `#F97316` | `#F97316` | Warning, reconnecting |
| DotRed | `#E04F4F` | `#D94343` | Error, unreachable |
| DotGrey | `#6A6A6A` | `#9A9A9A` | Inactive component, disconnected device |

**REQ-SHELL-07** The theme is Dark or Light, chosen with a small combo at the right end of the tab strip labelled with the current choice. The default is Dark. The choice persists.

**REQ-SHELL-08** Switching the theme re-applies every token immediately and everywhere, including charts, glyphs, status pairs, popups and dialogs. Nothing needs a restart and nothing keeps the old colour. Only the operating system's own chrome is unaffected.

**REQ-SHELL-09** Status severity is carried by colour and never by text alone: Ok in the Ok pair, Warning in the Warn pair, Error in the Err pair. A status button or badge draws its border and text in the light tone and its body in the dark tone of the same pair.

**REQ-SHELL-10** Read-only fields draw ReadOnlyText on Field and do not react to hover or click. A read-only field is visibly distinct from a disabled field: disabled means "not applicable right now", read-only means "the device will not accept a write".

**REQ-SHELL-11** All text is set in Roboto Medium, rasterised at the current size. The font ships with the application, so the interface looks the same on a machine that has none installed; it is never taken from the operating system's fonts, and the application loads no asset at run time from anywhere but what it ships itself. Whether the shipped copy is registered from memory or from its own file is the stack's affair: some font APIs accept only a path.

## Glyphs

Icons are drawn from primitives at the current row height, so nothing depends on a glyph existing in a font and colours are exact. One drawing routine per glyph, used by every list, tree and toolbar.

![Glyph sheet](../figures/glyphs.svg)

The sheet above is the reference for shape. Each glyph is designed in a 48 by 48 box with 3-wide round-capped strokes. The sheet fixes shape, never size. A size here is the larger dimension of the drawn mark at the reference scale, its width or its height, whichever is greater, never a box the mark sits inside: a device state glyph is 10 points, a node glyph 12 points and a status dot 6 points, all independent of the row height. Measuring width alone would make a tall mark such as the plug or the antenna overflow its row. Strokes keep the sheet's proportion to the mark but are never thinner than 1.25 points at the reference scale; at a node glyph's size the sheet's proportion alone gives under a point, which does not read. Scaling a glyph to the row height instead leaves a status dot barely two points wide at the base text size, which no one can read, and deriving a size from the sheet's own design cell leaves it smaller still, since no glyph fills its cell. The sheet has no background and draws the node glyphs in a neutral grey so it reads on light and dark pages; in the application they always use the TextDim token.

**REQ-SHELL-12** The glyph set is exactly the following, drawn from primitives to match the glyph sheet, and each meaning has one glyph everywhere it appears.

| Glyph | Drawn as | Colour | Meaning |
|---|---|---|---|
| Device | Instrument: a wide rounded box with a row of three connector rings | TextDim | A device or sub-device node |
| Folder | Folder outline with a tab | TextDim | A grouping node such as Channels or Signals |
| Channel | Antenna: a vertical line with two arcs | TextDim | A channel node |
| Function block | Block: a square with an input line entering on the left and an arrowed output line leaving on the right | TextDim | A function block or instance node |
| Input port | Plug: a rectangle with two prongs | TextDim | An input port node |
| Signal | Waveform: a short sine polyline | TextDim | A signal node |
| Connected | Check mark | DotGreen | Device connected |
| Disconnected | Filled circle | DotGrey | Device known but not connected |
| Reconnecting | Ring, unfilled | DotOrange | Connection lost, SDK retrying |
| Unreachable | Filled circle | DotRed | Connection unrecoverable, application retrying |
| Expanded, Collapsed | Triangle pointing down, pointing right | Accent | Disclosure state of a tree node or group |
| Status dot | Small filled circle | DotGreen, DotGrey, DotOrange, DotRed | Component active, inactive, warning, error |

**REQ-SHELL-13** A status dot or state glyph shows a tooltip naming its meaning when hovered, for example "Active", "ComponentStatus: Overrange", "Reconnecting", so that colour is never the only way to read it.

## Scale

**REQ-SHELL-14** Every size, padding, font size and stroke width is expressed at a 96 DPI reference and multiplied by the display's scale factor, determined at start-up and re-applied when the window moves to a display with a different factor. No layout value is a raw pixel count. A point in this specification is one device-independent pixel at that 96 DPI reference, never a typographic point: 14 points is 14 pixels on an unscaled display, not 18.7. Reading it the other way makes every size a third too large.

**REQ-SHELL-15** The base text size is 14 points at the reference scale, naming the font's em size rather than its cap height or the line height its ascent and descent produce. A toolkit whose own font size means something else is converted to it from the font's metrics, never approximated by a number that happens to look close. Row height in lists and trees is the rendered text height plus 4 points of padding, taken from the font rather than computed from the base size. A row carrying a control is instead as tall as that control needs plus the same padding: the text rule is a floor and not a ceiling, and a button squeezed into a row measured for bare text reads as pinched.

## Busy work

Anything that can wait on a device runs off the interface thread. While it runs the user sees either a busy state on the control that started it or a blocking dialog.

**REQ-SHELL-16** A control that started background work shows a busy state on itself, is disabled until the work finishes, and leaves every other control usable. The busy state is a spinner or an ellipsis in the control's own label; the control does not change size. This is the default for connect, disconnect, rescan, property writes, callable invocations, mode changes, add and remove function block, port connect and active toggle.

**REQ-SHELL-17** A blocking busy dialog is used only for loading and saving a configuration, because those rewrite the whole object graph and no other interaction is meaningful meanwhile. The dialog blocks interaction with the window's content, is centred, reads "Loading configuration…" or "Saving configuration…", has no Cancel because the SDK operation cannot be interrupted, and the window keeps rendering behind it. It does not block the window's own close button: closing the window is still possible and follows the shutdown rule in the architecture pages. The dialog is shown for as long as the operation runs and no longer, which for a small device may be a single frame.

**REQ-SHELL-18** A result produced by background work, or a change reported by a core event, is visible within 100 milliseconds of arriving, or, when a command is executing on the worker, within 100 milliseconds of that command completing. An idle application does not poll for it. Charts keep drawing throughout, because they draw from the sample buffers and make no SDK call.

**REQ-SHELL-19** While no chart is drawing samples and no input arrives, the application does no work of its own: no timer of its own runs, no thread of its own is awake, and nothing polls. A device waiting on a scheduled retry is the one exception: its countdown is work the user asked for by leaving the row retrying, and the wake-ups it needs stop when the row does. Processor time the SDK spends on its own acquisition threads for a connected device is outside this rule and cannot be avoided, and so is time the graphics driver spends on threads of its own that the application neither starts nor wakes. While any chart is receiving samples the application renders continuously.

## Errors

**REQ-SHELL-20** Every failed operation the user did not see fail inline is shown in the error dialog: a modal with a title naming the operation, a read-only multi-line text area holding the complete message, a Copy button that copies the whole text, and a Close button. A one-line message box is never used for an error.

**REQ-SHELL-21** Errors from background work are shown regardless of which tab is active. When several errors arrive before the user dismisses the first, they are shown one after another in order. An error that arrives while another dialog is open waits until that dialog closes, since dialogs never stack.

**REQ-SHELL-22** Inline failures, such as a rejected property write, show the device's own message next to the control that failed, in ErrText, until the control is next edited or the device reports a value for it other than the one it held when the operation completed. A refresh that reads the same value back leaves the message standing; every completed operation is followed by one, so clearing on any refresh would erase the message before it could be read. The field returns to the live value at the same time, so the user sees both what the device holds and why the change was refused.

## Modal dialogs and popups

**REQ-SHELL-23** Modal dialogs are centred on the main window, dismiss with Escape and with their Close or Cancel button, and never stack: opening a dialog while another is open is not possible because every control that opens one is disabled while one is shown.

**REQ-SHELL-24** A dialog or popup whose subject disappears, for example the Info dialog of a component that is removed by another client, closes itself without an error. The refresh that removed the subject is what closes it.

**REQ-SHELL-25** Popups and context menus draw on Panel, highlight the hovered item in Accent, show an item the user cannot act on in TextDisabled rather than omitting it, and close on Escape or on a click outside. This holds whether the application paints the popup itself or builds it from the UI library's own popup container.

**REQ-SHELL-26** The values a context menu displays are read when it opens and held while it stays open, so a remote change cannot alter the text under the pointer.

**REQ-SHELL-27** A dialog hides nothing: text wraps within its column or panel and the row grows, never clipped or ellipsised. Every key and every value a dialog shows is copyable on its own through a right-click on it; a "name: value" line offers each half. Ellipsis is used only where space is fixed and the full value is available elsewhere, such as chart labels and tree rows.

## Splitters

**REQ-SHELL-28** Every divider between panes is a draggable splitter 4 points wide, in Separator, turning Accent on hover and while dragged. The pointer takes the platform's resize shape while it is over a splitter and only there; it returns to the ordinary pointer as soon as it leaves, including when it leaves onto a pane. A pane cannot be dragged below 120 points at the reference scale, so no pane can be collapsed to nothing.

**REQ-SHELL-29** Splitter positions persist and are restored on launch. They are written when the drag ends, not during it.

## Keyboard

**REQ-SHELL-30** Escape closes the topmost popup or dialog. Enter commits the field being edited. Tab and Shift+Tab move between editable fields in a form. Nothing else is bound; the application is mouse-first.

## Icon

**REQ-SHELL-31** The application has one icon, shipped with it and used for its window, its entry in the task switcher and task bar, and the executable itself. It is optically adjusted at small sizes, where fine detail cannot survive, but remains recognisably one mark. Each size the platform asks for is supplied from a shipped copy rather than scaled at run time from a single raster, since a downscaled large raster is visibly worse than artwork cut for the size.

The icon is a shipped asset, not something the application draws, so its colours are its own and are not drawn from the theme table. It does not change with the theme: the chrome around it belongs to the operating system, so the icon must read on a light and on a dark system background alike.

## What the shell persists

The shell owns these settings. The full key table is in the persistence page.

- Window position, size and maximised state
- Last active tab
- Theme mode
- Splitter positions for the Configuration columns, the Live View split, the Live View chart split, and an instance host's preview sections
