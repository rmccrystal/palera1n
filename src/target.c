#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <target.h>

palerain_target_t palerain_target;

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
