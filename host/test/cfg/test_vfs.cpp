// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"

#include "ph/cfg/dir_backend.h"
#include "ph/cfg/vfs.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <csignal>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

namespace cfgt {

using namespace ph::cfg;

namespace {
bool has(const std::vector<std::string>& v, const std::string& s) { return std::count(v.begin(), v.end(), s) > 0; }
}  // namespace

void test_vfs_dotdot_leaves_only_existing_directories() {
    MemBackend m;
    m.put("/sub/a.cfg", "a");
    m.put("/x.cfg", "x");
    Vfs v;
    v.mount("/v", &m);
    CHECK(v.stat("/v/sub/../x.cfg") == NodeKind::File);
    CHECK(v.stat("/v/nodir/../x.cfg") == NodeKind::None);
    CHECK(v.stat("/v/x.cfg/../x.cfg") == NodeKind::None);
    CHECK(v.stat("/v/sub/../../v/x.cfg") == NodeKind::File);
    CHECK(v.stat("/../../v/x.cfg") == NodeKind::File);
    CHECK(v.stat("/v/./sub//a.cfg") == NodeKind::File);
    CHECK(v.stat("v/x.cfg") == NodeKind::None);  // relative paths are not resolved here
    std::string out;
    CHECK(v.read("/v/nodir/../x.cfg", out, 100) == kFsNotFound);
    CHECK(v.read("/v/sub/../x.cfg", out, 100) == kFsOk && out == "x");
}

void test_vfs_dot_after_a_file_is_not_a_path() {  // found by the glob fuzz: "file/." is ENOTDIR in POSIX, Python's glob does not match it
    MemBackend m;
    m.put("/d/a.cfg", "a");
    Vfs v;
    v.mount("/v", &m);
    CHECK(v.stat("/v/d/.") == NodeKind::Dir);
    CHECK(v.stat("/v/d/./a.cfg") == NodeKind::File);
    CHECK(v.stat("/v/d/a.cfg/.") == NodeKind::None);
    CHECK(v.stat("/v/d/a.cfg/./.") == NodeKind::None);
    CHECK(v.stat("/v/nodir/.") == NodeKind::None);
    std::string out;
    CHECK(v.read("/v/d/a.cfg/.", out, 100) == kFsNotFound);
    std::vector<std::string> names;
    CHECK(!v.list("/v/d/a.cfg/.", names));
}

void test_vfs_longest_prefix_wins_and_mount_points_are_dirs() {
    MemBackend a, b;
    a.put("/RatOS/a.cfg", "from-a");
    a.put("/other.cfg", "other");
    b.put("/a.cfg", "from-b");
    Vfs v;
    v.mount("/v", &a);
    v.mount("/v/RatOS", &b);
    std::string out;
    CHECK(v.read("/v/RatOS/a.cfg", out, 100) == kFsOk && out == "from-b");
    CHECK(v.read("/v/other.cfg", out, 100) == kFsOk && out == "other");
    CHECK(v.stat("/") == NodeKind::Dir);
    CHECK(v.stat("/v") == NodeKind::Dir);
    CHECK(v.stat("/v/RatOS") == NodeKind::Dir);
    CHECK(v.stat("/w") == NodeKind::None);
    CHECK(v.read("/", out, 100) == kFsIsDir);
    CHECK(v.read("/v/RatOS", out, 100) == kFsIsDir);
    CHECK(v.write_replace("/v/RatOS", "z") == kFsIsDir);
}

void test_vfs_list_merges_child_mount_points() {
    MemBackend a, b;
    a.put("/RatOS/old.cfg", "x");
    a.put("/main.cfg", "m");
    b.put("/a.cfg", "b");
    Vfs v;
    v.mount("/v", &a);
    v.mount("/v/RatOS", &b);
    std::vector<std::string> names;
    CHECK(v.list("/v", names));
    CHECK(std::count(names.begin(), names.end(), std::string("RatOS")) == 1);
    CHECK(has(names, "main.cfg"));
    CHECK(names.size() == 2);
    CHECK(v.list("/", names));
    CHECK(names.size() == 1 && names[0] == "v");
    CHECK(v.list("/v/RatOS", names));
    CHECK(names.size() == 1 && names[0] == "a.cfg");
    CHECK(!v.list("/v/main.cfg", names));
    CHECK(!v.list("/nowhere", names));
}

void test_vfs_read_too_big_is_never_partial() {
    MemBackend m;
    m.put("/f", "12345");
    Vfs v;
    v.mount("/v", &m);
    std::string out = "junk";
    CHECK(v.read("/v/f", out, 4) == kFsTooBig);
    CHECK(out.empty());
    CHECK(v.read("/v/f", out, 5) == kFsOk && out == "12345");
    out = "junk";
    CHECK(m.read("/f", out, 4) == kFsTooBig);
    CHECK(out.empty());
}

void test_vfs_read_directory_is_kFsIsDir() {
    MemBackend m;
    m.put("/d/f", "1");
    Vfs v;
    v.mount("/v", &m);
    std::string out = "junk";
    CHECK(v.read("/v/d", out, 100) == kFsIsDir);
    CHECK(out.empty());
    CHECK(m.read("/d", out, 100) == kFsIsDir);
    CHECK(v.read("/v/missing", out, 100) == kFsNotFound);
}

void test_memback_sink_operations() {
    MemBackend m;
    m.mkdir("/d");
    std::string out;
    CHECK(m.write_replace("/d/a", "one") == kFsOk);
    CHECK(m.read("/d/a", out, 100) == kFsOk && out == "one");
    CHECK(m.write_replace("/d/a", "two") == kFsOk);
    CHECK(m.read("/d/a", out, 100) == kFsOk && out == "two");
    CHECK(m.write_replace("/nodir/a", "x") == kFsNotFound);
    CHECK(m.write_replace("/d", "x") == kFsIsDir);
    CHECK(m.copy("/d/a", "/d/b") == kFsOk);
    CHECK(m.read("/d/b", out, 100) == kFsOk && out == "two");
    CHECK(m.copy("/d/missing", "/d/c") == kFsNotFound);
    m.put("/d/c", "three");
    CHECK(m.rename("/d/c", "/d/a") == kFsOk);  // replaces
    CHECK(m.read("/d/a", out, 100) == kFsOk && out == "three");
    CHECK(m.stat("/d/c") == NodeKind::None);
    CHECK(m.rename("/d/c", "/d/z") == kFsNotFound);
    CHECK(m.remove("/d/a") == kFsOk);
    CHECK(m.stat("/d/a") == NodeKind::None);
    CHECK(m.remove("/d/a") == kFsNotFound);
    CHECK(m.remove("/d") == kFsIsDir);
    // through the mount table: a sink is needed, and a copy across two mounts is refused
    MemBackend m2;
    m2.mkdir("/");
    Vfs v;
    v.mount("/a", &m, &m);
    v.mount("/b", &m2, &m2);
    v.mount("/ro", &m2);
    CHECK(v.write_replace("/a/d/n", "n") == kFsOk);
    CHECK(v.copy("/a/d/n", "/a/d/n2") == kFsOk);
    CHECK(v.copy("/a/d/n", "/b/n") == kFsIo);
    CHECK(v.rename("/a/d/n", "/b/n") == kFsIo);
    CHECK(v.write_replace("/ro/x", "x") == kFsIo);
    CHECK(v.remove("/a/d/n2") == kFsOk);
}

namespace {
void wr(const std::string& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}
}  // namespace

void test_dir_backend_matches_mem_backend() {
    const char* tmpd = std::getenv("TMPDIR");
    std::string tmpl = std::string(tmpd && *tmpd ? tmpd : "/tmp") + "/cfgt_dir_XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (!mkdtemp(buf.data())) {
        std::printf("mkdtemp failed\n");
        CHECK(false);
        return;
    }
    std::string root(buf.data());
    ::mkdir((root + "/sub").c_str(), 0755);
    ::mkdir((root + "/sub/deep").c_str(), 0755);
    ::mkdir((root + "/empty").c_str(), 0755);
    wr(root + "/a.cfg", "alpha\n");
    wr(root + "/sub/b.cfg", "beta");
    wr(root + "/sub/deep/c.cfg", "");
    MemBackend m;
    m.put("/a.cfg", "alpha\n");
    m.put("/sub/b.cfg", "beta");
    m.put("/sub/deep/c.cfg", "");
    m.mkdir("/empty");
    DirBackend d(root);
    const char* paths[] = {"/", "/a.cfg", "/sub", "/sub/b.cfg", "/sub/deep", "/sub/deep/c.cfg", "/empty", "/missing", "/sub/missing",
                           "/a.cfg/x", "/sub//b.cfg", "/sub/../a.cfg"};
    for (const char* p : paths) {
        CHECK(d.stat(p) == m.stat(p));
        std::vector<std::string> ln, lm;
        bool bd = d.list(p, ln), bm = m.list(p, lm);
        CHECK(bd == bm);
        std::sort(ln.begin(), ln.end());
        std::sort(lm.begin(), lm.end());
        CHECK(ln == lm);
        std::string od, om;
        int rd = d.read(p, od, 100), rm = m.read(p, om, 100);
        CHECK(rd == rm);
        CHECK(od == om);
    }
    std::string out;
    CHECK(d.read("/a.cfg", out, 5) == kFsTooBig && out.empty());
    CHECK(d.write_replace("/sub/new.cfg", "n1") == kFsOk);
    CHECK(d.read("/sub/new.cfg", out, 100) == kFsOk && out == "n1");
    CHECK(d.stat("/sub/new.cfg.tmp") == NodeKind::None);
    CHECK(d.write_replace("/sub", "x") == kFsIsDir);
    CHECK(d.write_replace("/nodir/x", "x") == kFsNotFound);
    CHECK(d.copy("/sub/new.cfg", "/sub/copy.cfg") == kFsOk);
    CHECK(d.copy("/sub/zzz", "/sub/copy2.cfg") == kFsNotFound);
    CHECK(d.rename("/sub/copy.cfg", "/sub/new.cfg") == kFsOk);
    CHECK(d.stat("/sub/copy.cfg") == NodeKind::None);
    CHECK(d.remove("/sub/new.cfg") == kFsOk);
    CHECK(d.remove("/sub/new.cfg") == kFsNotFound);
    CHECK(d.remove("/sub") == kFsIsDir);
    // clean up
    for (const char* f : {"/a.cfg", "/sub/b.cfg", "/sub/deep/c.cfg"}) ::unlink((root + f).c_str());
    for (const char* dd : {"/sub/deep", "/sub", "/empty"}) ::rmdir((root + dd).c_str());
    ::rmdir(root.c_str());
}

void test_dir_backend_special_files_trailing_slash_root_and_io_errors() {
    const char* tmpd = std::getenv("TMPDIR");
    std::string tmpl = std::string(tmpd && *tmpd ? tmpd : "/tmp") + "/cfgt_dirx_XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (!mkdtemp(buf.data())) {
        std::printf("mkdtemp failed\n");
        CHECK(false);
        return;
    }
    const std::string root(buf.data());
    wr(root + "/a.cfg", "alpha\n");
    // a root written with trailing slashes is the same root
    DirBackend slashed(root + "///");
    std::string out;
    CHECK(slashed.read("/a.cfg", out, 100) == kFsOk && out == "alpha\n");
    DirBackend d(root);
    // a node that is neither a regular file nor a directory is not a path (a FIFO here)
    CHECK(::mkfifo((root + "/pipe").c_str(), 0600) == 0);
    CHECK(d.stat("/pipe") == NodeKind::None);
    CHECK(d.read("/pipe", out, 100) == kFsNotFound);
    // the error codes of every operation on a missing or wrong node
    CHECK(d.read("/missing", out, 100) == kFsNotFound);
    CHECK(d.read("/", out, 100) == kFsIsDir);
    CHECK(d.read("/a.cfg", out, 3) == kFsTooBig && out.empty());
    CHECK(d.write_replace("/nodir/x.cfg", "x") == kFsNotFound);
    CHECK(d.write_replace("/", "x") == kFsIsDir);
    CHECK(d.copy("/missing", "/b.cfg") == kFsNotFound);
    CHECK(d.rename("/missing", "/b.cfg") == kFsNotFound);
    CHECK(d.remove("/missing") == kFsNotFound);
    std::vector<std::string> names;
    CHECK(!d.list("/a.cfg", names) && names.empty());
    // a file whose st_size is 0 and whose content is larger than the limit (a /proc file): too big, never partial
    DirBackend proc("/proc");
    if (proc.stat("/self/status") == NodeKind::File) {
        CHECK(proc.read("/self/status", out, 8) == kFsTooBig && out.empty());
        CHECK(proc.read("/self/mem", out, 100) == kFsIo && out.empty());  // read(2) fails with EIO at offset 0
    }
    // a write that fails half way (the file size limit of the process) is kFsIo, leaves no .tmp file and keeps the old file
    struct rlimit old;
    if (::getrlimit(RLIMIT_FSIZE, &old) == 0) {
        void (*prev)(int) = std::signal(SIGXFSZ, SIG_IGN);
        struct rlimit small = old;
        small.rlim_cur = 1024;
        if (::setrlimit(RLIMIT_FSIZE, &small) == 0) {
            const int rc = d.write_replace("/a.cfg", std::string(8192, 'x'));
            ::setrlimit(RLIMIT_FSIZE, &old);
            CHECK(rc == kFsIo);
            CHECK(d.stat("/a.cfg.tmp") == NodeKind::None);
            CHECK(d.read("/a.cfg", out, 100) == kFsOk && out == "alpha\n");
        }
        std::signal(SIGXFSZ, prev);
    }
}

}  // namespace cfgt
