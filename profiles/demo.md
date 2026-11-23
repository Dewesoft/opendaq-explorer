# Profile: demo

A profile names a subset of the requirements in [`../docs/`](../docs/README.md). It defines no requirement of its own. An implementation built under it is the application the specification describes with the out-of-profile parts absent, and it becomes the full application by building the rest.

This profile is the smallest cut that still shows the product on all three tabs: find devices and connect to one, browse its tree and edit its plain properties with a live preview beside them, and watch one signal as a rolling time chart. It exists so that a build fits inside a live demonstration. The architecture is kept whole, with the worker, the reader threads, the reaper and the event-driven refresh, because a simpler engine would contradict the specification where a subset must only shorten it.

## Reading a profile

- Read the whole specification and the stack guide, as for a full build. The out-of-profile pages are context: they explain what the in-profile rules are shaped around.
- Build the requirements listed under [In profile](#in-profile) and no others. An out-of-profile requirement is absent, never stubbed: no disabled control, no placeholder, and no field, parameter or setting kept for it.
- Where an in-profile requirement mentions a feature whose own requirements are out of profile, that clause does not apply. The same holds inside a list: a field, token, glyph or table row that only out-of-profile features use is left out, even where an in-profile requirement names it. The next section lists the consequences so that nobody has to derive them.
- A dependency, glyph or asset that only an out-of-profile feature uses is not fetched, drawn or shipped.
- The figures are drawn for the full application. A control the profile removes is absent and its neighbours close up.
- The implementation's README names the profile it was built under.

## The application under this profile

**Shell**

- Every launch opens on Devices.
- The Dark column of the theme table is the only theme and there is no theme control. Colours are still tokens referenced by name.
- Nothing is stored. There is no settings file, every launch is a first launch, and every value a page says persists takes that page's default instead.
- Panes keep their default sizes on every tab. A divider is drawn as the shell page draws a splitter, 4 points wide in Separator, and does not react to the pointer.
- There is no application icon and no file dialog, so the stack guide's dependencies for them are not fetched.

**Devices**

- The toolbar holds Rescan and the summary. Rows are ordered by the name discovery reported and are not selectable. A row never moves, including when connecting changes its name.
- A device is Disconnected, Connecting, Connected or Disconnecting. Every connect is a manual attempt, so a failure returns the row to Disconnected and opens the error dialog.
- The empty list reads "No devices found. Use Rescan."

**Configuration**

- The tab has no toolbar. Its three columns fill it.
- The property editor's header always reads "Properties", and a row is read-only only when the property itself reports read-only.
- The editor has rows for five value types: Bool, Int, Float, String and Selection. Int, Float and String are plain fields with no dropdown of suggested values.
- The editor re-reads its rows after its own writes and on every refresh. It does not subscribe to the selected component's own event, so a value changed elsewhere appears at the next refresh.
- The third column is always titled "Preview" and holds the History control and the charts. No component is an instance host: a function block is previewed like any other component, and its input ports are tree rows and nothing more. Its child function blocks are not tree nodes; their output signals are listed under it, as the tree model page says.

**Live View**

- The tab is the signal tree and the time chart, which takes the whole chart area.

**Both trees**

- Expansion starts from each tree's own defaults and lasts for the session.
- Each tab keeps its own selection and re-selects it after a refresh by global id, or by path key for a node that has none, such as the application's own folders. No selection is shared between tabs.

Two things the cut leaves open are settled here.

- Only the time-series reader exists, so a signal that fails the streaming page's test for one, which asks for a domain signal, no dimensions and a numeric scalar sample type, is listed in neither tree and previewed nowhere. Showing it would need a mode this profile does not carry, and reading it with the wrong reader corrupts memory. A signal that has published no descriptor yet has not failed the test: it is listed and waits, as the streaming page says.
- A property whose value type has no row in the editor under this profile is left out of the form. That covers object and struct groups, callables, lists, dictionaries, ratios, complex numbers and enumerations.

## In profile

**Shell.** REQ-SHELL-01, REQ-SHELL-04, REQ-SHELL-05, REQ-SHELL-06, REQ-SHELL-10, REQ-SHELL-11, REQ-SHELL-12, REQ-SHELL-13, REQ-SHELL-14, REQ-SHELL-15, REQ-SHELL-16, REQ-SHELL-18, REQ-SHELL-19, REQ-SHELL-20, REQ-SHELL-21, REQ-SHELL-22, REQ-SHELL-23, REQ-SHELL-25, REQ-SHELL-30.

**Devices.** REQ-DEV-01, REQ-DEV-02, REQ-DEV-03, REQ-DEV-04, REQ-DEV-05, REQ-DEV-06, REQ-DEV-09, REQ-DEV-10, REQ-DEV-11, REQ-DEV-12, REQ-DEV-13, REQ-DEV-14, REQ-DEV-16, REQ-DEV-20, REQ-DEV-21, REQ-DEV-22.

**Configuration.** REQ-CFG-01, REQ-CFG-12. REQ-TREE-UX-01, REQ-TREE-UX-02, REQ-TREE-UX-03, REQ-TREE-UX-04, REQ-TREE-UX-05, REQ-TREE-UX-06, REQ-TREE-UX-07. REQ-PROP-UX-01, REQ-PROP-UX-02, REQ-PROP-UX-04, REQ-PROP-UX-05, REQ-PROP-UX-06, REQ-PROP-UX-07, REQ-PROP-UX-11. REQ-PREV-01, REQ-PREV-07, REQ-PREV-08, REQ-PREV-09.

**Live View.** REQ-LIVE-01, REQ-LIVE-02, REQ-LIVE-03, REQ-LIVE-04, REQ-LIVE-05, REQ-LIVE-07, REQ-LIVE-08, REQ-LIVE-12.

**Charts.** REQ-CHART-01, REQ-CHART-02, REQ-CHART-03, REQ-CHART-04, REQ-CHART-05, REQ-CHART-06, REQ-CHART-07, REQ-CHART-08, REQ-CHART-09, REQ-CHART-11, REQ-CHART-19, REQ-CHART-21.

**Layers.** REQ-ARCH-01, REQ-ARCH-02, REQ-ARCH-03, REQ-ARCH-04, REQ-ARCH-05, REQ-ARCH-06, REQ-ARCH-07, REQ-ARCH-08, REQ-ARCH-09, REQ-ARCH-10, REQ-ARCH-11, REQ-ARCH-12, REQ-ARCH-13, REQ-ARCH-14, REQ-ARCH-15.

**Session.** REQ-SESS-01, REQ-SESS-02, REQ-SESS-03, REQ-SESS-05, REQ-SESS-06, REQ-SESS-07.

**Change tracking.** REQ-EVT-01, REQ-EVT-02, REQ-EVT-03, REQ-EVT-04, REQ-EVT-05, REQ-EVT-07, REQ-EVT-08, REQ-EVT-09, REQ-EVT-10.

**Tree model.** REQ-TREE-01, REQ-TREE-02, REQ-TREE-03, REQ-TREE-04, REQ-TREE-11.

**Property model.** REQ-PROPM-01, REQ-PROPM-02, REQ-PROPM-03, REQ-PROPM-04, REQ-PROPM-05, REQ-PROPM-06, REQ-PROPM-07, REQ-PROPM-11.

**Streaming.** REQ-STRM-01, REQ-STRM-02, REQ-STRM-03, REQ-STRM-04, REQ-STRM-05, REQ-STRM-06, REQ-STRM-08, REQ-STRM-09, REQ-STRM-11, REQ-STRM-12, REQ-STRM-13, REQ-STRM-16.

**Build.** REQ-BUILD-01, REQ-BUILD-02, REQ-BUILD-03, REQ-BUILD-04, REQ-BUILD-05, REQ-BUILD-06, REQ-BUILD-07, REQ-BUILD-08, REQ-BUILD-09, REQ-BUILD-10, REQ-BUILD-11.

Nothing from the persistence page is in profile.

## Validation

This is a smoke test. A build that passes it is fit to show; only the full walkthrough in [`../docs/05-validation.md`](../docs/05-validation.md) accepts an implementation. Steps are cited from that page, and a sentence of a cited step that checks only out-of-profile requirements is skipped.

**Tree checks, run by the builder.** From V-S1, the searches of the tree and the README check, without the second-platform, local-copy and other-configuration builds. V-S3 as written. V-S2 is not run: it is a reading of the code against the architecture pages, and it takes longer than the build this profile exists to shorten.

**Launch check, run by the builder.** Start the application with no interaction and capture its window once discovery has finished. The window is titled "openDAQ Explorer", the tab strip holds Devices, Configuration and Live View, and the Devices tab lists both reference devices and the simulator as Disconnected rows with a Connect button each, under a summary that counts them. This proves the worker runs, its results reach the interface thread, the modules were found and the font and glyphs draw. With the window left alone the process's processor time is not measurably above zero. Close the window: the process exits within the join bound.

**At the window, run by a person.** V-02, the first two paragraphs of V-04, the first paragraph of V-05, V-06, V-11 and the rescan half of V-15. In a demonstration the presenter performs these steps in front of the audience. The builder writes no input harness for them and reports them as not run.

## Checking the profile against the specification

Every id listed here must be defined in the specification. The page a requirement lives on is renumbered when one is removed, so this file is updated in the same change as any other reference:

```sh
grep -ohE '^\*\*REQ-[A-Z-]+-[0-9]+' docs/03-ux/*.md docs/04-architecture/*.md docs/06-build-and-run.md \
  | tr -d '*' | sort -u > /tmp/defined
grep -ohE 'REQ-[A-Z-]+-[0-9]+' profiles/demo.md | sort -u > /tmp/profiled
comm -13 /tmp/defined /tmp/profiled   # ids listed here but not defined — must be empty
```
