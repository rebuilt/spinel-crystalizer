# 2026-10-31 — String#scan on the mutable-String representation (13+2 BUILDFAIL→PASS)

## Hypothesis

The largest first-error cluster in the run `20261031-174500` survey is
`expected argument #1 to 'sp_scan_ruby' to be String, not SpStr` (8 programs),
and the next is `undefined method 'scan' for Int64 (compile-time type is
(Int64 | SpStr))` (5 programs). Both are the same seam: `String#scan` was
translated only when the analyzer typed the receiver `TY_STRING`, and the
runtime helper's only parameter type is `String`. A program whose subject is a
Ruby-mutable String (the `+`/`String.new` marker) emits `SpStr`, and a subject
read out of a mixed literal emits `Int64 | SpStr`.

The block form has a second requirement visible in the tests: Ruby's match
Strings are mutable, so a block doing `m << "!"` and pushing `m` into an
accumulator must keep the mutation. The existing union-yielding helper yields
immutable Crystal Strings, which is why the tests' accumulator pins
`Array(String)` and cannot build even after the receiver type is fixed.

## Commands

```sh
bash scripts/crystal_corpus.sh /tmp/bf_list.txt /tmp/opencode/bfrun 8   # 363 BUILDFAILs
bash scripts/crystal_buildfail_survey.sh /tmp/opencode/bfrun
# patched the emitted .cr by hand first:
#   sp_scan_ruby(s, /./) -> sp_scan_ruby_nocap(s, /./)
#   helper yields SpStr.new(m[0].not_nil!) and checks bytesize after each yield
crystal build --release b.cr
```

## Findings

- **Receiver type.** Adding `SpStr` overloads alone is not enough: the block
  parameter is inferred from the yield, so the entry must be an `SpStr` for
  `m << "!"` to mutate. That makes `acc << m` fail against the old
  `acc : Array(String)` pin.
- **Entry mutability.** Yield `SpStr.new(match_string)` in the block form. A
  pre-emission scan that marks the scan block's first parameter as an SpStr
  local (`cr_scan_scan_blocks`) makes the empty-array pin see the push as an
  SpStr push (`cr_pushed_spstr`) and spell `Array(SpStr)` — the hand-patched
  .cr confirmed the push then typechecks.
- **Ruby's `"string modified"` check is byte-length based.** Measured in CRuby
  4.0.6: growing or shrinking the subject raises, while an equal-length
  replacement (`s[0] = "X"`) or a mutate-and-restore (`s << "z"; s.chop!`)
  does not. The SpStr helper snapshots the subject, scans the snapshot, and
  raises `RuntimeError.new("string modified")` after a yield when
  `s.bytesize` changed. A `break` in the block returns before the check, as in
  Ruby.
- **Receiver dispatch.** 8 programs have a `TY_STRING` receiver (arm fires,
  wrong type); 5 have a local whose emitted type is `Int64 | SpStr`
  (`[t,1].first`, `[u,t,1][i]`, `cond ? 1 : t`). The arm now also fires when
  the receiver is a maybe-SpStr local (`cr_read_may_spstr`) or, for the
  conditional shape only, a local whose write is an if/unless with an SpStr
  arm (`cr_scan_recv_may_spstr` + `cr_flow_may_spstr`, deliberately not folded
  into `cr_value_may_spstr` — doing that changed two unrelated programs and
  exposed one as a new DIFF). An `Int64` overload of the helper raises
  `NoMethodError` (never reached by these tests, where the first element is
  always the SpStr) and pulls in the already-existing conditional
  `NoMethodError` class.
- **No-capture narrowing.** The block form takes the new helper only for a
  literal regex with zero capture groups (`cr_regex_ncaps`, which tracks
  escapes/classes and returns "unknown" for unmodelled `(?...)` forms), so the
  entry is unambiguously the whole match. A string pattern, an interpolated
  regex, or any capture keeps the union helper.

## Result

Changed manifest programs: 21. Targeted run over exactly those:

- 13 BUILDFAIL→**PASS**: `scan_pattern_rebinds_subject`,
  `_stmt`, `scan_poly_subject_alias`, `scan_subject_alias_conditional_break`,
  `_alias_in_block`, `_alias_made_in_block`, `_array_alias_mutated_in_block`,
  `_conditional_alias_changed`, `_cycle_alias_changed`, `_held_by_array`,
  `_helper_in_block`, `_itself_alias_changed`, `_two_strings_one_changed`.
- 1 BUILDFAIL→**PASS**: `test_issue_2912` (a scan block whose accumulator is
  pinned from the SpStr push).
- 1 REFUSED→**PASS**: `test_string_scan_block_kept_mutation`.
- 6 REFUSED→**BUILDFAIL** exposures: `scan_call_subject_mutated_in_block`,
  `scan_ivar_subject_mutated_in_block`, `scan_param_subject_append_variable`,
  `scan_param_subject_grow_and_clear`, `scan_paren_subject_kept_match`,
  `scan_subject_exception_to_s`. The receiver now translates, and each stops on
  a distinct downstream shape (a `SpStr | String` user-parameter append, a
  `sp_box` of an SpStr into a boxed array, `RuntimeError.new(s)` with an SpStr
  argument). These are follow-ups, not new silent divergences.

No baselined PASS changed status (none of the 21 was PASS before), and no new
DIFF. `crystal_agent_gate.sh` green; difference ledger agree=107 refuse=19
diverge=2 (unchanged).

## Conclusion

Land it. Expected at HEAD: **PASS 1,329**, BUILDFAIL 355, REFUSED 7,368. The
six exposures are the next small clusters (each a distinct one-program rung).
