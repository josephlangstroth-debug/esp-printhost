# nlohmann/json (vendored)

`json.hpp` is the single header of nlohmann/json **v3.12.0**, MIT licence (`LICENSE.MIT` is from the same tag),
fetched with `gh api -H "Accept: application/vnd.github.raw" "repos/nlohmann/json/contents/single_include/nlohmann/json.hpp?ref=v3.12.0"`.
Unmodified.

Used only by PC tools (`host/tools/ratos_diff.cpp`, as `nlohmann::ordered_json`, because macros iterate
dicts and key order must survive). It is not part of `ph_core`, not part of `ph_kjinja` and not in the
ESP-IDF build. The CMake target adds `host/third_party` as a SYSTEM include directory so the header
cannot trip first-party `-Werror`.
