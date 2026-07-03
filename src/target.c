#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <target.h>

palerain_target_t palerain_target;
static palerain_target_safety_state_t palerain_target_safety_state;

bool palerain_target_enabled(void)
{
	return palerain_target.has_udid || palerain_target.has_ecid;
}

int palerain_target_set_udid(const char *udid)
{
	size_t len;

	if (udid == NULL) return -1;
	len = strlen(udid);
	if (len == 0 || len >= sizeof(palerain_target.udid)) return -1;
	memcpy(palerain_target.udid, udid, len + 1);
	palerain_target.has_udid = true;
	return 0;
}

int palerain_target_parse_ecid(const char *value, uint64_t *ecid)
{
	char *end = NULL;
	unsigned long long parsed;

	if (value == NULL || *value == '\0' || *value == '-') return -1;
	errno = 0;
	parsed = strtoull(value, &end, 0);
	if (errno != 0 || end == value || *end != '\0') return -1;
	if (ecid != NULL) *ecid = (uint64_t)parsed;
	return 0;
}

int palerain_target_set_ecid(const char *ecid)
{
	uint64_t parsed = 0;

	if (palerain_target_parse_ecid(ecid, &parsed) != 0) return -1;
	palerain_target.ecid = parsed;
	palerain_target.has_ecid = true;
	palerain_target.ecid_learned_from_udid = false;
	return 0;
}

bool palerain_target_matches_udid(const char *udid)
{
	if (!palerain_target.has_udid) return false;
	if (udid == NULL) return false;
	return strcmp(palerain_target.udid, udid) == 0;
}

bool palerain_target_matches_ecid(uint64_t ecid)
{
	if (!palerain_target.has_ecid) return false;
	return palerain_target.ecid == ecid;
}

int palerain_target_note_normal_device(const char *udid, uint64_t ecid)
{
	if (!palerain_target_enabled()) return 0;
	if (!palerain_target_matches_udid(udid)) return -1;
	if (palerain_target.has_ecid && palerain_target.ecid != ecid) return -1;
	if (!palerain_target.has_ecid) {
		palerain_target.ecid = ecid;
		palerain_target.has_ecid = true;
		palerain_target.ecid_learned_from_udid = true;
	}
	return 0;
}

palerain_target_select_result_t palerain_target_select_normal(
	const palerain_target_t *target,
	const palerain_target_seen_device_t *devices,
	size_t device_count,
	size_t *selected_index)
{
	size_t matches = 0;
	size_t match_index = 0;

	if (target == NULL || !target->has_udid) return PALERAIN_TARGET_SELECT_WAIT;
	if (devices == NULL && device_count != 0) return PALERAIN_TARGET_SELECT_INVALID;
	for (size_t i = 0; i < device_count; i++) {
		if (devices[i].udid == NULL) continue;
		if (strcmp(target->udid, devices[i].udid) != 0) continue;
		if (target->has_ecid && target->ecid != devices[i].ecid)
			return PALERAIN_TARGET_SELECT_MISMATCH;
		matches++;
		match_index = i;
	}
	if (matches == 0) return PALERAIN_TARGET_SELECT_WAIT;
	if (matches > 1) return PALERAIN_TARGET_SELECT_AMBIGUOUS;
	if (selected_index != NULL) *selected_index = match_index;
	return PALERAIN_TARGET_SELECT_MATCH;
}

palerain_target_select_result_t palerain_target_select_recovery(
	const palerain_target_t *target,
	const palerain_target_seen_device_t *devices,
	size_t device_count,
	size_t *selected_index)
{
	size_t matches = 0;
	size_t match_index = 0;

	if (target == NULL || !target->has_ecid) return PALERAIN_TARGET_SELECT_WAIT;
	if (devices == NULL && device_count != 0) return PALERAIN_TARGET_SELECT_INVALID;
	for (size_t i = 0; i < device_count; i++) {
		if (devices[i].ecid != target->ecid) continue;
		matches++;
		match_index = i;
	}
	if (matches == 0) return PALERAIN_TARGET_SELECT_WAIT;
	if (matches > 1) return PALERAIN_TARGET_SELECT_AMBIGUOUS;
	if (selected_index != NULL) *selected_index = match_index;
	return PALERAIN_TARGET_SELECT_MATCH;
}

bool palerain_target_wait_timed_out(uint64_t started_at, uint64_t now, uint64_t timeout)
{
	return timeout != 0 && now >= started_at && now - started_at >= timeout;
}

void palerain_target_reset_safety_state(void)
{
	memset(&palerain_target_safety_state, 0, sizeof(palerain_target_safety_state));
}

palerain_target_safety_state_t palerain_target_get_safety_state(void)
{
	return palerain_target_safety_state;
}

void palerain_target_note_recovery_dfu_device(uint64_t ecid, bool is_dfu)
{
	if (!palerain_target_enabled()) return;
	if (!palerain_target.has_ecid || !palerain_target_matches_ecid(ecid)) {
		palerain_target_safety_state.non_target_recovery_dfu_seen = true;
		if (is_dfu) {
			palerain_target_safety_state.last_dfu_was_target = false;
			palerain_target_safety_state.last_dfu_ecid = ecid;
		}
		return;
	}
	if (!is_dfu) return;
	palerain_target_safety_state.target_dfu_seen = true;
	palerain_target_safety_state.last_dfu_was_target = true;
	palerain_target_safety_state.last_dfu_ecid = ecid;
}

static bool target_has_selected_dfu(
	const palerain_target_t *target,
	const palerain_target_safety_state_t *state)
{
	return target != NULL &&
		state != NULL &&
		target->has_ecid &&
		state->target_dfu_seen &&
		state->last_dfu_was_target &&
		state->last_dfu_ecid == target->ecid;
}

palerain_target_gate_result_t palerain_target_checkra1n_gate(
	const palerain_target_t *target,
	const palerain_target_safety_state_t *state,
	size_t visible_pongo_count)
{
	if (target == NULL || (!target->has_udid && !target->has_ecid))
		return PALERAIN_TARGET_GATE_OK;
	if (state == NULL) return PALERAIN_TARGET_GATE_INVALID;
	if (!target->has_ecid) return PALERAIN_TARGET_GATE_NO_ECID;
	if (state->non_target_recovery_dfu_seen)
		return PALERAIN_TARGET_GATE_NON_TARGET_RECOVERY_DFU;
	if (!target_has_selected_dfu(target, state))
		return PALERAIN_TARGET_GATE_TARGET_NOT_DFU;
	if (visible_pongo_count != 0)
		return PALERAIN_TARGET_GATE_PONGO_VISIBLE;
	return PALERAIN_TARGET_GATE_OK;
}

palerain_target_gate_result_t palerain_target_pongo_gate(
	const palerain_target_t *target,
	const palerain_target_safety_state_t *state,
	size_t visible_pongo_count)
{
	if (target == NULL || (!target->has_udid && !target->has_ecid))
		return PALERAIN_TARGET_GATE_OK;
	if (state == NULL) return PALERAIN_TARGET_GATE_INVALID;
	if (!target->has_ecid) return PALERAIN_TARGET_GATE_NO_ECID;
	if (state->non_target_recovery_dfu_seen)
		return PALERAIN_TARGET_GATE_NON_TARGET_RECOVERY_DFU;
	if (!target_has_selected_dfu(target, state))
		return PALERAIN_TARGET_GATE_TARGET_NOT_DFU;
	if (visible_pongo_count == 0)
		return PALERAIN_TARGET_GATE_WAIT;
	if (visible_pongo_count != 1)
		return PALERAIN_TARGET_GATE_PONGO_NOT_UNIQUE;
	return PALERAIN_TARGET_GATE_OK;
}

const char *palerain_target_gate_reason(palerain_target_gate_result_t result)
{
	switch (result) {
	case PALERAIN_TARGET_GATE_OK:
		return "target safety gate passed";
	case PALERAIN_TARGET_GATE_WAIT:
		return "waiting for a single PongoOS device";
	case PALERAIN_TARGET_GATE_INVALID:
		return "target safety state is invalid";
	case PALERAIN_TARGET_GATE_NO_ECID:
		return "target ECID is not known";
	case PALERAIN_TARGET_GATE_TARGET_NOT_DFU:
		return "selected target has not been observed in DFU";
	case PALERAIN_TARGET_GATE_NON_TARGET_RECOVERY_DFU:
		return "a non-target recovery/DFU device was observed";
	case PALERAIN_TARGET_GATE_PONGO_VISIBLE:
		return "a PongoOS device is already visible before checkra1n";
	case PALERAIN_TARGET_GATE_PONGO_NOT_UNIQUE:
		return "PongoOS device count is not exactly one";
	default:
		return "unknown target safety failure";
	}
}
