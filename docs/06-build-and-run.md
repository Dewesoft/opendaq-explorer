# 06 Build and run

Requirement area: `REQ-BUILD`

What must be true of any implementation's build, regardless of stack. The stack guides say how each requirement is met with the tools of that stack and add nothing that contradicts this page.

## Portability

**REQ-BUILD-01** The implementation builds and runs on Windows, Linux and macOS, on x86-64 and ARM64, from a single unmodified source tree, for every pair of platform and architecture the openDAQ SDK is published for in the stack's form. A pair the SDK does not cover is out of scope, and the README names it. A pair the SDK covers but another dependency publishes no binary for is built from that dependency's source.

**REQ-BUILD-02** No committed file contains an absolute path, a drive letter, a user's home directory, a machine name, or any value valid on only one machine or one platform. Build presets, editor configuration and helper scripts are committed files.

**REQ-BUILD-03** Platform-specific code is confined to the shell entry point and to the settings facility. No view, model or service contains it. What counts is platform *behaviour*: asking the system where the executable lives, where a user's files belong, how a window is placed. A standard-library call that is merely spelled differently on one platform, such as a thread-safe time conversion, is not platform-specific code in this sense and may sit wherever it is used; confining those would push unrelated formatting into the entry point and make the rule useless.

## Dependencies

**REQ-BUILD-04** The openDAQ SDK is not vendored or downloaded by the build. The build locates an installed SDK through the stack's standard mechanism, with the location supplied from outside the tree, and checks the minimum version. A missing or too-old SDK fails configuration with a message naming the SDK, the minimum version, and how to point the build at an installation. Where the stack distributes the SDK as an ordinary package dependency, the dependency declaration carries the minimum version and satisfies this requirement by itself: there is no location to supply from outside the tree and nothing for the build to fail on.

**REQ-BUILD-05** Every other dependency is pinned to an exact version in one place. A dependency the build downloads itself can instead be pointed at a local copy through one variable per dependency, for offline builds, and nothing is downloaded for a dependency that has one. Where the stack resolves dependencies through a package manager instead, its lock file is the one place and its own offline mode is the local copy; there is nothing per dependency to provide and none is expected.

**REQ-BUILD-06** Every dependency other than the SDK may be redistributed inside a closed-source binary, linked statically or otherwise, without obliging the distributor to publish the application's source or object files. A permissive licence satisfies this outright; so does a copyleft licence carrying an exception that grants it explicitly. A licence that would require publishing the application, or shipping object files so the dependency can be relinked, does not. The implementation's README names each dependency's licence, including any font or other asset embedded in the binary. Where a built binary is distributed and not only its source, those notices travel with it, in the archive beside the executable or reachable from the application itself: several of these licences require their notice to accompany the binary, and a file left behind in the repository does not satisfy them.

## Building and running

**REQ-BUILD-07** Building requires no edit to any file in the tree. Running the result requires no environment variable and no manual copying: the build places or references the SDK runtime and its modules so that the executable starts from the build output as-is.

**REQ-BUILD-08** Where a dependency ships separate builds per configuration, the deployment step selects the one matching the configuration being built. A mismatch must fail at build time, not at start-up. Where a dependency ships one configuration only, every configuration of the application is built to be compatible with it, and the README says so. A stack whose dependencies have no per-configuration builds has nothing to do here.

**REQ-BUILD-09** Modules are found in the order given in the session page: the environment variable when it is set, otherwise the SDK's own default.

## Repository hygiene

**REQ-BUILD-10** Each implementation has a `README` stating the prerequisites with minimum versions, the exact commands to configure, build and run on each platform, and any deviation from this specification with its reason. The README is the only place such a deviation may be recorded.

**REQ-BUILD-11** The committed tree contains no debugging residue: no loggers or tracers that write files, no profiling hooks, no dead or commented-out code, no editor-specific configuration that encodes local paths.
