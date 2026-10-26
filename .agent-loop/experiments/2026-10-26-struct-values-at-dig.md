# 2026-10-26 — Struct `values_at`, `dig`, and unknown-member NameError

- Date: 2026-10-26 (driver iteration 4 / loop 45)
- Survey cluster: `undefined method 'values_at' for S` (2 programs), starting at
  `test_struct_member_dynamic_key`.
- Hypothesis: the Struct feature surface is emitted per class; `values_at` and
  `dig` are missing, and the unknown-member class is wrong.

## Evidence

Ruby's Struct surface, read from the test expectations:

```
s.values_at        -> []                          (no args)
s.values_at(:b)    -> TypeError (non-Integer)     (no implicit conversion)
s.dig(:zz)         -> nil                         (missing member is nil)
s.dig(5)           -> nil                         (out of range is nil)
s[:zz]             -> NameError                   ([] raises on a bad NAME)
s[9]               -> IndexError                  ([] raises on a bad index)
```

The emitted struct class has `[]`/`[]=` for Symbol/String/Int64 and already
raises IndexError for an unknown member *name*, where Ruby raises NameError.
Crystal has neither `NameError` nor a struct `values_at`/`dig`.

## Change

- Struct `[]`/`[]=`'s unknown-member arms raise a runtime
  `class NameError < Exception` (appended once per program; Crystal has none),
  set whenever a struct's index methods are emitted.
- `s.values_at` (no args) emits `([] of SpValue)`; a Symbol/String argument list
  emits `raise TypeError` (reusing the conditional `class TypeError`).
- `s.dig(key)` emits the bracketed member read with a bare `rescue nil`, so a
  missing/out-of-range member answers nil as Ruby's dig does.

## Result

- `test_struct_member_dynamic_key` BUILDFAIL → **PASS**
- `test_struct_dig_missing_key` BUILDFAIL → **PASS** (bonus)
- 36-program manifest subset (all struct/boxed users): 14 PASS, 2 DIFF, 20
  BUILDFAIL. The only transitions are those two gains; the 12 baselined PASSes
  in the subset stay PASS (an earlier revision that only set the NameError flag
  in the `dig` arm regressed three of them — fixed by setting it when the
  struct index methods themselves are emitted).

## Follow-up

`test_struct_dig` (nested dig with several keys) stays BUILDFAIL; the
`values_at(Integer/Range)` forms keep their native path.
