# harness 규약 (R7 교차 시험)

`firmware/test/host/harness`는 펌웨어의 진짜 `Session` + `Player`를 가짜 시계(FakeClock)와 가짜 HID(FakeHid)로 돌리는 실행 파일이다. Mac 쪽 통합 시험이 subprocess로 띄워서 진짜 `JobSender`와 대화시킨다.

빌드: `make -C firmware/test/host harness` (ASan/UBSan 포함). 결과는 `build/harness`, `./harness`는 그 링크.

## 입력 (stdin, 한 줄 = 명령 하나)

| 명령 | 뜻 |
|---|---|
| `W <hex>` | BLE CMD 쓰기 한 번. 인증된 연결로 본다. `X` 뒤 첫 `W`는 "다시 연결 + 인증"으로 처리 |
| `T <ms>` | 가짜 시계를 ms만큼(10진수) 진행. 그동안 Player가 재생 |
| `S <n>` | 동기화. 앞 명령의 출력이 모두 나간 뒤 `S <n>` 한 줄을 그대로 돌려줌(`<n>`은 아무 문자열) |
| `X` | 연결 끊김(onDisconnect). 이후 EVT는 나가지 않음(HID는 계속 나감) |
| `Q` | 아무것도 출력하지 않고 바로 종료(상태 조회 아님. 상태가 필요하면 `W 21`) |
| 빈 줄 | 무시 |
| EOF | 종료 |

- hex는 대소문자 모두 받는다. 공백 없이 짝수 글자. 틀리면 stderr에 `harness: bad hex: ...`를 쓰고 그 줄은 무시(stdout 출력 없음).
- 모르는 명령은 stderr에 `harness: unknown command: ...`, stdout 출력 없음.
- Player는 `T`에서만 돈다. `W`만 보내면 HID 리포트는 나오지 않는다. `T 0`은 "지금 시각에 할 일"만 처리.

### 확장 명령 (선택)

| 명령 | 뜻 |
|---|---|
| `U 0` / `U 1` | USB 뽑힘 / 연결 (작업 중 `U 0`이면 DONE ABORTED_USB) |
| `L <hh>` | 대상 PC가 보낸 LED 바이트(예: `L 02` = CapsLock 켜짐, `L ff` = 모름, 기본 `ff`) |
| `F <n>` | 다음 HID 전송 n번 실패(재시도 3회 시험용) |

## 출력 (stdout, 한 줄 = 사건 하나, 명령마다 flush)

| 줄 | 뜻 |
|---|---|
| `E <hex>` | ESP→Mac EVT(notify 페이로드 그대로) |
| `H <hex>` | HID 리포트 8바이트: modifiers, reserved(항상 00), keys[6] |
| `R <hh>` | onWrite 입구에서 거부. 코드는 E_* 2자리 hex(`R 01` = 길이 0 또는 245 이상). 이때 EVT는 없다 |
| `S <n>` | `S <n>` 명령의 응답 |

- 소문자 hex, 공백 없음. 사건이 생긴 순서대로 나온다(`T` 안에서는 HID와 PROGRESS/DONE이 시간 순으로 섞임).
- 각 명령의 출력은 0줄 이상이다. 명령 경계가 필요하면 `S <n>`을 보내고 같은 `S <n>`이 올 때까지 읽는다.

## 초기 상태

- 인증된 연결, USB 연결됨, LED 모름(0xff), 링 8192바이트, 작업 없음.
- 따라서 `W 0101` → `E 81010001050020f4000013ff` (flags 0x13 = USB 연결 | HID 준비 | 인증).
- 부팅 후 작업이 없으면 STATUS의 `last_job_status`는 `ff`(DONE_NONE), `cur_job_id`는 `ffff`.

## 예 (docs/protocol.md 7.1 골든 "한a", windows 오른쪽 Alt)

```
> W 103412140000000600000040000a0a0203
< E 8210341200200000
> W 1134120000000003023c0001000a01000e01001603023c00010004
> W 12341214000000
> T 1000
< H 4000000000000000
< H 0000000000000000
< H 00000a0000000000
...
< H 0000040000000000
< H 0000000000000000
< E 833412140000000600000014200000
< E 843412000600000000
> S 1
< S 1
```

회귀 검사: `harness_selftest.sh`가 4개 시나리오(위 골든, 끊김, 동기화, CapsLock 보정 전 취소)를 글자 단위로 비교한다(`make test`에 포함).
