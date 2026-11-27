# n130 — Ruby's unary `~` on an Integer (2 sole-obstacle refusals)

Date: 2026-11-26 (iteration 104). Tree at `2914a5f61` (n129).

## How the item was found

The BUILDFAIL screen is already measured (83 live rows, largest cluster the
parked 2-program `Hash(…)#[]=` SpStr pair), so per Item A step 2 the turn
screened the REFUSED frontier for a *spelling* gap instead: all 9,159 corpus
programs were filtered to the 303 that mention an operator/numeric name
(`~`, `.pow(`, `.digits(`, `.fdiv(`, `.remainder(`, `*bits?`), and every one was
re-emitted at HEAD with `SPINEL_CRYSTAL_WHYS=1` and grouped by its **distinct**
reasons (a program whose whole reason set is one reason is a fix that clears it
outright). Sole-obstacle counts (largest first): `$~` 3, `rescue TypeError` 3,
**`pow` 3**, poly ivar 3, `RegexpError` 2, `NoMethodError` 2, `union` 2,
`names` 2, **`~` 2**, `ffi_func` 2, back-reference 2, 64-bit overflow 2,
masgn non-local 2, and 20 singletons.

* `pow` (3): every one of `integer_pow_negative_unit{,_huge_exponent}.rb` and
  `integer_pow_zero_negative_literal.rb` asks for a **negative exponent**, whose
  answer is a Rational (`2.pow(-1) => (1/2)`, `.class => Rational`) — the parked
  Rational/completion rung, not a spelling gap. Left.
* `~` (2): `test/call_op_write_def_writer_call_recv.rb` (`reg.value &= ~bit`)
  and `test/symbol_to_proc_unary_op.rb` (`[1, 2, 3].map(&:~)`). A pure spelling
  gap. **This is the item.**

## Probe 1 — Ruby's `~` surface vs Crystal's (both measured)

```
~5 => -6                     ~(-1) => 0                ~0 => -1
~(2**62) => -4611686018427387905                        (Crystal Int64: same)
~(1<<63) => -9223372036854775809   (Bignum: the program refuses 64-bit literals)
~1.5  !! NoMethodError: undefined method '~' for an instance of Float
~"s"  !! NoMethodError: undefined method '~' for an instance of String
~nil  !! NoMethodError: undefined method '~' for nil
~true !! NoMethodError: undefined method '~' for true
~(2/3r) !! NoMethodError: ... for an instance of Rational
~$~   => #<MatchData "ab" 1:"a" 2:"b">   (a MatchData has NO `~` in Ruby 4.0)
~custom (a class that defines `~`) => 42
```

Crystal 1.21 answers `-6 / 0 / -1 / -4611686018427387905` for the same Int64
inputs and defines `~` on `Int` (`a[0].~` compiles too). So **`~` is Integer-only
in Ruby 4.0** (MatchData#~ was removed) and Crystal's Int64 `~` is bit-exact
Ruby's. The emitter has no `~` arm at all, and `~` is not in
`cr_builtin_ok`, so `cr_emit_call_inner`'s allowlist gate names it:
`method '~' is not in the Crystal subset`.

## Discriminating decision

Claim the arm only where both languages agree and the spelling is exact: a
zero-argument `~` whose receiver is `TY_INT`/`TY_BIGINT`, with no user-defined
`~` on the receiver's class and no literal-bodied `~` on a reopened
`Integer`/`Float` (n644's lifted-helper family). A Float/String/nil/poly/boxed
receiver keeps today's named refusal — Ruby's answer there is a `NoMethodError`
the backend does not model, and Crystal would be a build error, which would be
an exposure, not progress.

## The change (exact text)

`src/codegen_crystal.c`, in `cr_emit_call_special`, immediately after the
unary `-@` / `+@` arm (which ends `buf_printf(b, "%c(", name[0]); ...`).
Old: nothing exists. New:

```c
  /* Ruby's `~` is Integer's bit complement, and Crystal spells the same call
     on Int64 bit-for-bit (probed: ~5 -6, ~(-1) 0, ~0 -1, ~(2**62) exactly
     Ruby's). Ruby 4.0 defines `~` on NO other kind -- Float, String, nil, true,
     Rational and even MatchData answer NoMethodError, the `~$~` idiom of Ruby
     <=3 gone -- so every other receiver keeps the named refusal rather than
     becoming a Crystal build error. A program-defined `~` (a class's own, or a
     literal-bodied one on a reopened Integer, whose helper the call must reach)
     is not claimed either. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "~")) {
    TyKind rt = comp_ntype(g->c, recv);
    if ((rt == TY_INT || rt == TY_BIGINT) &&
        !cr_user_method_ok(g, "~", rt, 0) &&
        cr_reopen_literal_method(g, "~", NULL) < 0) {
      buf_puts(b, "(~(");
      cr_emit_expr(g, recv, b);
      buf_puts(b, "))");
      return 1;
    }
  }
```

## Result

Landed. `make bin/spinel` rc=0; both candidates now emit (`unsupported=0`) and
the emission-manifest delta is **exactly those two programs** (each went from
the refused `-` row to a hash), so the blast radius is exactly the frontier
screen suggested.

Targeted corpus run over the two (`/tmp/exp/n130/two`, jobs 2):

| program | before (baseline) | after |
|---|---|---|
| `test_symbol_to_proc_unary_op` | REFUSED (`a unary operator Crystal cannot express`) | **PASS** |
| `test_call_op_write_def_writer_call_recv` | REFUSED (same reason) | **DIFF** |

The DIFF is one printed line and its cause is *not* the `~`: line 37 is
`x = (regs[1].value += 200)` in VALUE position. Ruby's compound assignment
answers the COMPUTED operand (1 + 200 = 201) and hands that to the writer, which
stores `201 & 0x7f` = 73; Crystal's assignment expression answers what the
writer's last expression evaluates to, so the emitter's
`(__t = recv; __t.value = (__t.value + 200))` sequence answers 73. The other
twelve lines agree. Measured cause of the missing wrapper: the two existing
setter-value arms fire only when `call_is_setter_assign` marks the node AND the
receiver is a pure read, but the analyzer lowers `recv.attr op= v` into a plain
`value=` call whose receiver it has already bound into a `__cow_*` temp, so
neither condition holds for an operator-write lowering. That is one small,
separate rung (answer the temp-bound computed value); the DIFF is inventoried
under a new `setter-value` family until it lands.

Net for this step: **+1 PASS, +1 DIFF, 0 regressions** — the second program is
still forward, from a program that emitted nothing at all to one that builds,
runs and differs on a single value-position rule.

## Measured on the way, for the next turn (family-A probe, `/tmp/exp/n130`)

A 59-row Integer/bit/`chr`/radix in-situ probe (the real emitter, each call in
`begin/rescue`) against CRuby 4.0.9, 34 rows surviving to a build:

* **`Integer#to_s(base)` error text**: CRuby `ArgumentError: invalid radix 37`
  (also for bases 0 and 1); the emitted Crystal answers `Invalid base 37`.
  Same class, different text — a cheap latent-divergence rung, blast radius =
  programs with a two-argument `to_s`. `to_i(base)` already matches Ruby's text.
* **`String#inspect` depends on the string's ENCODING in Ruby and on nothing in
  Crystal**: `5.chr` (US-ASCII) inspects `"\x05"`, the UTF-8 literal `"\x05"`
  inspects `"\u0005"` — and the emitted program answers `\u0005` for BOTH, i.e.
  it matches Ruby's UTF-8 rule exactly and differs only for a US-ASCII /
  ASCII-8BIT value (bytes 0-6, 14-26, 28-31, 127; bytes >= 0x80 already agree
  because Crystal escapes invalid UTF-8 as `\xNN`). 25 of the 70 grid rows
  differ, all of them from `Integer#chr`'s binary/ASCII value. Reproducing it
  needs a per-value ENCODING fact — the value model, parked.
* **Two BUILDFAIL spellings** (no corpus program hits them today):
  `1234.ceil(1.5)` → `expected argument #2 to 'sp_int_ceil' to be Int64, not
  Float64` (Ruby reads ndigits through `to_int`, so it answers 1234), and
  `-7.div(2.0)` → `undefined method 'div' for Int64` (n-`div` arm claims only the
  all-Integer pair and the fall-through emits Crystal's non-existent `div`).
* `2 ** -1` answers `(1/2)` in Ruby and NaN in Crystal (the same Rational rung
  as `pow`); `(-8) ** (1.0/3)` answers a Complex (parked).
* `digits`, `pow`, `fdiv`, `remainder` are named refusals (honest today);
  `digits`/`pow` need the Rational model, `fdiv` a Float answer, `remainder`
  Ruby's truncated `%`.
