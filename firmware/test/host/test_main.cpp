#include "mini_test.h"

// 새니타이저가 잡으면 종료 코드 255 → mini_test가 "비정상 종료"로 표시(CHECK 실패 개수와 구별)
extern "C" const char* __asan_default_options() { return "exitcode=255"; }
extern "C" const char* __ubsan_default_options() { return "exitcode=255:print_stacktrace=1"; }

int main() { return mini::runAll(); }
