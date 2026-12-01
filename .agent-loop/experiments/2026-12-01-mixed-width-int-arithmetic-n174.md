# n174 — mixed-width integer arithmetic (Crystal operators take the receiver's width)

## Hypothesis

Crystal's integer operators do NOT promote: the RESULT takes the receiver's
width and the argument is converted with an overflow check. Spinel maps every
Ruby Integer to `Int64` (literals are emitted `_i64`, every slot is `Int64`),
but the builtin readers Crystal answers as `Int32` — `String/Array/Hash#size`
and friends — reach the operator as an `Int32` receiver, so

```ruby
m = -9223372036854775807 - 1
h.fetch("z") { |k| k.size + m }    # Ruby: -9223372036854775807
```

becomes `k.size() + m` and raises `Arithmetic overflow` in Crystal. This is the
seam n173 measured (it blocked the read-only `Hash.new(default)` local).

Measured (Crystal 1.19.1):

```crystal
x = 1 + 2_i64 ; typeof(x)          # => Int32
p 1_i32 + Int64::MIN               # => Arithmetic overflow
p Int64::MIN + 1_i32               # => -9223372036854775807 (Int64 receiver)
p "ab".size + 3000000000_i64       # => Arithmetic overflow
```

## Fix

At the arithmetic-operator emission (`cr_emit_binop_call`'s generic infix tail),
when the RECEIVER is an expression the emitter spells as a Crystal `Int32`,
append `.to_i64` to it, so the operation runs in `Int64` (Crystal takes the
receiver's width). The predicate `cr_expr_emits_i32` claims only a call the
emitter spells NATIVELY:

- `size`/`length`/`bytesize`/`count` with no block, a CONCRETE builtin receiver
  kind (String, Strbuf, an array, a Hash) and no program-defined same name;
- `.to_i32` (zero args);
- through parentheses and a local whose only write is one of those (depth-bound).

`Range#size` is excluded (the emitter spells `sp_range_size`), as are
poly/union receivers (`sp_len_any`) and any block form.

## Measurement

`bash scripts/crystal_emission_manifest.sh check` (the authoritative blast
radius): **42 programs changed**, 0 new emits, 0 now-refused. Of those 35 are
baselined PASS, 5 BUILDFAIL, 1 DIFF (`test_tail_iter_receiver_more`, the parked
nil-extension row) and 1 REFUSED (`test_env_fetch_default_value`, which n171
already turned PASS after the adopted run). All 42 re-ran through
`scripts/crystal_corpus.sh` on one clean build:

```
--- status counts ---
BUILDFAIL   5
DIFF        1
PASS        36
```

`test_env_fetch_default_value: REFUSED -> PASS` is the only status difference
against `test/crystal_corpus_baseline.txt`, and it is n171's gain (the baseline
is still the iteration-24 adoption). **Every baselined PASS held; 0 regressions,
0 new DIFF, 0 exposures.**

Reproducer (the shape n173 measured):

```ruby
m = -9223372036854775807 - 1
h = {}
def f(s, m) = s.fetch("z") { |k| k.size + m }
p f(h, m)             # CRuby: -9223372036854775807
```

Before: `k.size() + m` → `Arithmetic overflow`. After: `k.size().to_i64 + m`
→ byte-identical to CRuby 4.0.9.

Also widened, through the local-single-write trace (`n = s.size; n + big`) and
through parentheses, and `sp_str_ord` already answers Int64.

## Residual (measured, not fixed)

A COMPOUND assignment on a local bound to an Int32 reader still overflows,
because Crystal infers the local's width from its declaration:

```ruby
big = -9223372036854775807 - 1
n = "hello".size
n += big        # emitted `n += big`; Int32 += Int64 -> Arithmetic overflow
```

`p8.rb` in `/tmp/exp/n174` reproduces it. Converting the WRITE (`n =
s.size.to_i64`) would fix it, but a local's type is shared by every assignment
in its scope, so one converted use beside an unconverted declaration makes the
local a `Int32 | Int64` union and breaks later arithmetic; the write itself has
to carry the conversion. That is a separate (wider) rung: it re-emits every
program that binds a size-family result to a local, so it was left out of this
turn on purpose. The direct-operand and local-read shapes are fixed.

## Conclusion

The width seam n173 measured is closed for the direct-operand, parenthesised and
single-write-local shapes; the residual is the compound-assignment write.
The parked `Hash.new(default)` read-only local (`test/hash_fetch_block_int_min`,
its wedge branch and `sp_hash_fetch(SpDefaultHash)` overload spelled in
`2026-12-01-hash-new-default-read-only-local-n173.md`) can now be re-landed on
top: its blocker `s.fetch("z") { |k| k.size + m }` emits and answers CRuby.

