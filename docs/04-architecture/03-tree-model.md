# 04 Architecture: Tree model and identity

Requirement area: `REQ-TREE`

Both trees are drawn from one plain model built by the refresh. This page defines that model, how a node is identified across rebuilds, how expansion state is stored, and the shared selection identity the tabs synchronise through.

## Node

**REQ-TREE-01** A node holds: a type tag, one of device, folder, channel, functionBlock, inputPort, signal; the bare name as the SDK reports it; the global id, possibly empty; the connection string of the owning device; the SDK component reference; the child list in the SDK's order; the path key; and the cached display state, meaning the status dot colour and tooltip, the active flag, and for device nodes the registry state.

**REQ-TREE-02** One walker builds the full model per refresh, walking each connected device: its channels, each with the function blocks it hosts, walked as any function block is, then the channel's own input ports, then its value signals; the device's function blocks with their input ports and value signals, then the value signals of their child instances lifted under the block while the instances themselves are kept aside for the instances column; sub-devices recursively; and value signals directly when the device has no channels. Each tab draws a projection of that model: the Configuration tree shows everything, folders included; the Live View tree hides folders, input ports and inactive signals.

**REQ-TREE-03** The tree is drawn from the model without any SDK call. Anything a row needs is in the node's cached display state, filled by the refresh.

## Path key

**REQ-TREE-04** A node's path key is the sequence of its ancestors' segment keys and its own, joined by a separator character that cannot occur in a name or a connection string, where a segment key is the type tag and the bare name. When two siblings would produce the same segment key, the second and later ones append an ordinal: a character that cannot occur in a name, followed by the one-based position among the colliding siblings. Any form does, so long as no name can produce the same segment key. The root segment of a device is its connection string. The displayed label is never part of the key, because it carries decoration that differs between builds.

Connection strings contain slashes and colons, so neither is a safe separator; a control character such as the unit separator is.

## Expansion store

**REQ-TREE-05** Expansion state is a map from path key to expanded or collapsed, one map per tree, owned by the application and persisted. Each node is drawn with its state taken from the map, and the map is updated from the node's reported state after drawing. Nodes absent from the map use the default in the UX pages.

**REQ-TREE-06** Applying saved state never writes it back: only the user's own expand or collapse changes the store, so restoring a tree cannot overwrite the map with the defaults it is part-way through replacing. A stack that draws its rows afresh each frame satisfies this by construction, having no apply pass to guard.

**REQ-TREE-07** Entries whose root connection string is neither in the persisted device list nor currently connected are pruned when the store is written, so the map does not grow with every device ever seen.

## Shared selection identity

**REQ-TREE-08** The shared selection identity is one value for the whole application: global id, bare name, owning connection string, and a version that increments on every change. Whichever tab the user selects in writes it. The global id and bare name persist across restarts.

**REQ-TREE-09** Matching an identity against a tree finds the first node in tree order whose global id equals the stored id. Only when the stored id is empty, or no node has it, does matching fall back to the first node whose bare name equals the stored name and whose owning connection string matches when one is stored. The fallback is provisional: while the stored id is unmatched, every refresh tries the id first and moves the selection to the node that carries it when it appears, as when the right device connects after an identically named one.

**REQ-TREE-10** A tab that applies an externally changed identity does not republish it. Each tab compares the identity version against the last one it handled and acts once per change.

## Release order

**REQ-TREE-11** When the refresh replaces the model, the readers are reconciled first, then the old model's SDK references are released, then the new model is installed. No view holds a pointer into the old model across a frame boundary.
