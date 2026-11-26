# kjinja on the ESP32-S3: size measurement

Measured 2026-11-26 on the jogelab cluster (ESP-IDF v5.4.1, xtensa-esp-elf gcc 14.2.0, SKIPPER tier),
with the engine as vendored at a03f558 (before the Python-semantics gap fixes, which will add to it).

| Build | App image | Of the 3 MB app slot |
|---|---|---|
| `fw-build-cluster` (no engine, exceptions and RTTI off) | 1,804,176 bytes | 57.4% |
| `exp-kjinja-esp-size` (engine linked, exceptions and RTTI on) | 2,279,696 bytes | 72.5% |

Difference: 475,520 bytes. The engine's own objects are about 205 KB of flash (value 103 KB,
runtime 48 KB, parser 34 KB, lexer 8 KB, kjinja 8 KB, string 4 KB) and about 430 bytes of static RAM.
The remaining ~270 KB is what `CONFIG_COMPILER_CXX_EXCEPTIONS=y` and `CONFIG_COMPILER_CXX_RTTI=y`
cost across the whole firmware (unwind tables, type info, more of libstdc++).

Free in the current 3 MB slot with the engine in: 866 KB. The chip has 16 MB of flash and the
partition table only uses 8 MB, so slots can grow.

Not measured: heap used while rendering, and render time. The experiment branch has a boot-time
self-test (`firmware/esp32s3/main/kj_selftest.cpp`) that logs both; it needs the board flashed.

How it was built: branch `exp-kjinja-esp-size` (commit 8885890, not for merging) adds the six engine
sources to the host component's ESP-IDF branch with `-w`, the two config options to
`tiers/skipper.defaults`, and the self-test; then `host/tools/jogelab-fw-build.sh --name kjsize`.
The engine compiled for Xtensa without source changes.
