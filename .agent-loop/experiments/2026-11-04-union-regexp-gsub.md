# A Regexp pattern in the union String-transform dispatch

Iteration 653 (2026-11-04), M3 item: the BUILDFAIL row `test_poly_gsub_str_arm`
(and a bonus REFUSED→PASS).

## Hypothesis

`v = entry[:stream]` reads a poly-valued hash, so the analyzer's value types
the union `Int64 | String`; `v.gsub(/[^a-z]/, "_")` therefore has no single
Crystal `gsub`. Iteration 640's `sp_strx_any` arm already dispatches
`sub`/`gsub`/`tr`/`squeeze`/`delete_prefix` on a poly/union receiver, but it
rejected any non-plain-String argument, and the Regexp pattern kept the raw
call. Crystal's `String#sub/#gsub(pattern : Regex, replacement : String)`
expands the same `\1`-style backreferences Ruby's replacement text does, so the
pattern can go through the same helper.

## Commands and probes

```
bin/spinel --target crystal test/poly_gsub_str_arm.rb -S > g.cr   # emitted v.gsub(/…/, "_") raw
crystal build --release -o g.bin g.cr                             # "undefined method 'gsub' for Int64"
```

## Change

- The arm's argument check accepts a `TY_REGEX` argument in position 0 for the
  two-argument `sub`/`gsub` form only (a one-argument `sub`/`gsub` would be
  Ruby's Enumerator form, and a Regexp as the REPLACEMENT is a Ruby TypeError);
  every other argument stays plain `TY_STRING`, and a mutable SpStr keeps its
  own path.
- `sp_strx_any` gains the matching `a : Regex` overloads (a String receiver
  calls Crystal's `sub`/`gsub`; anything else raises Ruby's NoMethodError, the
  same fallback the String overloads already use).

## Result

Manifest delta is exactly 4 programs: `test_poly_gsub_str_arm`
**BUILDFAIL→PASS** and `test_poly_sub_regexp_user_method_name`
**REFUSED→PASS**, plus two baselined PASSes whose helper block gained the two
overloads (`test_poly_recv_str_transform_class_method`,
`test_poly_recv_string_shortcut_beside_class_method`) — both re-run PASS. The
targeted 4-program corpus run reports 4 PASS, **0 regressions**, no new DIFF.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD
**PASS 1,561 / DIFF 37 / BUILDFAIL 285 / REFUSED 7,274**.
