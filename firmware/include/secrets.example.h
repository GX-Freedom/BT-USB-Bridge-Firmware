// 이 파일을 같은 폴더에 secrets.h로 복사한 뒤 BRIDGE_PASSKEY를 바꾸세요. secrets.h는 git에 올리지 않습니다.
//
// 규칙: 10진수 6자리(100000~999999), 앞자리 0 금지, 123456 금지.
//   - 0으로 시작하면 C에서 8진수로 읽혀 다른 숫자가 됩니다(예: 012345 = 5349).
//   - 123456은 라이브러리 기본값이라 누구나 압니다.
// 예시 값 0을 그대로 두면 아래 검사에서 빌드가 멈춥니다(R3).
#pragma once

#define BRIDGE_PASSKEY 0

static_assert(BRIDGE_PASSKEY >= 100000 && BRIDGE_PASSKEY <= 999999 && BRIDGE_PASSKEY != 123456,
              "BRIDGE_PASSKEY: 10진수 6자리(앞자리 0 금지, 123456 금지)로 바꾸세요");
