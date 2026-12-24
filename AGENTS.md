# Operating rules for assistants building from this repository

These rules are for an AI assistant, or a person acting like one, who builds an implementation from [`docs/`](docs/README.md) and a guide in [`guides/`](guides/). They cover how to work, and nothing here changes a requirement.

## Reading order

Read `docs/` in the numbered order given by its README, then the guide for the chosen stack, then this file. Do not start writing code before the reading is complete: most of the mistakes an implementation can make are decided in the architecture pages, which come after the UX pages.

Do not read `implementations/` or the repository's history when building a new implementation. The existing implementations are reference builds made from the specification. An implementation built by reading them tests nothing, and it inherits their deviations as though the specification required them.

## Building a profile

A profile in [`profiles/`](profiles/) names a subset of the requirements, for a build that has to be smaller than the whole application. Build one only when asked to, by name. Read everything a full build reads, then the profile, and follow the profile's own reading rules: what it leaves out is absent, never stubbed. The profile's validation section replaces the walkthrough under Finishing, and a step it leaves to a person is reported as not run.

## Tooling for SDK lookups

The specification names openDAQ concepts, never SDK identifiers. To find what a concept is called in the chosen stack, use the [DewesoftE plugin](https://github.com/Dewesoft/ai-plugins) when it is available in the session. Its MCP server, `dewesoft-e-mcp`, also works without the plugin, and so does the openDAQ MCP server. They answer API questions directly and are the preferred route.

When none of them is available, look the answer up in the installed SDK for the chosen stack: its headers, type stubs, reference documentation or interactive introspection, whichever the stack provides. Do not guess an identifier and do not infer one from another language's naming.

None of them is a prerequisite. An implementation built without them must be indistinguishable from one built with them.

## Prerequisites

- Before installing anything, say what is missing, which minimum version is needed, and how you propose to obtain it. Proceed only after explicit confirmation.
- Never replace, upgrade or reconfigure an existing installation unless asked to.
- Never carry out a step that requires the user's account, credentials or licence acceptance. Describe the step and stop.
- Obtain each dependency through whichever channel the user's licence for it permits. Do not recommend one.

## What may be committed

- Nothing user-specific or machine-specific: no absolute paths, drive letters, home directories, machine names, or values valid on one platform only. This applies to build presets, editor configuration and helper scripts as much as to source.
- No debugging residue: no loggers, tracers or profilers that write files, no dead code, no commented-out code, no notes about the session that produced the code.
- Comments explain why, not what, and describe the code as it is. No change history, no references to earlier versions, no plan or phase references.

## When the documents disagree or fall short

- The specification wins over a guide. Report the disagreement rather than silently following the guide.
- When something is underspecified, choose the reading a careful colleague would, implement it, and record the choice in the implementation's README under deviations, with one sentence of reasoning.
- Do not add features, options or configuration the specification does not ask for.

## Finishing

- Run the validation walkthrough in `docs/05-validation.md` against the reference devices and report each step's result honestly. A step that fails is reported as failing, with what was observed.
- The walkthrough includes visual checks: capture the window on each tab as the page describes and compare against the wireframes. A build that only starts and stays alive is not verified; a dead worker thread or an ignored setting looks identical to success from the outside.
- The build is finished when every step passes, the README is complete, and the tree passes the repository check in the last step.
