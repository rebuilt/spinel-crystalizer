# 2026-10-31 — hoisted begin assignments and a live SpStr scan loop (3 PASS)

## Items

1. `test_ivar_nil_guard_reads_slot_not_hold`: `capture` does
   `saved = @out` inside `begin ... ensure; @out = saved; end`. Crystal types a
   local assigned inside `begin` as `T?` in the same begin's `rescue`/`ensure`
   (the assignment might not have run), so `@out = saved` failed
   (`must be (SpStr | String), not (SpStr | String | Nil)`).
2. `test_scan_param_subject_implicit_calls`: the same flow rule makes
   `acc = []` inside the begin nilable in the `rescue` clause
   (`type must be Array(SpStr), not (Array(SpStr) | Nil)`).
3. Once (2) built, it DIFFed: `[["a!", "b!", "c!"], "ABC"]` vs CRuby's
   `[["a!", "B!", "C!"], "ABC"]`. The scan block's `"#@o"` upcases the subject
   in place (same byte length), and Ruby's scan continues on the MODIFIED
   string. Iteration 400's SpStr helper scanned one snapshot, so it kept the
   original later bytes.

## Changes

- `cr_hoistable_assign`: a local assignment whose value cannot raise (literal,
  array/hash literal, ivar/local/constant read) is hoisted out of the protected
  begin body when the body has 2+ statements. `cr_emit_rescue` emits it before
  `begin`, so the rescue/ensure clauses see it non-nil; the begin's value is
  still the last body statement.
- The `sp_scan_ruby_nocap(s : SpStr, ...)` helper is now a live loop: it takes a
  snapshot, matches with `Regex#match(snap, pos)`, yields, checks the byte
  length (Ruby raises `"string modified"` only on a length change -- measured in
  iteration 400), then RE-SNAPSHOTS and resumes at the match end. Equal-length
  in-place mutation is therefore visible to later matches, as in CRuby. A
  zero-length match advances one character (byte-index conversion), so `//`
  still yields one entry per position.

## Result

Manifest delta 30 programs, all PASS after the change:

- the two targets BUILDFAIL→**PASS**;
- `test_ensure_runs_on_return` BUILDFAIL→**PASS** (hoisting);
- every scan-family program that already PASSed stays PASS, including the
  length-change raise cases and the new equal-length-mutation case;
- `test_begin_value_body_local`, `test_begin_while_locals_not_volatile`,
  `test_empty_hash_key_context`, `test_loop_header_cache_return` and
  `test_sort_mixed_type_raises` were PASS and stay PASS (hoisting changed their
  emission only).

No baselined PASS changed status; no new DIFF. Agent gate green; ledger
agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,341**, BUILDFAIL 348, REFUSED 7,363.
