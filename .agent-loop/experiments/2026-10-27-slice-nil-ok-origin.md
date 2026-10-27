# 2026-10-27 — where the `[]?` form really comes from (slice, third measurement)

Follow-up to `2026-10-27-slice-nil-tolerance.md`. The mapping was re-applied a
third time with `nilable = (g->nil_ok || was_slice)`, plus a debug print in
`cr_emit_index_call`.

## Measurement

```sh
SP_DEBUG_SLICE=1 bin/spinel --target crystal /tmp/m.rb -S 2>&1 >/dev/null | grep DBG
# DBG slice argc=1 nil_ok=0
```

Inside `p a.slice(4..).nil?`, `g->nil_ok` is **0** at the slice call — so the
`nilable` rule can never fire for it, and forcing `was_slice` did not change the
emitted form. The earlier observation that `a[4..].nil?` emits `a[(4..)]?` is
explained by the CONSTANT-ARRAY out-of-range rule (`cr_const_array_len` +
`cr_index_upper_bound`), not by `nil_ok`: that rule emits `]?` for a statically
out-of-range index whatever the context.

The plain-range case `cr_index_upper_bound(argv[0])` has no Range handling, so a
statically-past-the-end Range (`4..`) is not seen as out of range.

## Consequence

`slice` → `[]` cannot be fixed by the nil-tolerance name set (the earlier plan);
the next attempt should extend the CONST-ARRAY out-of-range rule to a Range
index whose start is at or past the length (emitting `[]?`), then re-run the 22
slice programs.

Third application reverted (it also turned two REFUSED programs into
BUILDFAIL). Tree at `3ba0125f3`; fast gate green; no counts change.
