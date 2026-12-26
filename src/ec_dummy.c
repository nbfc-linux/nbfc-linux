#undef _DEFAULT_SOURCE

#define _DEFAULT_SOURCE // endian.h: htole16

#include "ec_dummy.h"

#include "memory.h"

#include <endian.h> // htole16

#define EC_DUMMY_FAKE_REGISTERS_SIZE 256
static uint8_t* EC_Dummy_FakeRegisters = NULL;

Error EC_Dummy_Open(void) {
  if (! EC_Dummy_FakeRegisters)
    EC_Dummy_FakeRegisters = (uint8_t*) Mem_Calloc(EC_DUMMY_FAKE_REGISTERS_SIZE, sizeof(uint8_t));
  return err_success();
}

void EC_Dummy_Close(void) {
  Mem_Free(EC_Dummy_FakeRegisters);
  EC_Dummy_FakeRegisters = NULL;
}

Error EC_Dummy_ReadByte(uint8_t register_, uint8_t* out) {
  *out = EC_Dummy_FakeRegisters[register_];
  return err_success();
}

Error EC_Dummy_WriteByte(uint8_t register_, uint8_t value) {
  EC_Dummy_FakeRegisters[register_] = value;
  return err_success();
}

Error EC_Dummy_ReadWord(uint8_t register_, uint16_t* out) {
  if (register_ + 1 < EC_DUMMY_FAKE_REGISTERS_SIZE) {
    const uint16_t lsb = EC_Dummy_FakeRegisters[register_];
    const uint16_t msb = EC_Dummy_FakeRegisters[register_ + 1];
    *out = (uint16_t) ((msb << 8) | lsb);
    return err_success();
  }

  return err_string("Register > 254");
}

Error EC_Dummy_WriteWord(uint8_t register_, uint16_t value) {
  // No htole16() here: the bytes are extracted via shifts below, which
  // already yields the little-endian wire order on any host endianness.
  // (htole16() would double-swap on big-endian hosts.)

  const uint8_t msb = (uint8_t) (value >> 8);
  const uint8_t lsb = (uint8_t) value;

  if (register_ + 1 < EC_DUMMY_FAKE_REGISTERS_SIZE) {
    EC_Dummy_FakeRegisters[register_] = lsb;
    EC_Dummy_FakeRegisters[register_ + 1] = msb;
    return err_success();
  }

  return err_string("Register > 254");
}

const EC_VTable EC_Dummy_VTable = {
  EC_Dummy_Open,
  EC_Dummy_Close,
  EC_Dummy_ReadByte,
  EC_Dummy_ReadWord,
  EC_Dummy_WriteByte,
  EC_Dummy_WriteWord,
};
