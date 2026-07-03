#include <stdio.h>
#include <string.h>

#include <target.h>

static int failures = 0;

static void check(int condition, const char *name)
{
	if (!condition) {
		fprintf(stderr, "FAIL: %s\n", name);
		failures++;
	}
}

static void test_ecid_normalization(void)
{
	uint64_t ecid = 0;

	check(palerain_target_parse_ecid("0x10", &ecid) == 0 && ecid == 16, "hex ECID parses");
	check(palerain_target_parse_ecid("16", &ecid) == 0 && ecid == 16, "decimal ECID parses");
	check(palerain_target_parse_ecid("", &ecid) != 0, "empty ECID rejects");
	check(palerain_target_parse_ecid("-1", &ecid) != 0, "negative ECID rejects");
	check(palerain_target_parse_ecid("0x10x", &ecid) != 0, "trailing ECID rejects");
}

static void test_normal_selection(void)
{
	palerain_target_t target = {
		.has_udid = true,
		.udid = "target-udid",
		.has_ecid = true,
		.ecid = 0x1234,
	};
	palerain_target_seen_device_t devices[] = {
		{ .udid = "other", .ecid = 0x5555 },
		{ .udid = "target-udid", .ecid = 0x1234 },
	};
	palerain_target_seen_device_t mismatch[] = {
		{ .udid = "target-udid", .ecid = 0x9999 },
	};
	palerain_target_seen_device_t duplicate[] = {
		{ .udid = "target-udid", .ecid = 0x1234 },
		{ .udid = "target-udid", .ecid = 0x1234 },
	};
	size_t selected = 0;

	check(palerain_target_select_normal(&target, devices, 2, &selected) == PALERAIN_TARGET_SELECT_MATCH && selected == 1, "normal target selects by UDID");
	check(palerain_target_select_normal(&target, mismatch, 1, NULL) == PALERAIN_TARGET_SELECT_MISMATCH, "normal target rejects UDID/ECID mismatch");
	check(palerain_target_select_normal(&target, duplicate, 2, NULL) == PALERAIN_TARGET_SELECT_AMBIGUOUS, "normal target rejects duplicate UDID");
	target.has_udid = false;
	check(palerain_target_select_normal(&target, devices, 2, NULL) == PALERAIN_TARGET_SELECT_WAIT, "normal ECID-only target waits");
}

static void test_recovery_selection(void)
{
	palerain_target_t target = {
		.has_ecid = true,
		.ecid = 0x1234,
	};
	palerain_target_seen_device_t devices[] = {
		{ .ecid = 0x5555 },
		{ .ecid = 0x1234 },
	};
	palerain_target_seen_device_t duplicate[] = {
		{ .ecid = 0x1234 },
		{ .ecid = 0x1234 },
	};
	size_t selected = 0;

	check(palerain_target_select_recovery(&target, devices, 2, &selected) == PALERAIN_TARGET_SELECT_MATCH && selected == 1, "recovery target selects by ECID");
	check(palerain_target_select_recovery(&target, duplicate, 2, NULL) == PALERAIN_TARGET_SELECT_AMBIGUOUS, "recovery target rejects duplicate ECID");
	target.has_ecid = false;
	check(palerain_target_select_recovery(&target, devices, 2, NULL) == PALERAIN_TARGET_SELECT_WAIT, "recovery without ECID waits");
}

static void test_runtime_mismatch(void)
{
	memset(&palerain_target, 0, sizeof(palerain_target));
	check(palerain_target_set_udid("target-udid") == 0, "set UDID");
	check(palerain_target_note_normal_device("target-udid", 0x1234) == 0, "learn ECID from UDID");
	check(palerain_target.has_ecid && palerain_target.ecid == 0x1234, "learned ECID stored");
	check(palerain_target_note_normal_device("target-udid", 0x9999) != 0, "learned ECID mismatch rejects");
}

static void test_timeout(void)
{
	check(!palerain_target_wait_timed_out(10, 14, 5), "wait not timed out");
	check(palerain_target_wait_timed_out(10, 15, 5), "wait timed out");
	check(!palerain_target_wait_timed_out(10, 100, 0), "zero timeout disabled");
}

int main(void)
{
	test_ecid_normalization();
	test_normal_selection();
	test_recovery_selection();
	test_runtime_mismatch();
	test_timeout();
	if (failures != 0) return 1;
	puts("target self-tests passed");
	return 0;
}
