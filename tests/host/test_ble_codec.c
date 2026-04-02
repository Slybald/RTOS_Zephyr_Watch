#include <assert.h>
#include <stdint.h>

#include "ble/ble_codec.h"
#include "ble/ble_policy.h"
#include "test_suite.h"

static void test_ble_codec(void)
{
    const uint8_t payload[BLE_TIME_SYNC_PAYLOAD_SIZE] = {
        0x9A, 0x5D, 0xAA, 0x69, 0x3C, 0x00,
    };
    struct time_sync_payload out;

    assert(ble_decode_time_sync_payload(payload, sizeof(payload), &out));
    assert(out.unix_utc_s == 1772772762U);
    assert(out.utc_offset_min == 60);
    assert(!ble_decode_time_sync_payload(payload, 4, &out));

    {
        const uint8_t bad_offset[BLE_TIME_SYNC_PAYLOAD_SIZE] = {
            0x9A, 0x5D, 0xAA, 0x69, 0x58, 0x06,
        };
        assert(!ble_decode_time_sync_payload(bad_offset, sizeof(bad_offset), &out));
    }
}

static void test_ble_codec_roundtrip(void)
{
    struct time_sync_payload in = {
        .unix_utc_s = 1772999130U,
        .utc_offset_min = -120,
    };
    struct time_sync_payload out = {0};
    uint8_t payload[BLE_TIME_SYNC_PAYLOAD_SIZE];

    assert(ble_encode_time_sync_payload(&in, payload, sizeof(payload)));
    assert(ble_decode_time_sync_payload(payload, sizeof(payload), &out));
    assert(out.unix_utc_s == in.unix_utc_s);
    assert(out.utc_offset_min == in.utc_offset_min);

    in.utc_offset_min = BLE_TIME_SYNC_OFFSET_MAX;
    assert(ble_encode_time_sync_payload(&in, payload, sizeof(payload)));

    in.utc_offset_min = BLE_TIME_SYNC_OFFSET_MIN;
    assert(ble_encode_time_sync_payload(&in, payload, sizeof(payload)));

    in.utc_offset_min = (int16_t)(BLE_TIME_SYNC_OFFSET_MAX + 1);
    assert(!ble_encode_time_sync_payload(&in, payload, sizeof(payload)));
}

static void test_ble_policy_security_decisions(void)
{
    assert(ble_policy_requires_security_level(1U, 2U));
    assert(!ble_policy_requires_security_level(2U, 2U));
    assert(!ble_policy_requires_security_level(3U, 2U));

    assert(ble_policy_should_recover_stale_bond(BLE_POLICY_SECURITY_AUTH_REQUIREMENT));
    assert(ble_policy_should_recover_stale_bond(BLE_POLICY_SECURITY_PIN_OR_KEY_MISSING));
    assert(!ble_policy_should_recover_stale_bond(BLE_POLICY_SECURITY_SUCCESS));
    assert(!ble_policy_should_recover_stale_bond(BLE_POLICY_SECURITY_AUTH_FAIL));
}

static void test_ble_policy_time_write_validation(void)
{
    assert(ble_policy_validate_time_write(0U, true) ==
           BLE_POLICY_TIME_WRITE_OK);
    assert(ble_policy_validate_time_write(1U, true) ==
           BLE_POLICY_TIME_WRITE_INVALID_OFFSET);
    assert(ble_policy_validate_time_write(0U, false) ==
           BLE_POLICY_TIME_WRITE_INVALID_PAYLOAD);
}

void test_ble_codec_suite(void)
{
    test_ble_codec();
    test_ble_codec_roundtrip();
    test_ble_policy_security_decisions();
    test_ble_policy_time_write_validation();
}
