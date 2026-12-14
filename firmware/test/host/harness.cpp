// R7 교차 시험용 harness. 진짜 Session + Player를 FakeClock/FakeHid로 돌린다.
// 규약은 HARNESS.md. stdin 한 줄 = 명령 하나, stdout은 명령마다 flush.
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#include "fakes.h"

using namespace bridge;
using namespace bridge::test;

namespace {

bool parseHexStrict(const std::string& s, std::vector<uint8_t>* out) {
  if (s.size() % 2 != 0) return false;
  for (char c : s) {
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!ok) return false;
  }
  *out = fromHex(s);
  return true;
}

bool parseUint(const std::string& s, unsigned long* v) {
  if (s.empty()) return false;
  char* end = nullptr;
  *v = std::strtoul(s.c_str(), &end, 10);
  return end && *end == '\0';
}

}  // namespace

int main() {
  std::ios::sync_with_stdio(false);
  static Rig rig;  // 링 8 KB가 있으니 static
  bool connected = true;

  rig.sink.onEmit = [](const uint8_t* d, size_t n) { std::printf("E %s\n", toHex(d, n).c_str()); };
  rig.hid.onSent = [](const KeyReport& r) { std::printf("H %s\n", reportHex(r).c_str()); };

  std::string line;
  while (std::getline(std::cin, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty()) continue;
    char cmd = line[0];
    std::string arg = line.size() > 2 ? line.substr(2) : std::string();

    switch (cmd) {
      case 'W': {
        std::vector<uint8_t> f;
        if (!parseHexStrict(arg, &f)) {
          std::fprintf(stderr, "harness: bad hex: %s\n", line.c_str());
          break;
        }
        if (!connected) {  // 끊긴 뒤 첫 쓰기 = 다시 연결되고 인증됨
          rig.reconnect();
          connected = true;
        }
        uint8_t code = rig.write(f, true);
        if (code) std::printf("R %02x\n", code);
        break;
      }
      case 'T': {
        unsigned long ms = 0;
        if (!parseUint(arg, &ms)) {
          std::fprintf(stderr, "harness: bad ms: %s\n", line.c_str());
          break;
        }
        rig.advance(static_cast<uint32_t>(ms));
        break;
      }
      case 'X':
        if (connected) {
          rig.disconnect();
          connected = false;
        }
        break;
      case 'Q':
        std::fflush(stdout);
        return 0;
      case 'S':  // 동기화: 앞 명령 출력이 모두 끝났다는 표시. 인자를 그대로 돌려줌
        std::printf("S %s\n", arg.c_str());
        break;
      // ---- 확장(선택) ----
      case 'U': {  // U 0 = USB 뽑힘, U 1 = 연결
        rig.hid.mounted = (arg == "1");
        rig.session.onUsbChanged();
        break;
      }
      case 'L': {  // L 02 = CapsLock 켜짐, L ff = 모름
        std::vector<uint8_t> v;
        if (parseHexStrict(arg, &v) && v.size() == 1) rig.hid.ledByte = v[0];
        else std::fprintf(stderr, "harness: bad led: %s\n", line.c_str());
        break;
      }
      case 'F': {  // F 4 = 다음 HID 전송 4번 실패
        unsigned long n = 0;
        if (parseUint(arg, &n)) rig.hid.failNext = static_cast<int>(n);
        else std::fprintf(stderr, "harness: bad count: %s\n", line.c_str());
        break;
      }
      default:
        std::fprintf(stderr, "harness: unknown command: %s\n", line.c_str());
        break;
    }
    std::fflush(stdout);
  }
  return 0;
}
