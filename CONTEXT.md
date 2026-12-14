# nacar glossary

- **nacar**: an MIT-licensed declarative UI framework written in C++20. Its
  public boundary is a C ABI with a C++ header-only wrapper.
- **`.nac`**: the nacar component language. A `.nac` file declares a component's
  layout, state and bindings. It is compiled to C++.
- **State contract**: the typed description of an app's `state` that the
  framework and the `.nac` files share. Both sides generate the same names.
- **Base**: `nacar::base`, the shared foundation with errors (`Result`,
  `ErrorDefinition`), time (`Instant`, `CivilDate`, `Duration`, `Clock`) and
  test doubles. Every other module depends on it.
- **Plugin**: an optional feature selected by a build flag. It implements a port
  (an interface) with one implementation per platform.
- **Gate**: an automated check that must pass before a change merges, such as
  build with warnings as errors, clang-tidy, clang-format or sanitizers.
- **Preset**: a named CMake configuration in `CMakePresets.json`, such as
  `debug`, `asan` or `release`.
