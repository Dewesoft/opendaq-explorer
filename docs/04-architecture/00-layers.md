# 04 Architecture: Layers and threading contract

Requirement area: `REQ-ARCH`

The application is three layers over the SDK. The split is what lets the same design fit a retained-mode toolkit and an immediate-mode one: views draw from plain models, models are filled by a refresh, and everything that can wait on a device runs on a worker and reports back.

```mermaid
flowchart TB
    subgraph Views["Views — interface thread"]
        DV[Devices tab] --- CV[Configuration tab] --- LV[Live View tab] --- CH[Chart component]
    end
    subgraph Models["Models — plain data, interface thread"]
        TM[Tree model] --- PS[Property snapshot] --- SI[Selection identity] --- ES[Expansion store] --- RB[Sample buffers]
    end
    subgraph Services["Services"]
        SS[Session: instance, device registry, retry]
        CT[Change tracker: core events → refresh]
        RP[Reader pool: one thread per shown signal]
        ST[Settings]
        MW[Mutation worker: one serialised queue]
    end
    SDK[openDAQ SDK]
    Views --> Models
    Views -- commands --> Services
    Services -- refresh fills --> Models
    Services <--> SDK
```

## Layers

**REQ-ARCH-01** Views draw only from models and from their own transient state. During drawing no SDK call is made. A view that needs something it does not have marks the model dirty and draws the cached value.

**REQ-ARCH-02** Models are plain data: node lists, property rows, sample buffers, identities. They hold references to SDK objects so the services can act on them, but nothing else reads through those references except a refresh.

**REQ-ARCH-03** Services own the SDK instance, the worker, the readers and the settings store. Every SDK mutation is a command sent to the session and executed on the worker. Every SDK read for display happens inside a refresh, or inside the selection-change operation the change-tracking page defines, on the interface thread, guarded.

**REQ-ARCH-04** Views notify each other only through models: the shared selection identity, the device registry, and the dirty flags. No view calls another view.

## Threads

Five kinds of thread exist.

| Thread | Owns | Does | Never does |
|---|---|---|---|
| Interface | Models, views | Drains results, runs the refresh, draws, turns input into commands | Waits on a device, reads a signal, calls a mutator |
| Mutation worker, exactly one | Its queue | Executes commands in order: connect, disconnect, discovery, retries, property writes, callables, mode and lock, add and remove function block, port connect and disconnect, load and save configuration | Touches a model or a view |
| Reader, one per shown signal | Its stream reader and sample buffer | Reads samples, converts the time base, estimates the rate, appends to its buffer under a lock | Any SDK call other than reading; any UI work |
| Reaper, exactly one | The readers handed to it | Joins stopped readers with a bound, then releases their signal references | Touch a model or a view |
| SDK event | Nothing | Runs the core-event handlers: classify, set a flag, wake the interface thread, return | Read the graph, block, call back into the application |

**REQ-ARCH-05** The mutation worker is a single serialised queue. Commands run in the order they were issued and never concurrently with each other. A command's result, success or failure with the SDK's message, is posted to the interface thread and consumed at the start of the next frame or event-loop turn.

**REQ-ARCH-06** The worker accepts a stop request. On stop the command in progress completes, queued commands are discarded, and the interface thread joins the worker for at most 5 seconds. If the join times out the application exits anyway rather than hang; skipping SDK teardown is preferable to a window that cannot be closed.

**REQ-ARCH-07** Every reader thread has a stop flag. Stopped readers are joined off the interface thread by a reaper, each with a bound of about 2 seconds, which then releases the signal reference; the interface thread never waits on a reader. A thread is never forcibly terminated. A join that times out is reported once through the error surface and the thread is abandoned to exit on its own. A join that times out during shutdown is abandoned without a report, because by then the window and every error surface are gone; the shutdown order below is what keeps that from hanging the exit.

**REQ-ARCH-08** A core-event handler reads only the event's name and parameters, sets the flag its classification calls for, wakes the interface thread, and returns. It never reads the object graph, never blocks, and never posts a closure that captures a view.

**REQ-ARCH-09** Results and events reach the interface thread through queues or atomic flags drained at the start of every frame or event-loop turn. Whatever produces them wakes the interface thread so that an idle application shows the result within the shell's latency bound.

## Concurrency on the instance

**REQ-ARCH-10** Display reads never overlap a mutation. What waits is a refresh, meaning a read of the object graph; drawing from state the application already holds never waits and never stops, so a view fed by the device registry keeps painting throughout a start-up that occupies the worker from the first frame. A refresh requested while a command is executing on the worker waits for the command to complete, and the completion itself requests a refresh, so nothing is lost by waiting. Every SDK call is still guarded: a failing read keeps the previous cached value and never aborts the refresh; a failing mutation is reported through the error surface. A read that fails on a Connected device opens the error dialog titled "Reading from the device failed" the first time its message occurs and not again while the same message repeats, so a property that always fails to read does not reopen the dialog on every refresh.

The SDK serialises reads against mutations internally, so a read issued during a mutation blocks for the mutation's whole duration and can deadlock against it.

## Lifetime and shutdown

**REQ-ARCH-11** A model releases its SDK references only after the readers that used them have been stopped and joined, and only when the model is replaced by a refresh or torn down at shutdown.

**REQ-ARCH-12** Shutdown proceeds in this order: stop and join all readers; stop and join the worker; release all models; release the instance. Settings are written before the first step. Closing the window during a scan, a connect or a configuration load follows this order and completes within the join bounds above.

## Failure and diagnostics

**REQ-ARCH-13** Every element taken out of an SDK collection, and every object taken from a property value, is queried for the interface the application needs before that interface is used. An element that does not provide it is treated as absent.

**REQ-ARCH-14** No failure is silent. Every guarded SDK call that fails reaches the user through the inline message, the error dialog, a placeholder or a state glyph, whichever the UX pages assign. Catch-all handlers that discard an exception without reporting do not exist. The one exception is a failure that arises after the error surfaces are gone, which only shutdown produces; the reader rule above names the single case.

**REQ-ARCH-15** The application itself writes nothing to disk except its settings file and files the user explicitly saves, and produces no log, trace or profile files. What the SDK logs on its own is outside this rule.
