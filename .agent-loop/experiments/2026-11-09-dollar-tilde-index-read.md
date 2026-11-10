# 2026-11-09 — `$~` as a MatchData index receiver (2 REFUSED→PASS)

Item: M3, iteration 832. Frontier item (2): `$~`/`$1`/`$&`. Sized first: the
cheapest shape is the `$~[n]` INDEX READ, which the existing MatchData arms
already translate exactly when the receiver is the SpLM slot from iteration 831.

## Measured constraints

- Crystal's own `$~` is frame-local but RAISES (`NilAssertionError`) when no
  match is defined and cannot be read across frames; Crystal has no user global
  variables. So the slot stays `module SpLM` from iteration 831.
- Ruby's `gsub`/`sub`/`scan` also SET the backref (`"hello".gsub("l", h);
  $~[0]` is `"l"`). Those producers are not recorded into SpLM; landing the read
  without a gate turned `test_sub_gsub_hash_any_values` REFUSED→DIFF. So
  `cr_scan_last_match` records `match_producer_unmodelled` when the program
  calls any of those, and every backref read then stays a named refusal.
- A BARE `$~` (`p $~`, `$~.me`) needs Ruby's `MatchData#inspect` (whose
  named-group omission rule differs from Crystal's) or the Object method
  surface; `test_matchdata_object_method` and `test_poly_regexp_match_at` would
  have become build errors. So only the shape whose direct parent is a `[]` call
  taking this node as its receiver is claimed.

## Change

- The `NK_GlobalVariableReadNode` arm emits `SpLM.get` for `$~` when the parent
  is a `[]` receiver read and no unmodelled producer is present; every other
  `$~` use keeps its `the global variable '$~'` refusal.
- `Regexp.last_match` refuses by name when `match_producer_unmodelled` is set
  (those producers would make the slot stale).
- `cr_scan_last_match` now records both the backref readers and the unmodelled
  producers.

## Result

`test_fused_window_with_index_operands` and `test_matchdata_whole_match`
REFUSED→**PASS**, byte-identical to CRuby (`$~[w(1)]` after `=~`, and
`$~[0]`/`$~[1]`/`$~[2]`). Two recorded REFUSED→BUILDFAIL exposures, both at a
genuine next seam unrelated to the backref:
`test_boxed_start_with_regexp` (`start_with?` with a Regexp argument on a
`Int64 | SpStr` union) and `test_regexp_quoted_named_group` (PCRE2 rejects the
quoted group name `(?<a'b>…)`). Manifest delta is exactly those 4 programs
(1979 → 1983 emitted). No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,749**, DIFF 32, EXITDIFF 2, BUILDFAIL **200**, REFUSED
**7,176** (9,159 programs).
