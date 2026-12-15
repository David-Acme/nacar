# 0029. Plugins selected by flag, registration generated, manifests merged

Status: Proposed, 2026-12-15. Draft from proposal §2.1, §17, §22, §23, §24.1, §24.3 and §27. The owner accepts or changes it. Numbering: proposal Appendix C calls this topic 0021; this repository numbers it 0029 in writing order. ADR [0004](0004-platform-support.md) already sets the rule for platform files, and this ADR applies it to plugins.

## Context

Proposal §17 describes plugins "al estilo Drogon". A plugin is an optional feature. An app turns it on with a flag in `nacar.toml`, under `[plugins]` (§17.2, §24.3). §2.1 chooses static linking, generated from the flags, over dynamic loading: it is simpler, it works on iOS, it allows LTO and it gives smaller binaries.

§17.1 says which Drogon features the proposal copies:

- Yes: CMake options per capability, with dependencies between options (`CMAKE_DEPENDENT_OPTION`); a generated configuration header; `find_dependency` for what is enabled only.
- No: silent skipping of a capability when a dependency is missing. Requesting a plugin with a missing dependency is a configuration error that names the fix.
- No: registration through static initializers, because the static linker may discard them. The proposal generates an explicit `registerPlugins(App&)`, as Godot and Qt do.
- Yes: initialization in topological order, no cycles, shutdown in reverse (`initAndStart` and `shutdown`).

The rules for features come from vcpkg (§17.2): features are additive, and they do not choose between exclusive backends. The platform chooses the backend.

The repository has no `plugins/` folder and no plugin code. It has a platform-file rule (ADR 0004). `RULES.md` bans preprocessor conditionals and `file(GLOB)`. Sources must be listed in CMake.

Alternatives the proposal discusses: dynamic loading (rejected in §2.1), static initializers for registration (rejected in §17.1), silent skipping (rejected in §17.1). The proposal keeps the Drogon CMake options and the generated registration.

## Decision

1. Selection. A plugin is on when `nacar.toml` sets it under `[plugins]` (§17.2, §24.3).
2. Linking. Plugins are linked statically. Dynamic loading is not used (§2.1).
3. Generated files. The build writes `nacar_plugins.cc`, which defines `registerPlugins(App&)`, and `nacar/features.hxx`, which holds one constant per plugin: `inline constexpr bool HAS_SQLITE = true;` (§17.1, §17.2). Code tests the constants with `if constexpr`, because `RULES.md` bans preprocessor conditionals.
4. Disabled plugins. A disabled plugin has no headers on the include path and no CMake target. A use of it is a compile error, and the CLI names the flag that enables it (§17.2). A disabled plugin costs 0 bytes (§22).
5. Missing dependency. A plugin whose dependency is missing is a configuration error. The error names the fix (§17.1).
6. Lifecycle. Plugins start in topological order. Cycles are not allowed. Shutdown runs in reverse order (§17.1).
7. Features are additive. Turning one on never turns another off. Exclusive backends are chosen by the platform (§17.2).
8. Mapping. Each flag maps one to one to a vcpkg feature and to a Conan option (§17.2).
9. Manifests. Each plugin declares its Android permissions, `Info.plist` keys, entitlements and frameworks in `plugin.toml`. nacar merges them into the generated manifests. The usage texts come from `nacar.toml` (§17.2).
10. Anatomy. A plugin lives in `plugins/<name>/`. It has `plugin.toml`, a public port under `include/nacar/<name>/`, one implementation per platform, tests, a fuzz target if it parses input, documentation in `docs/reference/plugins/<name>.md`, and previews if it draws (§17.3). The app sees only the port (§17.3).
11. Platform files. A plugin's platform code follows ADR 0004. Each platform file is named `<stem>-<suffix>.cc`, chosen by `nacar_platform_source`. A platform with no file stops configuration with a `FATAL_ERROR` (ADR 0004, Decision).
12. Licences. Every dependency of a plugin must pass the allowlist of §23. The `license` field of `plugin.toml` declares it (§17.3).
13. Build. Plugin sources are compiled in the app's tree. Only the core is shipped precompiled (§27, mitigation for the combinatorial explosion of Conan package IDs).
14. Core. The core is always on and small. It holds base, platform, GPU, render, text, scene, runtime, input, accessibility, behaviours and `tr()` (§17.4).

## Consequences

- Compile-time feature checks go through `HAS_*` constants and `if constexpr`. The rule against preprocessor conditionals forces this.
- The two generated files are build outputs. The CLI owns them (§21).
- Plugin sources are listed in CMake by the generator, because `file(GLOB)` is banned (`RULES.md`).
- Each plugin has its own tests, fuzz target and documentation. The sqlite plugin is ADR [0030](0030-sqlite-plugin.md).
- Because plugins compile in the app's tree, each combination of flags compiles its own code. §27 accepts this as the mitigation for Conan package IDs.

## Open

- Folder layout. §17.3 draws plugin platform folders as `src/common/`, `src/android/` and `src/ios/`. §24.1 draws `src/platform/<platform>/`. ADR 0004 picks one file per platform by suffix for ports. It names folders only for the platform layer, the GPU backends and the mobile hosts. This ADR follows ADR 0004 for plugin ports. The owner confirms or changes that.
- Closed or open catalogue. The proposal lists the 1.0 plugins (§17.4). It does not say whether app authors can write their own plugins with the same rules.
- Versioning. The proposal does not say how a plugin's port version relates to the framework version, or how a plugin is upgraded.
- Schemas. `nacar.toml [plugins]` and `plugin.toml` appear only as examples (§17.2, §17.3, §24.3). Their keys are not specified. Examples include `pin` (for `http`) and `usage` (for `notifications`).
- Manifest conflicts. The proposal does not say what happens when two plugins merge the same manifest key.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §2.1, §17.1 to §17.4, §21, §22, §23, §24.1, §24.3, §27.
- ADR [0004](0004-platform-support.md), Decision (platform files and `nacar_platform_source`).
- `RULES.md`, sections Banned constructs and Include and build targets.
- Repository: top-level listing of this worktree has no `plugins/` folder.
- Cited by the proposal (not checked here): Drogon CMake and configuration templates, vcpkg features, Godot `register_module_types.gen.cpp`, Qt static plugins, Expo config plugins.
