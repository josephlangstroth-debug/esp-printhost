// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"

#include "ph/cfg/path.h"

#include <string>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

void test_path_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/paths.jsonl");
    CHECK(cases.size() >= 300);
    int n[5] = {0, 0, 0, 0, 0};
    for (auto& c : cases) {
        const std::string op = c["op"];
        if (op == "normpath") {
            ++n[0];
            std::string in = c["in"];
            if (py_normpath(in) != c["expect"].get<std::string>()) { std::printf("normpath '%s'\n", in.c_str()); CHECK(false); }
            else CHECK(true);
        } else if (op == "dirname") {
            ++n[1];
            std::string in = c["in"];
            if (py_dirname(in) != c["expect"].get<std::string>()) { std::printf("dirname '%s'\n", in.c_str()); CHECK(false); }
            else CHECK(true);
        } else if (op == "split") {
            ++n[2];
            std::string in = c["in"], h, t;
            py_split(in, h, t);
            if (h != c["expect"][0].get<std::string>() || t != c["expect"][1].get<std::string>()) { std::printf("split '%s'\n", in.c_str()); CHECK(false); }
            else CHECK(true);
        } else if (op == "join") {
            ++n[3];
            std::string a = c["in"][0], b = c["in"][1];
            if (py_join(a, b) != c["expect"].get<std::string>()) { std::printf("join '%s' '%s'\n", a.c_str(), b.c_str()); CHECK(false); }
            else CHECK(true);
        } else if (op == "abspath") {
            ++n[4];
            std::string in = c["in"];
            if (py_abspath(in) != c["expect"].get<std::string>()) { std::printf("abspath '%s'\n", in.c_str()); CHECK(false); }
            else CHECK(true);
        } else {
            std::printf("unknown op %s\n", op.c_str());
            CHECK(false);
        }
    }
    for (int i = 0; i < 5; ++i) CHECK(n[i] >= 300);
}

}  // namespace cfgt
