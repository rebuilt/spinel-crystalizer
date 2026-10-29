# 2026-10-29 — Struct rendering and `Struct#display` (+1 PASS)

## The gap

A generated Struct printed through Crystal's default `Object#inspect`:

```
#<Point:0x7a9ff9b45f60 @x=1, @y=2>      (ours)
#<struct Point x=1, y=2>                (CRuby)
```

Ruby's `Struct#inspect`/`#to_s` render `#<struct <Class> member=value, ...>`
with each member through its own `inspect`; Crystal's default includes the
address and the ivar names. Every `p`, `puts`, `to_s` or `inspect` of a struct
was therefore wrong (a latent DIFF for any program that prints one; none of the
currently emitted struct programs print one, so no status moved).

## Landed

- The Struct emitter now generates `inspect(io)`/`to_s(io)` on every generated
  Struct class, in Ruby's spelling with each member's `inspect` (nested values
  included). The nested-class name is printed with `::` for the `A__B` mangling.
- `Kernel#display` (writes the receiver's `to_s` to stdout and answers nil)
  through a gated `sp_display`, for receivers whose `to_s` this backend renders
  faithfully: the non-object kinds, and generated Struct classes (now fixed).
  An arbitrary user object keeps its refusal — Ruby's default `Object#to_s`
  embeds an address that no test can match, and the emitter's own default
  differs.

## Measured

All 402 corpus programs that mention `Struct.new` or call `display`:

| old → new | programs |
|---|---|
| REFUSED → PASS | 1 (`test_struct_display_to_s`) |
| anything → worse | 0 |

Manifest: 39 CHANGED (every emitted struct-using program gains the rendering)
and one NEW-EMIT (`test_struct_display_to_s`). `test_display_user_method`
stays REFUSED (its receivers are user objects with no faithful `to_s`).

Expected adopted-relative: **PASS 1,095**, DIFF 70, BUILDFAIL 351, REFUSED
6,421.
