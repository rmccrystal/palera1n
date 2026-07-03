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

typedef struct {
	bool target_dfu_seen;
	bool last_dfu_was_target;
	uint64_t last_dfu_ecid;
	bool non_target_recovery_dfu_seen;
} palerain_target_safety_state_t;

typedef enum {
	PALERAIN_TARGET_SELECT_INVALID = -3,
	PALERAIN_TARGET_SELECT_AMBIGUOUS = -2,
	PALERAIN_TARGET_SELECT_MISMATCH = -1,
	PALERAIN_TARGET_SELECT_WAIT = 0,
	PALERAIN_TARGET_SELECT_MATCH = 1,
} palerain_target_select_result_t;

typedef enum {
	PALERAIN_TARGET_GATE_PONGO_NOT_UNIQUE = -6,
	PALERAIN_TARGET_GATE_PONGO_VISIBLE = -5,
	PALERAIN_TARGET_GATE_NON_TARGET_RECOVERY_DFU = -4,
	PALERAIN_TARGET_GATE_TARGET_NOT_DFU = -3,
	PALERAIN_TARGET_GATE_NO_ECID = -2,
	PALERAIN_TARGET_GATE_INVALID = -1,
	PALERAIN_TARGET_GATE_OK = 0,
	PALERAIN_TARGET_GATE_WAIT = 1,
} palerain_target_gate_result_t;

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
void palerain_target_reset_safety_state(void);
palerain_target_safety_state_t palerain_target_get_safety_state(void);
void palerain_target_note_recovery_dfu_device(uint64_t ecid, bool is_dfu);
palerain_target_gate_result_t palerain_target_checkra1n_gate(
	const palerain_target_t *target,
	const palerain_target_safety_state_t *state,
	size_t visible_pongo_count);
palerain_target_gate_result_t palerain_target_pongo_gate(
	const palerain_target_t *target,
	const palerain_target_safety_state_t *state,
	size_t visible_pongo_count);
const char *palerain_target_gate_reason(palerain_target_gate_result_t result);

#endif
