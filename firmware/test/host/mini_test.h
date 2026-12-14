// 아주 작은 시험 틀. TEST로 등록, CHECK로 검사, 실패하면 위치를 찍고 계속 진행.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

namespace mini {

struct Case {
  const char* name;
  void (*fn)();
};

inline std::vector<Case>& cases() {
  static std::vector<Case> v;
  return v;
}
inline int& failures() {
  static int f = 0;
  return f;
}

struct Reg {
  Reg(const char* n, void (*f)()) { cases().push_back({n, f}); }
};

// 시험마다 fork한 자식에서 돌린다. 한 시험이 메모리를 망치거나 죽어도 다음 시험은 깨끗한 상태로 시작하고,
// 죽은 시험은 그 이름으로 FAIL(신호 번호)로 보고된다. MINI_NO_FORK=1이면 한 프로세스에서 차례로(디버거용).
inline int runAll() {
  bool noFork = std::getenv("MINI_NO_FORK") != nullptr;
  int failedCases = 0;
  int failedChecks = 0;
  for (auto& c : cases()) {
    bool ok = true;
    std::string why;
    if (noFork) {
      int before = failures();
      c.fn();
      int n = failures() - before;
      ok = (n == 0);
      failedChecks += n;
    } else {
      std::fflush(stdout);
      pid_t pid = fork();
      if (pid == 0) {
        c.fn();
        std::fflush(stdout);
        _exit(failures() > 254 ? 254 : failures());
      }
      int st = 0;
      if (pid < 0 || waitpid(pid, &st, 0) != pid) {
        ok = false;
        why = " (fork/wait 실패)";
      } else if (WIFSIGNALED(st)) {
        ok = false;
        why = " (죽음: 신호 " + std::to_string(WTERMSIG(st)) + ")";
        ++failedChecks;
      } else if (WEXITSTATUS(st) == 255) {
        ok = false;
        ++failedChecks;
        why = " (비정상 종료: 새니타이저, 위 stderr 참고)";
      } else if (WEXITSTATUS(st) != 0) {
        ok = false;
        failedChecks += WEXITSTATUS(st);
      }
    }
    if (!ok) ++failedCases;
    std::printf("%s %s%s\n", ok ? "PASS" : "FAIL", c.name, why.c_str());
  }
  std::printf("%zu cases, %d failed, %d checks failed\n", cases().size(), failedCases, failedChecks);
  return failedCases ? 1 : 0;
}

}  // namespace mini

#define TEST(name)                                   \
  static void name();                                \
  static mini::Reg reg_##name(#name, &name);         \
  static void name()

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::printf("  %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
      ++mini::failures();                                                 \
    }                                                                     \
  } while (0)

#define CHECK_EQ(a, b)                                                                 \
  do {                                                                                 \
    auto va_ = (a);                                                                    \
    auto vb_ = (b);                                                                    \
    if (!(va_ == vb_)) {                                                               \
      std::printf("  %s:%d: CHECK_EQ(%s, %s) failed: %s vs %s\n", __FILE__, __LINE__, #a, #b, \
                  mini::str(va_).c_str(), mini::str(vb_).c_str());                     \
      ++mini::failures();                                                              \
    }                                                                                  \
  } while (0)

namespace mini {
inline std::string str(const std::string& s) { return "\"" + s + "\""; }
inline std::string str(const char* s) { return str(std::string(s)); }
inline std::string str(bool b) { return b ? "true" : "false"; }
template <typename T>
inline std::string str(const T& v) {
  return std::to_string(static_cast<long long>(v));
}
}  // namespace mini
