#!/bin/sh
# 0x90 함정 방지: 펌웨어 소스 어디에도 USBHIDKeyboard의 press/pressRaw/write/print 계열을 쓰지 않는다.
# press(0x90)은 k >= 0x88이면 k - 0x88로 바뀌어 0x08('e')이 나감(3.3.12 USBHIDKeyboard.cpp).
# 사용법: sh check_forbidden.sh <firmware 디렉터리>
set -u
FW=${1:-../..}
PATTERN='(^|[^A-Za-z0-9_])(press|pressRaw|releaseRaw)[[:space:]]*\(|Keyboard[[:space:]]*\.[[:space:]]*(write|print|println|printf|release|releaseAll|sendReport)[[:space:]]*\(|#[[:space:]]*include[[:space:]]*[<"]USBHIDKeyboard\.h[>"]'

# 정규식이 실제로 잡는지 먼저 확인
for sample in 'Keyboard.press(0x90);' 'kb.pressRaw(k);' 'Keyboard.write(c);' 'Keyboard . print("x");' '#include "USBHIDKeyboard.h"'; do
  if ! printf '%s\n' "$sample" | grep -Eq "$PATTERN"; then
    echo "check_forbidden: pattern self-test failed for: $sample"
    exit 2
  fi
done
for sample in 'pushStroke(mod, usage);' 'hid_.send(r);' 'expressive(1);'; do
  if printf '%s\n' "$sample" | grep -Eq "$PATTERN"; then
    echo "check_forbidden: pattern false positive for: $sample"
    exit 2
  fi
done

HITS=$(grep -rEn "$PATTERN" "$FW/src" "$FW/lib" "$FW/include" 2>/dev/null)
if [ -n "$HITS" ]; then
  echo "check_forbidden: FAIL (금지 호출 발견)"
  echo "$HITS"
  exit 1
fi
echo "check_forbidden: OK (src, lib, include에 press/pressRaw/write/print 없음)"
