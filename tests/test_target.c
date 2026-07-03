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

static void test_target_safety_state(void)
{
	palerain_target_safety_state_t state;

	memset(&palerain_target, 0, sizeof(palerain_target));
	palerain_target_reset_safety_state();
	check(palerain_target_set_ecid("0x1234") == 0, "set ECID for safety state");

	palerain_target_note_recovery_dfu_device(0x1234, false);
	state = palerain_target_get_safety_state();
	check(!state.target_dfu_seen, "target recovery does not prove DFU");
	check(!state.non_target_recovery_dfu_seen, "target recovery is allowed");

	palerain_target_note_recovery_dfu_device(0x1234, true);
	state = palerain_target_get_safety_state();
	check(state.target_dfu_seen, "target DFU is recorded");
	check(state.last_dfu_was_target && state.last_dfu_ecid == 0x1234, "target DFU is last DFU proof");

	palerain_target_note_recovery_dfu_device(0x9999, true);
	state = palerain_target_get_safety_state();
	check(state.non_target_recovery_dfu_seen, "non-target DFU is recorded");
	check(!state.last_dfu_was_target && state.last_dfu_ecid == 0x9999, "non-target DFU clears last target proof");
}

static void test_checkra1n_gate(void)
{
	palerain_target_t target = {
		.has_ecid = true,
		.ecid = 0x1234,
	};
	palerain_target_safety_state_t state = {0};

	check(palerain_target_checkra1n_gate(&target, &state, 0) == PALERAIN_TARGET_GATE_TARGET_NOT_DFU, "checkra1n requires target DFU proof");
	state.target_dfu_seen = true;
	state.last_dfu_was_target = true;
	state.last_dfu_ecid = 0x1234;
	check(palerain_target_checkra1n_gate(&target, &state, 0) == PALERAIN_TARGET_GATE_OK, "checkra1n allows proven target DFU");
	check(palerain_target_checkra1n_gate(&target, &state, 1) == PALERAIN_TARGET_GATE_PONGO_VISIBLE, "checkra1n rejects pre-existing Pongo");
	state.non_target_recovery_dfu_seen = true;
	check(palerain_target_checkra1n_gate(&target, &state, 0) == PALERAIN_TARGET_GATE_NON_TARGET_RECOVERY_DFU, "checkra1n rejects non-target recovery/DFU");

	target.has_ecid = false;
	check(palerain_target_checkra1n_gate(&target, &state, 0) == PALERAIN_TARGET_GATE_OK, "untargeted checkra1n gate is inert");
	target.has_udid = true;
	check(palerain_target_checkra1n_gate(&target, &state, 0) == PALERAIN_TARGET_GATE_NO_ECID, "UDID-only target must learn ECID");
}

static void test_pongo_gate(void)
{
	palerain_target_t target = {
		.has_ecid = true,
		.ecid = 0x1234,
	};
	palerain_target_safety_state_t state = {
		.target_dfu_seen = true,
		.last_dfu_was_target = true,
		.last_dfu_ecid = 0x1234,
	};

	check(palerain_target_pongo_gate(&target, &state, 0) == PALERAIN_TARGET_GATE_WAIT, "pongo gate waits for Pongo");
	check(palerain_target_pongo_gate(&target, &state, 1) == PALERAIN_TARGET_GATE_OK, "pongo gate allows one Pongo after target DFU");
	check(palerain_target_pongo_gate(&target, &state, 2) == PALERAIN_TARGET_GATE_PONGO_NOT_UNIQUE, "pongo gate rejects multiple Pongo devices");
	state.last_dfu_was_target = false;
	check(palerain_target_pongo_gate(&target, &state, 1) == PALERAIN_TARGET_GATE_TARGET_NOT_DFU, "pongo gate requires preceding target DFU");
	state.last_dfu_was_target = true;
	state.non_target_recovery_dfu_seen = true;
	check(palerain_target_pongo_gate(&target, &state, 1) == PALERAIN_TARGET_GATE_NON_TARGET_RECOVERY_DFU, "pongo gate rejects non-target recovery/DFU");
}

int main(void)
{
	test_ecid_normalization();
	test_normal_selection();
	test_recovery_selection();
	test_runtime_mismatch();
	test_timeout();
	test_target_safety_state();
	test_checkra1n_gate();
	test_pongo_gate();
	if (failures != 0) return 1;
	puts("target self-tests passed");
	return 0;
}
