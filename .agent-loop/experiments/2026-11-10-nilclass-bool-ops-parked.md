# `test_nilclass_bool_ops_conversions` — measured, parked (iteration 14 / 895)

## Hypothesis

The handoff's item: a definite-nil receiver should answer NilClass's
`&`/`|`/`^` (`nil & obj` is false, `nil | obj` and `nil ^ obj` are `!!obj`), so
only the three literal-receiver lines 15–17 of the test fail to build.

## Commands

```sh
bin/spinel --target crystal test/nilclass_bool_ops_conversions.rb -S > /tmp/exp/nb/n.cr
crystal build --release -o /tmp/exp/nb/n.bin /tmp/exp/nb/n.cr   # undefined method '&' for Nil at 1744
ruby test/nilclass_bool_ops_conversions.rb
```

Then a hand-patched copy (`/tmp/exp/nb/m.cr`) with Ruby's answers substituted
for every suspicious line, built and run.

## Result

The program has FIVE independent seams, not one:

1. `x = nil` is pinned in `nilable_locals` ("a local bound to a bare `nil` is
   nilable by construction"), so every receiver use asserts:
   `p(x.not_nil!.to_a())` raises `NilAssertionError`. The `to_a`/`to_h` arm is
   gated on `comp_ntype == TY_NIL`, which a nil-only local is not.
2. `p((case __sp_th0 = x.not_nil!` — the poly `to_h` desugar asserts the same
   local inside its temp, another `NilAssertionError`.
3. `p(x.not_nil!.to_c())` / `p(nil.to_c())` — the backend has no `Complex` model
   at all (grep: only the `Complex` class-constant refusal and the imaginary
   literal refusal). Ruby's `nil.to_c` is `(0+0i)`, so this needs a value.
4. `x & true` … `x.not_nil! & true` — the binop operand arm asserts the
   nil-pinned local, and `Nil#&` does not exist.
5. `p(nil === nil)` — the definite-nil-no-method arm raises NoMethodError,
   while `Object#===` answers `nil === nil` -> true and `nil === 1` -> false
   (and Crystal's own `===` already agrees).

Hand-patching 1–5 (including a throwaway `SpCx` struct printing `(0+0i)`) gives
a byte-identical program, so the shapes are each tractable but the program is a
multi-rung one: a `Complex` value model plus three unrelated nil-receiver arms.

## Conclusion

Parked. Not a bounded singleton: it needs the `Complex` representation (which
no other corpus program asks for) before it can pass, and the remaining three
arms buy nothing on their own. The next item came from the BUILDFAIL survey's
singleton tail (`test_paren_arg_fresh_element_shared`), which measured as a
ONE-seam program.
