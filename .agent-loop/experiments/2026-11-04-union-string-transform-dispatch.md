# Per-kind String transforms on a union receiver: three gate variants measured, all reverted

Date: 2026-11-04 (iteration 670) — no source change.

## Goal

The frontier's item (1) is the boxed/kind dispatch model. The cheapest concrete
sub-piece is a zero-argument String transform (`strip`, `lstrip`, `rstrip`,
`upcase`, `downcase`, `capitalize`) on a poly/union receiver: the emitted raw
call build-fails when one arm is `Int64`, and Ruby raises `NoMethodError` on
that arm. A runtime `case` needs no member list:

```crystal
def sp_str1_any(x, name : String)
  case x
  when String then sp_str1_s(x, name)
  when SpStr  then SpStr.new(sp_str1_s(x.to_s, name))
  else raise NoMethodError.new("undefined method '#{name}' for an instance of #{x.class}")
  end
end
```

(probed standalone: the runtime `case` compiles and dispatches correctly even
when the static type has neither arm).

## Three gates measured

1. **Poly/unknown/union** (`srt == TY_POLY || TY_UNKNOWN || cr_value_emitted_union`):
   20 programs moved; `test_poly_dispatch_mutated_string` **PASS→DIFF** and
   `test_toplevel_def_private_on_object` **PASS→DIFF**. Reverted.
2. **Union, or poly-with-SpStr** (`cr_value_emitted_union || (poly && cr_value_may_spstr)`):
   5 programs moved; `test_poly_dispatch_mutated_string` still **PASS→DIFF**.
   Reverted.
3. **Union only** (`cr_value_emitted_union`): 3 programs moved, **no transition
   at all** (2 PASS held, 1 BUILDFAIL stayed). Neutral. Reverted.

Conclusion: the poly gates are unsafe because a widened/SpValue receiver's own
runtime method surface (the `sp_box_send`/`SpValue` string arm) is what answers
these names today, and routing it to a raise regresses a baselined PASS; the
union-only gate is safe but buys nothing because the corpus's union shapes are
already answered arm-by-arm by Crystal's own static union dispatch when every
arm has the method. The durable fix remains the per-kind dispatch over the
emitted union's MEMBER LIST (a `case` arm per member, not just the boolean
`cr_value_emitted_union`), because only then can a rewrite prove the String arm
exists and keep the other arms' own spellings.

## State

Tree at HEAD (`0dafc6e74`), gate green, manifest regenerated to the unchanged
emission. Counts unchanged: **PASS 1,579 expected / DIFF 32 / BUILDFAIL 278 /
REFUSED 7,268**.
