# Architecture decision records

This folder holds the decisions of nacar, one record per decision, numbered in
the order they were written. Only the owner accepts a record. The status of each
record is the one in its file. The numbers do not follow Appendix C of the
proposal (`propuesta-nacar-v2-cpp.md`, §26 and Appendix C), so the second table
maps each Appendix C number to the record that covers it.

## Index of the records in this folder

| Number | Title | Status | Source (spike or proposal section) |
|---|---|---|---|
| [0001](0001-clang-tidy-baseline.md) | clang-tidy baseline and the [[nodiscard]] policy | Accepted, 2026-12-14 | proposal §4.1 C16, §4.3 |
| [0002](0002-c-abi-naming.md) | C ABI naming, struct versioning and the C++ wrapper | Accepted, 2026-12-14 | proposal §6.1, §6.2 |
| [0003](0003-libfuzzer-entry-point.md) | libFuzzer entry point name | Accepted, 2026-12-14 | proposal §4.3, §19.1 |
| [0004](0004-platform-support.md) | Platform support: targets, platform files and verification | Accepted, 2026-12-14 | proposal §7.6, §18, §28 item 11 |
| [0005](0005-time-zones-per-platform.md) | Time zones: one TZif engine, one data source per platform | Accepted, 2026-12-14 | spike S8 (`docs/spikes/s8-locale.md`); proposal §7.2 |
| [0006](0006-environment-reads.md) | Environment reads and the concurrency-mt-unsafe function set | Accepted, 2026-12-14 | no proposal section; tunes ADR 0001 and follows ADR 0005 |
| [0007](0007-locale-ports-per-platform.md) | Locale: one port, one platform formatter per platform | Accepted, 2026-12-15 (owner) | spike S8 (`docs/spikes/s8-locale.md`); proposal §7.6 |
| [0008](0008-nac-bytecode-execution-path.md) | One execution path for .nac: bytecode in dev and release | Accepted, 2026-12-15 (owner) | spike S3 (`docs/spikes/s3-lang.md`); proposal §2.1, §9.2 |
| [0009](0009-gpu-backend.md) | GPU backend: SDL_GPU for drawing, presentation decided separately | Accepted, 2026-12-15 (owner) | spike S1 (`docs/spikes/s1-render.md`); proposal §11, §22 |
| [0010](0010-paragraph-layout.md) | Paragraph layout: own pipeline on HarfBuzz, FreeType, SheenBidi and libunibreak, native fonts and IME | Accepted, 2026-12-15 (owner) | spike S2 (`docs/spikes/s2-text.md`); proposal §14 |
| [0011](0011-accessibility-semantic-tree.md) | Accessibility: one semantic tree, thin platform adapters, AT-SPI2 over D-Bus | Accepted, 2026-12-15 (owner) | spike S5 (`docs/spikes/s5-a11y.md`); proposal §15 |
| [0012](0012-development-loop.md) | Development loop: relaunch for C++, live reload for .nac | Accepted, 2026-12-15 (owner) | spike S6 (`docs/spikes/s6-devloop.md`); proposal §20, §21, §22 |
| [0013](0013-ime-per-platform.md) | IME per platform | Accepted, 2026-12-15 (owner) | spike S4 (`docs/spikes/s4-ime.md`); proposal §14.3, §28 item 4 |
| [0014](0014-mit-licence.md) | MIT licence and the dependency licence allowlist | Accepted, 2026-12-15 (owner) | proposal §1, §23; Appendix C 0001 |
| [0015](0015-cpp20-core-and-c-abi.md) | C++20 core, public C ABI and the header-only C++ wrapper | Accepted, 2026-12-15 (owner) | proposal §5, §6, §28 item 8; Appendix C 0002 |
| [0016](0016-rulebook-flags-and-gates.md) | Rulebook, compiler flags and gates | Accepted, 2026-12-15 (owner) | proposal §3.3, §4, §19.3; Appendix C 0003 |
| [0017](0017-no-exceptions-and-result.md) | No exceptions and no RTTI in the core; Result and ErrorDefinition | Accepted, 2026-12-15 (owner) | proposal §28 item 1, §3.3 point 2, §7.1; Appendix C 0004 |
| [0018](0018-naming-convention.md) | Naming convention, UPPER_SNAKE constants, lowerCamelCase enumerators and the Windows macro safeguards | Accepted, 2026-12-15 (owner) | proposal §28 items 2 and 10, §3.3 point 4, §4.1 C12; Appendix C 0005 |
| [0019](0019-base-standards.md) | nacar::base standards: one standard per problem | Accepted, 2026-12-15 (owner) | proposal §7, §7.11; Appendix C 0006 |
| [0020](0020-flex-layout-yoga.md) | Flex layout with Yoga 3 | Accepted, 2026-12-15 (owner) | proposal §5.1, §10; Appendix C 0012 |
| [0021](0021-test-pyramid-and-done.md) | Test pyramid and the definition of done | Accepted, 2026-12-15 (owner) | proposal §4.1 (T1 to T6), §19; Appendix C 0024 |
| [0022](0022-nac-syntax-and-types.md) | `.nac` syntax and types | Accepted, 2026-12-15 (owner) | proposal §7.2, §7.4, §8, §21, §24.3; spike S3; Appendix C 0008 |
| [0023](0023-state-contract-and-actions.md) | The `state` contract and actions as `Task<void>` | Accepted, 2026-12-15 (owner) | proposal §7.1, §7.7, §9.1, §24.2, §28; Appendix C 0009 |
| [0024](0024-reactivity-and-memory.md) | Reactivity, models and memory layout | Accepted, 2026-12-15 (owner) | proposal §2.2, §9.3, §22; spike S3; Appendix C 0011 |
| [0025](0025-render-primitives.md) | Instanced render primitives, per-instance clip and analytic antialiasing | Accepted, 2026-12-15 (owner) | proposal §2.1, §11.1, §11.2, §12, §17.4; spike S1; Appendix C 0014 |
| [0026](0026-damage-and-partial-presentation.md) | Damage tracking and partial presentation | Accepted, 2026-12-15 (owner) | proposal §2.2, §11.3, §22, §28; spike S1; Appendix C 0015 |
| [0027](0027-icons-svg-to-atlas.md) | Icons: SVG to paths at build time, rasterized into the glyph atlas at device pixels | Accepted, 2026-12-15 (owner) | proposal §9.3, §11.1, §12, §17.4, §19.1, §23, §28; Appendix C 0019 |
| [0028](0028-components-behaviours-and-templates.md) | Components: framework behaviours and templates copied into the app | Accepted, 2026-12-15 (owner) | proposal §13, §19.1, §19.3, §21, §24.1, §24.2, §28 item 7; Appendix C 0020 |
| [0029](0029-plugins-by-flag.md) | Plugins selected by flag, registration generated, manifests merged | Accepted, 2026-12-15 (owner) | proposal §2.1, §17, §22, §23, §24.1, §24.3, §27; Appendix C 0021 |
| [0030](0030-sqlite-plugin.md) | The `sqlite` plugin: one writer, readers, and `watch` | Accepted, 2026-12-15 (owner) | proposal §7.1, §7.2, §7.5, §17.3 to §17.5, §19.1, §23, Appendix A; Appendix C 0022 |
| [0031](0031-recommended-solution-not-the-quick-route.md) | The recommended solution, never the quick route | Accepted, 2026-12-16 (owner) | owner decision; no proposal section |
| [0032](0032-apple-testing-without-a-mac.md) | Testing macOS and iOS without a Mac | Accepted, 2026-12-16 (owner request) | proposal §18, §22; follows ADR 0004 |
| [0033](0033-cpu-performance-gate.md) | CPU performance gate: instruction counts and relative wall clock | Proposed, 2026-12-16 | proposal §22; follows ADR 0031 |
| [0034](0034-parameter-structs-by-clang-tidy-plugin.md) | Parameter structs enforced by a clang-tidy plugin | Accepted, 2026-12-16 (owner) | RULES.md "Parameters and dependencies"; no proposal section |
| [0035](0035-color-type.md) | The `color` type | Proposed, 2026-12-16 | proposal §8; CSS Color 4; Slint |
| [0036](0036-variable-system-fonts.md) | Variable system fonts: named instance, axis values and their validation | Accepted, 2026-12-17 (auditor) | follows ADR 0004 and ADR 0010; spike-free, sources in the record |
| [0037](0037-shader-formats-and-dxc-source-build.md) | Shader formats per platform and DXC built from source | Accepted, 2026-12-16 (auditor) | no proposal section; DXC licences recorded in `licenses/` |
| [0038](0038-process-measurement-harness.md) | Process measurement harness: cold start, peak RSS and idle rows | Proposed, 2026-12-17 | proposal §22; follows ADR 0033 |
| [0039](0039-element-geometry.md) | Element geometry: x, y, inset and explicit properties | Proposed, 2026-12-17 | proposal §8, §10; QML Item; CSS Position 3 |
| [0040](0040-gpu-renderer-batching-and-tolerance.md) | GPU renderer: batching, equivalence tolerance and budget | Proposed, 2026-12-17 | proposal §11.1, §11.2, §22; ADR 0009, 0025, 0031 |
| [0042](0042-compiling-nac-at-build-time.md) | Compiling .nac at build time: the host CLI for cross builds | Proposed, 2026-12-17 | no proposal section; Qt `QT_HOST_PATH`, LLVM `LLVM_NATIVE_TOOL_DIR`, Mastering CMake; follows ADR 0031 |

## Appendix C of the proposal, mapped to the records

| Appendix C | Title in the proposal | Record in this folder | Note |
|---|---|---|---|
| 0001 | Licencia MIT | [0014](0014-mit-licence.md) | |
| 0002 | C++20 en el núcleo y ABI C pública con envoltorio C++ | [0015](0015-cpp20-core-and-c-abi.md) | Relates to [0002](0002-c-abi-naming.md). |
| 0003 | Reglamento, flags y gates | [0016](0016-rulebook-flags-and-gates.md) | Relates to [0001](0001-clang-tidy-baseline.md). |
| 0004 | Sin excepciones ni RTTI en el núcleo; `Result` + `ErrorDefinition` | [0017](0017-no-exceptions-and-result.md) | |
| 0005 | Convención de nombres (UPPER_SNAKE y salvaguardas de Windows) | [0018](0018-naming-convention.md) | |
| 0006 | `nacar::base`: tiempo, texto, dinero, IDs, formato, logs y validación | [0019](0019-base-standards.md) | Relates to 0005, 0006 and 0007. |
| 0007 | Zonas horarias y locale detrás de puertos (resultado de S8) | [0005](0005-time-zones-per-platform.md) and [0007](0007-locale-ports-per-platform.md) | Time zones are decided in 0005; locale is accepted in 0007 (owner, 2026-12-15). |
| 0008 | Sintaxis y tipos de `.nac` | [0022](0022-nac-syntax-and-types.md) | The repository's 0008 is the bytecode record, which Appendix C numbers 0010. |
| 0009 | Contrato `state` y acciones como `Task<void>` | [0023](0023-state-contract-and-actions.md) | |
| 0010 | Un solo camino de ejecución (bytecode en dev y en release) (resultado de S3) | [0008](0008-nac-bytecode-execution-path.md) | Numbering differs; the numbers are still to be reconciled (not decided on 2026-12-15). |
| 0011 | Reactividad y memoria | [0024](0024-reactivity-and-memory.md) | [0008](0008-nac-bytecode-execution-path.md) decides dirty propagation and the §9.3 memory budget; 0024 covers the rest. |
| 0012 | Layout con Yoga 3 | [0020](0020-flex-layout-yoga.md) | The module is on branch `layout-yoga`, not in `wave3`. |
| 0013 | Capa GPU propia o SDL_GPU (resultado de S1) | [0009](0009-gpu-backend.md) | Numbering differs. |
| 0014 | Primitivas instanciadas, clip en instancia y AA analítico | [0025](0025-render-primitives.md) | |
| 0015 | Damage tracking y presentación parcial | [0026](0026-damage-and-partial-presentation.md) | [0009](0009-gpu-backend.md) defers partial presentation to this record. |
| 0016 | Pila de texto y layout de párrafo propio (resultado de S2) | [0010](0010-paragraph-layout.md) | Numbering differs. |
| 0017 | IME por plataforma (resultado de S4) | [0013](0013-ime-per-platform.md) | Numbering differs. |
| 0018 | Árbol semántico y adaptadores de accesibilidad (resultado de S5) | [0011](0011-accessibility-semantic-tree.md) | Numbering differs. |
| 0019 | Iconos: SVG → atlas a píxeles de dispositivo | [0027](0027-icons-svg-to-atlas.md) | |
| 0020 | Componentes: behaviours + plantillas copiadas | [0028](0028-components-behaviours-and-templates.md) | §28 item 7 decides the approach. |
| 0021 | Plugins por flag, registro generado y manifiestos fusionados | [0029](0029-plugins-by-flag.md) | |
| 0022 | Plugin `sqlite`: escritor + lectores + `watch` | [0030](0030-sqlite-plugin.md) | |
| 0023 | Bucle de desarrollo y runtime dinámico (resultado de S6) | [0012](0012-development-loop.md) | Numbering differs. |
| 0024 | Pirámide de pruebas y definición de "terminado" | [0021](0021-test-pyramid-and-done.md) | |
| 0033 | CPU performance gate: instruction counts and relative wall clock (Proposed) | [0033](0033-cpu-performance-gate.md) | Numbering differs. Written after Appendix C. |
| 0038 | Process measurement harness: cold start, peak RSS and idle rows (Proposed) | [0038](0038-process-measurement-harness.md) | Measures the section 22 idle, cold start and RSS rows. Windows idle wakeups pending. |
