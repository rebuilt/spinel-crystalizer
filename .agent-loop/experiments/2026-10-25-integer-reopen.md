# 2026-10-25 — reopening `Integer` must reopen Crystal's `Int`

- Date: 2026-10-25 (iteration 35)
- Corpus key / file: `test_builtins_integer_digits_reopen` (DIFF, core-semantics)
- Hypothesis: the program's `class Integer; def digits; end` reopen is emitted as
  a fresh class and never consulted by a poly Integer receiver.
- Cheapest discriminating test: emit/build/diff the target, then probe a
  `struct Int` reopen in Crystal.

## Evidence

Emitted:

```crystal
class Integer
  def digits(base : Int64 = 10_i64)
    [9_i64, 9_i64]
  end
end
...
p1 = wrap(5_i64)
p1.digits   # [5] -- Crystal's stdlib Int#digits, not the reopen
```

`class Integer` is an unrelated class; the receiver is a native `Int64`, so the
reopen is invisible. Probe:

```crystal
struct Int
  def digits(base : Int64 = 10_i64)
    [9_i64, 9_i64]
  end
end
p 5_i64.digits   # [9, 9]
```

Redefining a stdlib method inside a `struct Int` reopen overrides it.

## Change

`cr_emit_class`'s header: when the class is a reopen of Ruby `Integer`, emit
`struct Int` instead of `class Integer`. Nothing else changes (no ivars, no
superclass in the builtin reopen).

## Result

- Target: DIFF → **PASS** (`[9, 9]`).
- Manifest changed for exactly two programs: the target and
  `test_yield_receiver_builtin_reopened` (baselined BUILDFAIL, re-run: stays
  BUILDFAIL).
- 2-file subset: 1 PASS, 1 BUILDFAIL (unchanged).

## Follow-up

Other builtin reopens (`String`, `Float`, `Symbol`, ...) still emit a fresh class
with the Ruby name; the same mapping could be extended, one type at a time,
when a corpus program needs it.
