#ifndef PALERA1N_TARGET_H
#define PALERA1N_TARGET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PALERA1N_TARGET_UDID_MAX 64

typedef struct {
	bool has_udid;
	char udid[PALERA1N_TARGET_UDID_MAX];
	bool has_ecid;
	uint64_t ecid;
	bool ecid_learned_from_udid;
} palerain_target_t;

typedef struct {
	const char *udid;
	uint64_t ecid;
} palerain_target_seen_device_t;

typedef enum {
	PALERAIN_TARGET_SELECT_INVALID = -3,
	PALERAIN_TARGET_SELECT_AMBIGUOUS = -2,
	PALERAIN_TARGET_SELECT_MISMATCH = -1,
	PALERAIN_TARGET_SELECT_WAIT = 0,
	PALERAIN_TARGET_SELECT_MATCH = 1,
} palerain_target_select_result_t;

extern palerain_target_t palerain_target;

bool palerain_target_enabled(void);
int palerain_target_set_udid(const char *udid);
int palerain_target_set_ecid(const char *ecid);
int palerain_target_parse_ecid(const char *value, uint64_t *ecid);
bool palerain_target_matches_udid(const char *udid);
bool palerain_target_matches_ecid(uint64_t ecid);
int palerain_target_note_normal_device(const char *udid, uint64_t ecid);
palerain_target_select_result_t palerain_target_select_normal(
	const palerain_target_t *target,
	const palerain_target_seen_device_t *devices,
	size_t device_count,
	size_t *selected_index);
palerain_target_select_result_t palerain_target_select_recovery(
	const palerain_target_t *target,
	const palerain_target_seen_device_t *devices,
	size_t device_count,
	size_t *selected_index);
bool palerain_target_wait_timed_out(uint64_t started_at, uint64_t now, uint64_t timeout);

#endif
