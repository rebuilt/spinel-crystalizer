# M3: `+`/`-`/`*` on a polymorphism raise Ruby's class (2026-11-11, iteration 908)

Item: `test/poly_arithmetic_invalid_raises` (baseline BUILDFAIL). Its `.expected`
is twelve `NoMethodError` lines (nil, true, :token and a Hash against
`+`/`-`/`*`), two `TypeError` lines (`1 + "x"`, `1.5 + "x"`) and `-1` (a
block-local that starts nil, so `accumulator - 0` raises and the surrounding
rescue assigns -1).

## Measured first (no source change)

```
bin/spinel --target crystal test/poly_arithmetic_invalid_raises.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
# Error: undefined method '-' for Bool (compile-time type is
#   (Bool | Hash(String, Int64) | Symbol | Nil))
```

The emission already routes `+` through `sp_add_any` and `*` through
`sp_mul_any`, but `-` had no arm at all (a raw operator on a Crystal union),
and `sp_add_any`'s GENERIC arm raised `TypeError` for every receiver, where
Ruby answers `NoMethodError` when the receiver's KIND has no such operator.

Hypothesis: one shared predicate ("does this kind have the operator?") plus the
existing per-kind TypeError texts answers all three spellings, and `-` needs a
`sp_sub_any` helper mirroring `sp_add_any`.

## Hand-patched the emitted program

Added `sp_sub_any` (Int/Float/Array arms + generic) and replaced the two raw
`-` sites, and rewrote `sp_add_any`'s generic arm through one `sp_binop_bad`:

```
crystal build --release -o patched.bin prog_patched.cr
./patched.bin > got.out; ruby test/poly_arithmetic_invalid_raises.rb > ref.out
diff -u ref.out got.out   # identical
diff ref.out test/poly_arithmetic_invalid_raises.rb.expected   # identical
```

Conclusion: the shape is exactly the shared predicate. Landed:

- `sp_binop_recv_name` / `sp_binop_arg_name` / `sp_binop_knows` /
  `sp_binop_bad`, emitted only when the `+` or `-` helper is used;
  `sp_binop_knows` says Int/Float/String/SpStr/Array have `+`, Int/Float/Array
  have `-`, and every other kind (nil, Bool, Symbol, Hash, a user class) has
  neither — that is where the NoMethodError comes from.
- `sp_add_any`'s generic arm delegates to `sp_binop_bad("+", x, y)`.
- A new `uses_sub_any` arm for `-` on a POLY/union receiver, spelled with the
  same guards as the `+`/`*` arms (no program-defined `-`, operand not
  nil/array/hash), and `sp_sub_any` (numeric difference, Array difference).
- `class NoMethodError` is requested by the `+` arm too, because its generic
  arm can now raise it.

`*` was left alone: `sp_mul_any`'s generic arm already answers NoMethodError,
which is right for nil/Bool/Symbol/Hash, so touching it would be a second rung
without a corpus gain (the `"a" * "x"` TypeError text stays a recorded latent
gap).

## Measurement

Manifest delta 58 programs (every program that emits `sp_add_any`, plus the
target). Those 58 were re-run through the corpus harness:

```
50 PASS / 8 BUILDFAIL, 0 regressions, 0 new DIFF
transitions: test_poly_arithmetic_invalid_raises BUILDFAIL -> PASS
             test_struct_each_with_index_blockless REFUSED -> PASS (a stale
             baseline row: iteration 883 landed that gain after the adopted run)
```

The eight remaining BUILDFAILs are unchanged rows in the same set. Gate green
(inventory 32 rows, ledger agree=109 refuse=18 diverge=2).

Counts at HEAD: **PASS 1,827 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 150 /
REFUSED 7,150**.
