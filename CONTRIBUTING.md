# Contributing

## Build and test

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_PREFIX_PATH=/path/to/Qt
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure -L MARKDOWN
```

CI runs the same with Qt 6.8.3 on Windows x64 and Ubuntu 22.04. Run the
`MARKDOWN` test group before opening a pull request.

## Code style

- C++17, two-space indentation, Google C++ Style naming
- Header guards use `#define`, never `#pragma once`
- No `using namespace std`
- Avoid RTTI and C-style casts
- Keep public headers free of qlitehtml and QuickJS types
- Add a test for behavior changes that can run headlessly

## Third-party patches

Vendored dependencies live under `3rdparty/`. Do not silently edit them:
record the change in `3rdparty/patches/` and document the upstream version. A
dependency update needs a fresh build and a full test run.

## Licensing

The project's own code is MIT. Do not add files that cannot be distributed
under the repository's licenses.
