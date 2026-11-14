# 2026-11-14 — the definite-String mutator rung: which names are bounded?

## Hypotheses

H1 (the handoff's): the in-place String mutators that are the SOLE obstacle
(`strip!` 6, `slice!` 5, `setbyte` 5, `upcase!` 3, `scrub!` 3) reach iteration
815's `clear`-on-a-literal gate — a String-literal receiver, or a local whose
only write is one — so extending that gate lands the names cheaply.

H2: `scrub!` needs no gate work at all: the receivers are already DEFINITE
mutable `SpStr`s and the name simply has no translation.

## Method

Re-derived the sole-obstacle NAME histogram on the current HEAD (the previous
survey predates iterations 5–7 and `crystal_obstacle_survey.sh` normalizes every
quoted name to `X`):

    grep -l "is not in the Crystal subset" <run>/logs/*.emit   # 1,096 programs
    -> map stems to paths through <run>/list.txt
    -> re-emit each with SPINEL_CRYSTAL_WHYS=1 (8 jobs)
    -> keep programs whose ENTIRE why set is ONE method name   # 383 programs

Script: /tmp/nix-shell.arlqqm/survey_names.sh, data:
/tmp/nix-shell.arlqqm/sole_names.tsv. Top of the histogram: `proc` 40,
`method` 39, `Rational` 31, `class` 23, `Complex` 18, `ffi_func` 14,
`lambda` 10, `define_method` 10 (all PARKED models), then `strip!` 6, `lazy` 6,
`instance_exec` 6, `b` 6, `slice!` 5, `setbyte` 5, `include` 4, `encoding` 4
(the rung landed; these are the four measured leftovers), `class_eval` 4,
`upcase!` 3, `scrub!` 3 …

## Result: H1 is FALSE for four of the five names

Per-program read of the 22 mutator-shaped sole-obstacle files:

| name | sole | receiver shape | verdict |
|---|---|---|---|
| `strip!` | 6 | 5 are `a = " x , y ".split(","); a.each { |s| s.strip! }` — the mutation must be visible THROUGH the array; 1 is the same through `shift`. | parked immutable-String ELEMENT model, not the literal gate |
| `upcase!` | 3 | all `scan_param_subject_*`: `t` is a method PARAMETER called with `+"abc"` and the scan block calls a program method / re-binds `acc`. The header comment says "the two String representations refused this program". | deliberate refusal, parked |
| `slice!` | 5 | 3 are `Array#slice!` with a hoisted/boxed or Range index (`ints.slice!((churn; 5..7))`, `a.slice!(pick(n))`); 1 is `slice!(range)` on an IVAR and a mixed-literal element; 1 is a fresh-literal `String.new` receiver with a zero-length slice. | not one gate; Array#slice! is a different seam |
| `setbyte` | 5 | receivers are `"ab".dup` + `"x"+"y"` (the `dup` half ALREADY works), `Array.new(5,0).pack("C*")`, `"\0" * 4`, and a reader over those. Needs "a fresh String from a builtin call is mutable" — the mutable-String VALUE model. | parked value model |
| `scrub!` | 3 | `h = +"x\xffy"`, `s = +"a\xffb"`, `a = [+"c\xffd"]; a[0]…`, `@s = +"q\xffr"` (DEFINITE SpStr), plus `f = "fine".freeze` / `g = "a\xffb".freeze` (PROVEN frozen), plus a non-frozen literal local. | **H2: the receivers are already definite; only the TRANSLATION is missing** |

So `scrub!` is the only bounded name in the bucket: three programs, one new
helper, no new receiver gate, and the frozen receiver is answered exactly (Ruby
raises only when the scrub CHANGES the text).

## The translation probe (Ruby vs Crystal, byte-for-byte)

`String#scrub!` replaces each invalid byte sequence with the argument, or with
U+FFFD when no argument is given, and answers the RECEIVER (never nil; and it
does NOT raise when there was nothing to replace, even when frozen).

Twelve malformed byte shapes × four replacements (`"?"`, `""`, `"ab"`, none),
CRuby 4.0.9 vs Crystal 1.21 `String#scrub`: **every row agrees**, including the
default U+FFFD and the multi-invalid-byte grouping (`[97,192,128,98]` -> two
replacements, `[240,159,141,137,255]` -> the valid 4-byte char survives):

    ruby    /tmp/nix-shell.arlqqm/exp/cmp2.rb
    crystal /tmp/nix-shell.arlqqm/exp/cmp2.cr   # String.new(Bytes[…]) then scrub

Frozen answers (CRuby):

    "a\xffb".freeze.scrub!   -> FrozenError: can't modify frozen String: "a\xFFb"
    "abc".freeze.scrub!      -> "abc"        (no change, no error)
    "abc".freeze.scrub!("?") -> "abc"
    +"ok".scrub!.equal?(+"ok"…) -> the receiver itself, always

## Conclusion

Land `String#scrub!` (0 or 1 String argument) for two receiver kinds:

1. a DEFINITE mutable `SpStr` — a gated `sp_str_scrub_bang` that scrubs the
   text and rewrites the buffer only when it changed, answering the receiver;
2. a receiver `cr_recv_is_frozen_string` PROVES frozen (an inline
   `<string>.freeze` or a local whose only write is one) — a distinct-named
   `sp_str_scrub_bang_frz` that answers the receiver when the scrub is a no-op
   and raises Ruby's `FrozenError` text otherwise (a frozen String can never
   be mutated, so the copy answer is exact).

Every other receiver (a plain immutable Crystal String whose frozen state is
unproven) KEEPS the named refusal: rewriting it in place is the parked
immutable-String mutator model, and answering a copy there would hide the
mutation from other names of the same object.

Expected: `test/scrub_bang_alias` and `test/scrub_bang_in_place` gain;
`test/issue_3338_scrub_bang_frozen_clean` keeps its refusal on the non-frozen
literal local `s3 = "abc\x80def"` (a mutable String the model cannot rewrite).
