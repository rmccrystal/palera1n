# Local live-validation harness

This directory is intentionally local-only validation glue for staged hardware
testing. It is separate from the upstreamable palera1n targeting patch.

The harness emits JSON-line events and expects the operator adapter to return a
JSON-style response:

- `confirm_ready`
- `unplug_replug_target`
- `press_button_sequence`
- `waiting_for_device`
- `progress`
- `error`
- `abort`

Every prompt names the JB/test target and warns not to touch the protected
SMServer phone. Prompts never ask the operator to disconnect unrelated devices.

Example dry run:

```sh
python3 local/live_validation/palera1n_live_validation.py \
  --target-udid <target-udid> \
  --target-ecid <target-ecid> \
  --protected-udid <protected-udid> \
  --dry-run
```

Harness self-test:

```sh
python3 -m unittest local/live_validation/test_palera1n_live_validation.py
```

Example planned subprocess run:

```sh
python3 local/live_validation/palera1n_live_validation.py \
  --target-udid <target-udid> \
  --target-ecid <target-ecid> \
  --protected-udid <protected-udid> \
  --plan local/live_validation/example_plan.json
```

Do not use this harness to run stock or untargeted palera1n. The harness rejects
commands containing the protected UDID and rejects palera1n commands that do not
include the configured target UDID or ECID.
