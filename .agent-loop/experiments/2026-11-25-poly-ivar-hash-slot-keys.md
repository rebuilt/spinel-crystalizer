# 2026-11-25 (iteration 81): a POLY ivar whose slot is a concrete Hash answers keys/values

## Item (from the BUILDFAIL tail of run 20261125-153319)

`test_empty_hash_poly_keys` — first build error:

```
 1874 | sp_send_any(@h, "keys")
Error: expected argument #1 to 'sp_send_any' to be SpValue, not Hash(SpValue, SpValue)
```

The program is `class Store; def initialize; @h = {}; end; def ks; @h.keys; end; end`.
The evidence-free `{}` gives the analyzer no key/value type, so the ivar's static
type is POLY and the pin spells the slot as the boxed carrier
`@h : Hash(SpValue, SpValue)`. `cr_node_is_spvalue` claims a pinned container
read, so `cr_emit_call_special`'s boxed-dispatch arm handed a CRYSTAL HASH to
`sp_send_any`, which takes only `SpValue`.

## Hypothesis

The read is not a box: it IS a Crystal Hash at run time, so the native call is
Ruby's answer — `Hash#keys`/`#values` are a fresh Array of the stored values in
insertion order. Claim it when `cr_ivar_slot_type` (the spelling the declaration
emits) starts with `Hash(`.

## Experiments

1. Is the gap only the evidence-free slot? `probe_nonempty.rb` — the same class
   but `@h["a"] = 1` inside a method — emits `@h : Hash(String, Int64)` and
   `@h.keys()` natively today. Confirmed: the emitter already uses the native
   call whenever the analyzer has a type; only the pinned slot is missed.
2. Is an `Array(SpValue)` answer rendered as Ruby's inspect, i.e. is the arm safe
   when the boxed hash is NOT empty? `probe_boxed_nonempty.rb` (`@h = {}` plus
   `def add(k, v); @h[k] = v; end`, keys through a reader): slot
   `Hash(SpValue, SpValue)`, native `@h.keys()` emitted, prints `["a", :b]` —
   byte-identical to CRuby. The boxed-element rendering is already Ruby-faithful.
3. Hand-patch of the target's emitted file (`/tmp/opencode/exp/n111/e1.cr`):
   both `sp_send_any(@h, …)` calls become `@h.keys` / `@h.values`. Builds, and
   `diff -u` against live CRuby (ruby 4.0.9) is empty, exit 0.

## Implementation

`cr_ivar_read_slot_is_hash(g, recv)` (next to `cr_ivar_slot_type`, walking the
emitted superclass chain) plus one arm in `cr_emit_call_special`, placed before
the `sp_send_any` arm: a zero-argument, block-less `keys`/`values`, no program
method of that name (`cr_user_method_ok`), receiver such an ivar read → emit
`<recv>.keys()`.

## Result

- Emission manifest delta: exactly ONE program (`test_empty_hash_poly_keys`).
- 5-program subset through the corpus harness: 3 PASS / 2 BUILDFAIL — the target
  BUILDFAIL→PASS byte-identical, `test_hash_each_value_into_mutable_string_param`
  and `test_poly_str_hash_keys_boxed` unchanged at their own next seams.
- `scripts/crystal_agent_gate.sh`: GATE green (agree=132 refuse=17 diverge=0,
  inventory clean at 33 rows).

## Rejected the same turn (measured, not shipped)

- `test_poly_str_hash_keys_boxed`: `no overload matches 'sp_store_any' with types
  Array(Int64), String` — the receiver `ks = h.keys` is pinned `Array(Int64)`
  for a String-keyed boxed hash, so the bug is the element type, not a missing
  `sp_store_any` overload.
- `test_local_read_before_widen` (`undefined method '[]' for Int64`),
  `test_map_bang_fresh_receiver` (`sp_match_p` union argument) — other seams.
- The two Item-A members the previous handoff named: see
  `2026-11-25-item-a-two-rung-programs.md`.
