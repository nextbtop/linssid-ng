# Contributing to LinSSID-NG

Thank you for your interest in contributing to LinSSID-NG!

## Architecture & Dependencies

- **Language:** C++20 (`CMAKE_CXX_EXTENSIONS OFF`).
- **GUI Toolkit:** Pure Qt6 Widgets (`Core`, `Widgets`, `DBus`, `Svg`, and `Test` for tests only). Do not introduce KDE Frameworks, Qwt, or Boost dependencies.
- **System Libraries:** `libnl-3` and `libnl-genl-3` for `nl80211` interaction.
- **Warnings:** All code should compile cleanly with `-DLINSSID_NG_WARNINGS_AS_ERRORS=ON`.

## Code Style

- Format all C++ headers and source files with `clang-format` using the repository's `.clang-format` configuration.
- Follow `.editorconfig` indentation and newline conventions.
- Begin every new C++ source or header file with the SPDX license identifier:

  ```cpp
  // SPDX-License-Identifier: GPL-3.0-or-later
  ```

## Building & Testing

Before submitting changes, verify both the `debug` and `asan` presets pass:

```bash
cmake --preset debug -DLINSSID_NG_WARNINGS_AS_ERRORS=ON
cmake --build --preset debug
ctest --preset debug --output-on-failure

cmake --preset asan -DLINSSID_NG_WARNINGS_AS_ERRORS=ON
cmake --build --preset asan
ctest --preset asan --output-on-failure
```

## Licensing

By contributing to LinSSID-NG, you agree that your contributions are licensed under `GPL-3.0-or-later`.
