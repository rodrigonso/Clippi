#include <stdio.h>

#include "base/arena.h"
#include "base/file_io.h"
#include "base/process_file_lock.h"
#include "base/str.h"
#include "base/thread.h"
#include "check.h"
#include "tools/fs.h"
#include "tools/glob.h"
#include "tools/truncate.h"

#if defined(_WIN32)
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static void TestGlob() {
  struct GlobCase {
    StrView Pattern;
    StrView Path;
    bool CaseInsensitive;
    bool Expected;
  };
  GlobCase cases[] = {
      {SVL("*.ts"), SVL("a.ts"), false, true},
      {SVL("*.ts"), SVL("src/a.ts"), false, false},
      {SVL("**/*.ts"), SVL("src/a.ts"), false, true},
      {SVL("**/*.ts"), SVL("a.ts"), false, true},
      {SVL("a/**/b"), SVL("a/b"), false, true},
      {SVL("a/**/b"), SVL("a/x/y/b"), false, true},
      {SVL("a/**/b"), SVL("a/xb"), false, false},
      {SVL("src/**"), SVL("src/a/b.ts"), false, true},
      {SVL("a?c"), SVL("abc"), false, true},
      {SVL("a?c"), SVL("a/c"), false, false},
      {SVL("[abc]x"), SVL("bx"), false, true},
      {SVL("[abc]x"), SVL("zx"), false, false},
      {SVL("[!a-c]?.[ch]"), SVL("z1.c"), false, true},
      {SVL("[!a-c]?.[ch]"), SVL("b1.h"), false, false},
      {SVL("\\!name"), SVL("!name"), false, true},
      {SVL("\\#name"), SVL("#name"), false, true},
      {SVL("literal\\*"), SVL("literal*"), false, true},
      {SVL("[\\]]"), SVL("]"), false, true},
      {SVL("{a\\,b,c}"), SVL("a,b"), false, true},
      {SVL("{a,b}.ts"), SVL("b.ts"), false, true},
      {SVL("{**/*.h,*.cpp}"), SVL("search_regex.h"), false, true},
      {SVL("{**/*.h,*.cpp}"), SVL("src/search_regex.h"), false, true},
      {SVL("src/{**/*.h,*.cpp}"), SVL("src/search_regex.h"), false, true},
      {SVL("a{**/b,c}"), SVL("ab"), false, false},
      {SVL("{,a}**/b"), SVL("b"), false, true},
      {SVL("{[s,t]earch_regex.h,glob.h}"), SVL("search_regex.h"), false, true},
      {SVL("{[s,t]earch_regex.h,glob.h}"), SVL(",earch_regex.h"), false, true},
      {SVL("{[s,t]earch_regex.h,glob.h}"), SVL("glob.h"), false, true},
      {SVL("{[s}]earch_regex.h,glob.h}"), SVL("}earch_regex.h"), false, true},
      {SVL("{[s}]earch_regex.h,glob.h}"), SVL("glob.h"), false, true},
      {SVL("**"), SVL("anything/here"), false, true},
      {SVL("*.TS"), SVL("a.ts"), true, true},
  };
  bool matched = true;
  for (u32 i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    bool result =
        Glob_Match(cases[i].Pattern, cases[i].Path, cases[i].CaseInsensitive);
    matched = (result == cases[i].Expected) && matched;
  }
  CHECK(matched);
  char pattern[162] = {};
  char path[81] = {};
  for (u32 i = 0; i < 80; i++) {
    pattern[2 * i] = '*';
    pattern[2 * i + 1] = 'a';
    path[i] = 'a';
  }
  pattern[160] = 'b';
  CHECK(!Glob_MatchChecked(SV(pattern), SV(path), false, &matched));
}

static void TestTruncate(Arena* a) {
  TruncResult h = Trunc_Head(a, SVL("a\nb\nc\nd\ne"), 3, 1000);
  CHECK_ALL(h.Truncated, !h.ByBytes, h.TotalLines == 5, h.OutputLines == 3);

  TruncResult none = Trunc_Head(a, SVL("a\nb"), 100, 1000);
  CHECK(!none.Truncated);

  TruncResult t = Trunc_Tail(a, SVL("a\nb\nc\nd\ne"), 2, 1000);
  CHECK_ALL(t.Truncated, t.OutputLines == 2, StrView_Contains(t.Content, "e"),
            !StrView_Contains(t.Content, "a"));

  StrView wide = SVL("\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD");
  TruncResult head = Trunc_Head(a, wide, 100, 4);
  CHECK_ALL(head.Truncated, head.ByBytes, head.Content.Length == 3,
            (u8)head.Content.Data[0] == 0xE4);

  TruncResult tail = Trunc_Tail(a, wide, 100, 4);
  CHECK_ALL(tail.Truncated, tail.ByBytes, tail.Content.Length == 3,
            (u8)tail.Content.Data[0] == 0xE4);
}

static void TestFsPaths(Arena* a) {
  CHECK_ALL(StrView_EqCStr(Fs_Parent(SVL("a/b/c.txt")), "a/b"),
            StrView_EqCStr(Fs_Base(SVL("a/b/c.txt")), "c.txt"),
            StrView_EqCStr(Fs_Ext(SVL("a/b/c.txt")), ".txt"),
            StrView_EqCStr(Fs_Ext(SVL("noext")), ""),
            StrView_EqCStr(Fs_ToPosix(a, SVL("a\\b\\c")), "a/b/c"),
            StrView_EqCStr(Fs_ToPosix(a, Fs_Join(a, SVL("a/b"), SVL("c.txt"))),
                           "a/b/c.txt"),
            StrView_EqCStr(Fs_Relativize(a, SVL("src"), SVL("src/x/y.ts")),
                           "x/y.ts"));
  CHECK_ALL(StrView_EqCStr(Fs_Join(a, SVL("src"), SVL("/absolute")), "/absolute"),
            StrView_EqCStr(Fs_Join(a, SVL("src/"), SVL("/absolute")), "/absolute"),
            StrView_EqCStr(Fs_Join(a, SVL("src/"), SVL("child")), "src/child"),
            StrView_EqCStr(Fs_Join(a, SVL("src"), StrView{}), "src"),
            StrView_EqCStr(Fs_Join(a, StrView{}, SVL("child")), "child"),
            StrView_EqCStr(Fs_Relativize(a, SVL("src/"), SVL("src")), "."),
            StrView_EqCStr(Fs_Relativize(a, SVL("src"), SVL("src-other/x")),
                           "src-other/x"));
#if defined(_WIN32)
  CHECK(StrView_EqCStr(Fs_Relativize(a, SVL("SRC\\"), SVL("src\\x")), "x"));
  CHECK(StrView_EqCStr(Fs_Parent(SVL("C:\\child")), "C:\\"));
#else
  CHECK(StrView_EqCStr(Fs_Relativize(a, SVL("SRC/"), SVL("src/x")), "src/x"));
  CHECK(StrView_EqCStr(Fs_Parent(SVL("/child")), "/"));
#endif
}

static int Infra_RemoveDir(const char* path) {
#if defined(_WIN32)
  return _rmdir(path);
#else
  return rmdir(path);
#endif
}

static void Infra_Write(Arena* a, StrView root, StrView rel, StrView text = SVL("text\n")) {
  StrView path = Fs_Join(a, root, rel);
  CHECK(Fs_MkdirP(a, Fs_Parent(path)));
  CHECK(File_WriteAll(a, path, text) == FileIoResult::Success);
}

static void Infra_RemoveTree(Arena* a, StrView root) {
  bool ok = false;
  Array<FsEntry> entries = Fs_ListDir(a, root, &ok);
  CHECK(ok);
  for (u32 i = 0; i < entries.Count; i++) {
    const FsEntry& entry = entries.Data[i];
    StrView path = Fs_Join(a, root, entry.Name);
    if (entry.IsDir && !entry.IsSymlink) Infra_RemoveTree(a, path);
    else if (entry.IsDir) CHECK(Infra_RemoveDir(StrView_DupCStr(a, path)) == 0);
    else CHECK(remove(StrView_DupCStr(a, path)) == 0);
  }
  CHECK(Infra_RemoveDir(StrView_DupCStr(a, root)) == 0);
}

static void TestIgnoreRules(Arena* a, StrView root) {
  Infra_Write(a, root, SVL(".gitignore"), SVL(
      "# comment\n*.log\n!keep.log\nagain.log\n!again.log\nagain.log\n"
      "root/only.txt\n/anchored.txt\ncache/\n!cache/keep.txt\n"
      "file?.[ch]\n**/generated?.[ch]\nfoo/**/bar\n\\#hash\n\\!bang\n"
      " leading\ntrailing   \nescaped\\ \n"));
  Array<FsIgnorePattern> rules = Array_Make<FsIgnorePattern>(a);
  Fs_LoadIgnoreFile(a, &rules, root, StrView{}, SVL(".gitignore"));
  struct IgnoreCase {
    StrView Path;
    bool Directory;
    bool Ignored;
  };
  IgnoreCase cases[] = {
      {SVL("error.log"), false, true},
      {SVL("a/error.log"), false, true},
      {SVL("a/keep.log"), false, false},
      {SVL("again.log"), false, true},
      {SVL("root/only.txt"), false, true},
      {SVL("other/root/only.txt"), false, false},
      {SVL("anchored.txt"), false, true},
      {SVL("other/anchored.txt"), false, false},
      {SVL("cache"), true, true},
      {SVL("cache"), false, false},
      {SVL("cache/keep.txt"), false, true},
      {SVL("other/cache/keep.txt"), false, true},
      {SVL("other/file1.c"), false, true},
      {SVL("other/file12.c"), false, false},
      {SVL("generated1.h"), false, true},
      {SVL("a/b/generated2.c"), false, true},
      {SVL("foo/bar"), false, true},
      {SVL("foo/a/b/bar"), false, true},
      {SVL("other/foo/bar"), false, false},
      {SVL("#hash"), false, true},
      {SVL("!bang"), false, true},
      {SVL(" leading"), false, true},
      {SVL("leading"), false, false},
      {SVL("trailing"), false, true},
      {SVL("escaped "), false, true},
  };
  for (const IgnoreCase& test : cases)
    CHECK(Fs_IsIgnored(&rules, test.Path, test.Directory) == test.Ignored);

  Infra_Write(a, root, SVL("sub/.gitignore"),
              SVL("/local.txt\npath/item?.[ch]\n*.tmp\n!keep.tmp\n"));
  Fs_LoadIgnoreFile(a, &rules, Fs_Join(a, root, SVL("sub")), SVL("sub"), SVL(".gitignore"));
  CHECK_ALL(Fs_IsIgnored(&rules, SVL("sub/local.txt"), false),
            !Fs_IsIgnored(&rules, SVL("sub/deep/local.txt"), false),
            !Fs_IsIgnored(&rules, SVL("sibling/local.txt"), false),
            Fs_IsIgnored(&rules, SVL("sub/path/item1.c"), false),
            !Fs_IsIgnored(&rules, SVL("sub/deep/path/item1.c"), false),
            Fs_IsIgnored(&rules, SVL("sub/deep/a.tmp"), false),
            !Fs_IsIgnored(&rules, SVL("sub/deep/keep.tmp"), false));
}

static void TestIgnoreFiles(Arena* a) {
  StrBuf root = StrBuf_Make(a);
  StrBuf_AppendCStr(&root, "out/clippi-infra-ignore-");
  StrBuf_AppendU64(&root, MonotonicMillis());
  TestIgnoreRules(a, StrBuf_View(&root));
  Infra_RemoveTree(a, StrBuf_View(&root));
}

static void TestProcessFileLockProbe(Arena* a) {
  StrView path = SVL("clippi_lock_probe.tmp");
  remove("clippi_lock_probe.tmp");
  CHECK_ALL(!ProcessFileLock_IsHeld(a, path), !Fs_Exists(path));

  ProcessFileLock lock = {};
  CHECK(ProcessFileLock_TryAcquire(a, path, &lock) ==
        ProcessFileLockStatus::Acquired);
  CHECK(Fs_Exists(path));
  CHECK(ProcessFileLock_IsHeld(a, path));
  ProcessFileLock second = {};
  CHECK(ProcessFileLock_TryAcquire(a, path, &second) ==
        ProcessFileLockStatus::Busy);
  ProcessFileLock_Release(&lock, path);
  CHECK_ALL(!Fs_Exists(path), !ProcessFileLock_IsHeld(a, path),
            !Fs_Exists(path));
}

void TestInfra() {
  Arena a = ArenaCreate();
  TestGlob();
  TestTruncate(&a);
  TestFsPaths(&a);
  TestIgnoreFiles(&a);
  TestProcessFileLockProbe(&a);
  ArenaRelease(&a);
}
