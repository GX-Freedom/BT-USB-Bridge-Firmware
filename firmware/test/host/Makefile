# 호스트 시험. 사용법: make -C firmware/test/host test syntax
#   test    순수 C++ 코어 단위 시험 + LED 색 순서 시험(GRB, RGB) + harness 자체 시험 + 금지 호출 검사
#   syntax  Arduino/NimBLE 어댑터를 스텁 헤더로 문법 검사(g++ -fsyntax-only), Super Mini RGB 플래그로 한 번 더
#   harness R7 교차 시험용 실행 파일(build/harness, 그리고 ./harness 링크)

CXX      ?= g++
FW       := ../..
CORE     := $(FW)/lib/bridge_core/src
BUILD    := build
SAN      := -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all
CXXFLAGS := -std=c++17 -O1 -g -Wall -Wextra -Werror -pedantic $(SAN) -I$(CORE) -I$(FW)/include -I.
LDFLAGS  := $(SAN)

CORE_SRC := $(wildcard $(CORE)/*.cpp)
CORE_OBJ := $(patsubst $(CORE)/%.cpp,$(BUILD)/core_%.o,$(CORE_SRC))
TEST_SRC := test_main.cpp test_ring_proto.cpp test_session.cpp test_player.cpp test_boot.cpp test_pin_slot.cpp
TEST_OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(TEST_SRC))

ADAPTERS := $(wildcard $(FW)/src/*.cpp)
STUBS    := ../stubs
SYNFLAGS := -std=gnu++17 -fsyntax-only -Wall -Wextra -Werror -DARDUINO_USB_MODE=0 -DARDUINO_USB_CDC_ON_BOOT=0 -isystem $(STUBS) -I$(CORE) -I$(FW)/include -I$(FW)/src

# LED 색 순서 시험: status_led.cpp를 스텁 헤더로 실제 빌드해 rgbLedWriteOrdered에 넘긴 순서를 확인
LED_SRC  := $(FW)/src/status_led.cpp
LED_DEPS := test_led_order.cpp $(LED_SRC) $(FW)/src/status_led.h $(FW)/include/bridge_config.h $(STUBS)/Arduino.h mini_test.h $(BUILD)/test_main.o
LEDFLAGS := -std=gnu++17 -O1 -g -Wall -Wextra -Werror $(SAN) -DARDUINO_USB_MODE=0 -DARDUINO_USB_CDC_ON_BOOT=0 -isystem $(STUBS) -I$(FW)/include -I$(FW)/src -I.

.PHONY: all test syntax syntax-backends board-backend harness clean forbidden

all: test syntax

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/core_%.o: $(CORE)/%.cpp $(wildcard $(CORE)/*.h) $(FW)/include/proto.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: %.cpp fakes.h mini_test.h $(wildcard $(CORE)/*.h) $(FW)/include/proto.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/unit_tests: $(CORE_OBJ) $(TEST_OBJ)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/harness: $(CORE_OBJ) $(BUILD)/harness.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/led_order_grb: $(LED_DEPS) | $(BUILD)
	$(CXX) $(LEDFLAGS) -DEXPECT_RGB_ORDER=LED_COLOR_ORDER_GRB test_led_order.cpp $(LED_SRC) $(BUILD)/test_main.o -o $@

$(BUILD)/led_order_rgb: $(LED_DEPS) | $(BUILD)
	$(CXX) $(LEDFLAGS) -DBRIDGE_RGB_ORDER=LED_COLOR_ORDER_RGB -DEXPECT_RGB_ORDER=LED_COLOR_ORDER_RGB test_led_order.cpp $(LED_SRC) $(BUILD)/test_main.o -o $@

harness: $(BUILD)/harness
	ln -sf $(BUILD)/harness harness

forbidden:
	sh ./check_forbidden.sh $(FW)

test: $(BUILD)/unit_tests $(BUILD)/led_order_grb $(BUILD)/led_order_rgb harness forbidden
	./$(BUILD)/unit_tests
	./$(BUILD)/led_order_grb
	./$(BUILD)/led_order_rgb
	sh ./harness_selftest.sh ./harness

syntax:
	@for f in $(ADAPTERS); do \
	  echo "syntax $$f"; \
	  $(CXX) $(SYNFLAGS) $(BACKEND_FLAGS) $$f || exit 1; \
	done
	@echo "syntax OK ($(words $(ADAPTERS)) files)"
	@# Super Mini RGB 순서 env(esp32s3-supermini-rgb)와 같은 플래그로 LED·부팅 로그 파일을 한 번 더
	@for f in $(FW)/src/status_led.cpp $(FW)/src/main.cpp; do \
	  echo "syntax (supermini-rgb) $$f"; \
	  $(CXX) $(SYNFLAGS) $(BACKEND_FLAGS) -DBRIDGE_BOARD_SUPERMINI=1 -DBRIDGE_RGB_ORDER=LED_COLOR_ORDER_RGB $$f || exit 1; \
	done
	@echo "syntax OK (supermini-rgb 2 files)"
	@# 공용 이미지 플래그로 main.cpp 문법만 검사. secrets.h를 안 읽는지는 build-app-image.sh가 .d 파일로 검사함
	@echo "syntax (public image) $(FW)/src/main.cpp"
	@$(CXX) $(SYNFLAGS) $(BACKEND_FLAGS) -DBRIDGE_BOARD_SUPERMINI=1 -DBRIDGE_PUBLIC_IMAGE=1 $(FW)/src/main.cpp
	@echo "syntax OK (public image 1 file)"

syntax-backends: syntax
	$(MAKE) syntax BACKEND_FLAGS=-DBT_BRIDGE_RUST_BOARD=0
	$(MAKE) syntax BACKEND_FLAGS=-DBT_BRIDGE_RUST_BOARD=1

# BOARD_ARCHIVE에는 이 호스트용으로 빌드한 libbt_bridge_board_ffi.a 경로를 준다.
board-backend: | $(BUILD)
	@test -f "$(BOARD_ARCHIVE)" || { echo "set BOARD_ARCHIVE to the native Rust board archive"; exit 1; }
	$(CXX) $(filter-out -fsyntax-only,$(SYNFLAGS)) $(SAN) $(ADAPTERS) $(CORE_SRC) test_board_backend.cpp -o $(BUILD)/board_cpp
	$(CXX) $(filter-out -fsyntax-only,$(SYNFLAGS)) $(SAN) -DBT_BRIDGE_RUST_BOARD=1 $(ADAPTERS) $(CORE)/boot_logic.cpp $(CORE)/pin_slot.cpp test_board_backend.cpp "$(BOARD_ARCHIVE)" -o $(BUILD)/board_rust
	$(BUILD)/board_cpp
	$(BUILD)/board_rust
	$(BUILD)/board_rust no-mutex
	$(BUILD)/board_rust no-queue
	$(BUILD)/board_rust repeated-init

clean:
	rm -rf $(BUILD) harness
