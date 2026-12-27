# Build and test troubleshooting

## Offline GoogleTest build

The test target uses GoogleTest 1.14.0. If CMake cannot fetch the archive, unpack a verified copy and pass the **source tree** containing its top-level `CMakeLists.txt`.

```bash
scripts/build_and_test.sh build -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST="$HOME/googletest-1.14.0"
```

For the library, CLI, server and benchmark alone, configure with `-DKV_BUILD_TESTS=OFF` in a separate build directory. This skips test compilation and discovery.

## ThreadSanitizer and address space layout

`scripts/run_tsan.sh` builds in Debug mode and runs CTest via `setarch -R` when permitted to avoid conflicting address mappings on some Linux kernels. This affects only the child process. Containers may refuse the personality change. In that case the script runs with the default address layout. The equivalent test command after the build is

```bash
KV_FUZZ_OPS=3000 ctest --test-dir build-tsan --output-on-failure
```

A fatal mapping error before test discovery means the runtime could not start. Record this separately from a reported data race. Use a compatible host or VM for the sanitizer run.
