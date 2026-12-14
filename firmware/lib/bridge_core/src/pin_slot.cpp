#include "pin_slot.h"

#include <string.h>

#include "le.h"

namespace bridge {

uint32_t pinFromSlot(const uint8_t (&slot)[kPinSlotSize]) {
  if (memcmp(slot, "BTUB", 4) != 0 || rd32(slot + 4) != 1) return 0;
  const uint32_t passkey = rd32(slot + 8);
  if (rd32(slot + 12) != static_cast<uint32_t>(~passkey)) return 0;
  // 123456은 NimBLE의 기본 패스키라 누구나 안다
  if (passkey < 100000 || passkey > 999999 || passkey == 123456) return 0;
  return passkey;
}

}  // namespace bridge
