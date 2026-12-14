#!/bin/bash
# 앱에 넣을 공용 펌웨어 이미지를 만든다. stdout 마지막 줄은 이미지의 절대경로다.
set -euo pipefail

fail() { echo "공용 이미지 만들기 실패: $*" >&2; exit 1; }

fw=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(dirname "$fw")
env=esp32s3-supermini-app
pio=$repo/.pio/venv/bin/pio
export PLATFORMIO_CORE_DIR=$repo/.pio/core
# platformio.ini 가 바뀌면 pio 가 빌드 폴더를 통째로 지우므로 개발 빌드와 따로 둔다
export PLATFORMIO_BUILD_DIR=$fw/.pio/build-app
# 빌드할 때마다 하는 접속 확인과 파이썬 꾸러미 갱신을 건너뛴다. 처음 설치할 때는 0 을 준다
export PLATFORMIO_OFFLINE=${PLATFORMIO_OFFLINE:-1}
out=$PLATFORMIO_BUILD_DIR/$env
image=$out/firmware.factory.bin

[[ -x $pio ]] || fail "저장소의 .pio/venv 에 pio 가 없습니다"

# 라이브러리 폴더는 env 마다 따로라서, 이미 받은 것을 복사해 다시 내려받지 않게 한다
libs=$fw/.pio/libdeps
if [[ -d $libs/esp32s3-supermini && ! -e $libs/$env ]]; then
  tmp=$libs/$env.tmp
  rm -rf "$tmp"
  { cp -R "$libs/esp32s3-supermini" "$tmp" && mv "$tmp" "$libs/$env"; } || fail "라이브러리 폴더를 복사하지 못했습니다"
fi

# pio 는 합치기가 실패해도 성공으로 끝나고, firmware.bin 을 새로 만들 때만 합친다. 그래서 둘 다 지운다
rm -f "$image" "$out/firmware.bin"
"$pio" run -d "$fw" -e "$env" >&2 || fail "pio 빌드가 실패했습니다. 처음 받은 저장소라면 네트워크를 켜고 PLATFORMIO_OFFLINE=0 으로 다시 하세요"
[[ -f $image ]] || fail "합친 이미지가 만들어지지 않았습니다"

size=$(wc -c <"$image")
(( size > 0x10000 )) || fail "이미지가 너무 작습니다 ($((size)) 바이트)"
(( size == 0x10000 + $(wc -c <"$out/firmware.bin") )) || fail "이미지 크기가 펌웨어 크기와 맞지 않습니다"
(( size <= 0x290000 )) || fail "이미지가 PIN 자리(0x290000)를 넘습니다 ($((size)) 바이트)"
[[ $(xxd -p -l 1 "$image") == e9 ]] || fail "첫 바이트가 E9 이 아닙니다"

# [0x9000, 0xE000) 은 본드가 있는 NVS 자리다
nvs=$(dd if="$image" bs=4096 skip=9 count=5 2>/dev/null | LC_ALL=C tr -d '\377' | wc -c)
(( nvs == 0 )) || fail "NVS 자리(0x9000~0xE000)가 비어 있지 않습니다"

# grep 은 1 만 "없음"이다. 2(오류)를 통과로 보지 않는다
rc=0
LC_ALL=C /usr/bin/grep -a -q -F -e /Users/ -e "$HOME" -e "$repo" -e .pio/ "$image" || rc=$?
(( rc == 1 )) || fail "이미지에 개인 경로가 있거나 검사하지 못했습니다"

[[ -s $out/src/main.cpp.d ]] || fail "의존 파일(.d)이 없어 secrets.h 검사를 할 수 없습니다"
rc=0
/usr/bin/grep -r -q -F --include='*.d' secrets.h "$out" || rc=$?
(( rc == 1 )) || fail "공용 이미지가 secrets.h 를 읽었거나 검사하지 못했습니다"

echo "$image"
