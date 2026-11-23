# 04 Architecture: Change tracking

Requirement area: `REQ-EVT`

The application learns that something changed from openDAQ's core events and from its own completed commands. It answers every such notice with the same operation, the refresh, at most once per frame. There are two triggers and one exception for the property editor.

```mermaid
flowchart LR
    E[Core event, SDK thread] -->|name not a property value event| F1[refresh flag]
    E -->|property value event on the selected component| F2[property flag]
    M[Command completed, worker] --> F1
    R[Registry version changed] --> F1
    F1 -->|start of frame| RF[Refresh]
    F2 -->|start of frame| PR[Re-read property snapshot]
    RF --> T[rebuild tree model]
    RF --> C[re-read cached display values]
    RF --> PR
    RF --> K[reconcile readers by signal id]
    RF --> S[restore selection, close orphaned dialogs]
```

## The refresh

**REQ-EVT-01** A refresh does, in order: rebuild the tree model from the object graph; re-read every cached display value, meaning connection states, names, status dots, toolbar state and signal value ranges; restore the selection by identity in every tree; re-read the property snapshot of the selected component; reconcile the reader pool against the set of signals now shown; and close any dialog or popup whose subject no longer exists. The selection is restored before the two steps that depend on it: which component's properties are read, and which signals are shown, both follow from what is selected in the rebuilt model.

**REQ-EVT-02** A reader survives a refresh when its signal, identified by global id, is still shown by the same consumer. Only readers for signals that vanished are stopped, and only for signals that appeared are started. A refresh therefore never blanks a chart whose signal is still there.

**REQ-EVT-03** At most one refresh runs per frame or event-loop turn, at its start, before drawing. Any number of triggers arriving between two frames produce one refresh.

## Trigger 1: refresh

**REQ-EVT-04** The refresh flag is set by: any instance-wide core event whose name is not "PropertyValueChanged" or "PropertyObjectUpdateEnd"; the completion of any command on the worker, successful or not; and any change of the device registry version. Nothing else sets it. In particular a selection change is not a trigger: it changes what is shown, not the object graph, so it loads the newly selected component's properties, rebuilds the instances column, reconciles the readers and moves the other tabs' selection, all from the model already held. Those four steps are an operation in their own right, sharing four of the refresh's six and running where the refresh does not. Loading the properties reads the SDK, so the operation is a display read like the refresh: it waits for a command in flight on the worker and runs on that command's completion. An implementation that never builds one shows an empty property form and a chart that never draws on every selection.

**REQ-EVT-05** The application subscribes exactly once, at start-up, to the instance-wide core event from the context, and keeps that subscription for its lifetime.

## Trigger 2: property snapshot

**REQ-EVT-06** The property flag is set by "PropertyValueChanged" and "PropertyObjectUpdateEnd" events from the selected component's own core event. The application subscribes to the selected component when the selection changes to a different component and unsubscribes from the previous one, and from the last one at shutdown. When the flag is set only the property snapshot is re-read.

**REQ-EVT-07** Property value events are ignored at the instance level. Acting on them there would rebuild the tree for every value written anywhere, including by the user typing.

## Handler contract

**REQ-EVT-08** A handler reads the event name, sets the corresponding flag, wakes the interface thread and returns. It does not read the graph, does not block, and does not hold a reference to any view. Flags are atomic and outlive any subscriber, so an event that arrives after its subscriber is gone still sets a valid flag and does no harm.

## Cost

**REQ-EVT-09** The refresh reads the whole graph on the interface thread. On a remote device this is many round trips, and a chatty device can trigger it every frame. This is accepted because the reads are bounded by the graph size, happen at most once per frame, and never restart a reader. An implementation that finds the refresh too slow on a given device bounds the frame cost by spreading the reads over several frames, not by skipping events.

**REQ-EVT-10** Events named "TypeAdded" and "TypeRemoved" set no flag. Nothing in the application displays type registrations.
