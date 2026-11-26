# 2026-11-26 (iteration 92) — `Integer.sqrt` is Ruby's exact `isqrt`

## Item

Item A (the M3 frontier). Re-screened all 92 baseline BUILDFAIL rows at HEAD
through the corpus harness (`/tmp/screen92`, 88 real build errors + 4 PASS):
the largest first-error cluster is still the parked 2-program `Hash(…)#[]=`
value-kind pair, everything else a singleton. The chosen singleton is a pure
SPELLING gap: `test/builtin_class_const_call_skips_class_method.rb` fails with

    Error: undefined method 'sqrt' for Int.class
     1920 | puts(Int.sqrt(17_i64))

Crystal's `Int` has no square root, so the call cannot build.

## Hypothesis

`Integer.sqrt(n)` can be translated to a helper with no value-model change, and
`Math.sqrt(n).to_i64` is NOT that translation.

## Probe 1 — is the double good enough? (disproved)

CRuby 4.0.9: `Integer.sqrt(2**31 * 2**31 - 1)` is `2147483647`;
`Math.sqrt(2**31 * 2**31 - 1).to_i` is `2147483648` — one HIGH. So the double is
only a starting point and needs an exact correction step.

## Probe 2 — CRuby's answer surface (the table the helper reproduces)

| call | answer |
| --- | --- |
| `Integer.sqrt(0/1/3/4/15/16/17/99/100)` | `0 1 1 2 3 4 4 9 10` |
| `Integer.sqrt(2**31 * 2**31 - 1)` | `2147483646` |
| `Integer.sqrt(2**31 * 2**31)` | `2147483647` |
| `Integer.sqrt(3037000499**2)` | `3037000499` |
| `Integer.sqrt(2**63 - 1)` | `3037000499` |
| `Integer.sqrt(9.9)` / `(3.0)` / `(-0.5)` / `(0.0)` / `(25.0)` | `3 1 0 0 5` (truncate first) |
| `Integer.sqrt(-1)` | `Math::DomainError: Numerical argument is out of domain - "isqrt"` |
| `Integer.sqrt(-4.0)` | same `Math::DomainError` |
| `Integer.sqrt(Float::INFINITY)` | `FloatDomainError: Infinity` |
| `Integer.sqrt(Float::NAN)` | `FloatDomainError: NaN` |
| `Integer.sqrt(-Float::INFINITY)` | `FloatDomainError: -Infinity` |
| `Integer.sqrt("x")` | `TypeError: no implicit conversion of String into Integer` |

## Probe 3 — the helper (`/tmp/exp/isqrt/probe.cr`)

    def sp_int_sqrt(n : Int) : Int64
      ni = n.to_i64
      raise SpNamedError.new("Math::DomainError", …) if ni < 0
      r = Math.sqrt(ni.to_f64).to_i64
      while (r + 1) <= ni // (r + 1)   # DIVISION, so no multiply leaves Int64
        r += 1
      end
      while r > 0 && r > ni // r
        r -= 1
      end
      r
    end

    def sp_int_sqrt(f : Float) : Int64
      raise … unless f.finite?          # FloatDomainError, Ruby's text
      sp_int_sqrt(f.to_i64)
    end

Byte-identical to CRuby over all 23 probed rows (`ruby probe.rb` vs
`./probe.bin`, zero diff), including the three `FloatDomainError` texts and the
`Math::DomainError` text. The correction loops use `//` deliberately: `r * r`
overflows `Int64` for `n` near `2**63 - 1`, `n // r` cannot.

## Decisions

- Only a `TY_INT` or `TY_FLOAT` argument is claimed. Every other kind needs
  Ruby's `to_int` coercion protocol (row in the table above), which is not
  modelled; those keep today's spelling and today's build error. `TY_BIGINT`
  is out for the same reason — an `Int64` slot cannot hold the answer.
- The receiver gate is the emitter's own `cr_is_builtin_class_name(g,
  "Integer")`, which is 0 exactly when the program declares a class of that
  name, so a program `class Integer` keeps its own `sqrt`. A
  `comp_class_index(g->c, "Integer") < 0` guard was measured first and left the
  arm DEAD (the target still emitted `Int.sqrt`) — do not use it here.
- Both raises go through the gated `SpNamedError` (`uses_named_error`), because
  the prelude's `class FloatDomainError < RangeError` belongs to the
  int-conversion block and cannot be assumed to be emitted.
- Crystal rejects a trailing `while` MODIFIER for a multi-statement body, so the
  loops are explicit `while … end` pairs.
- Known ceiling (parked, not new): a Float argument with `|f| >= 2**63` answers
  Crystal's `OverflowError` from `to_i64` where Ruby answers a Bignum root. The
  analyzer types such a call `TY_INT`, and this is the loop's standing 64-bit
  ceiling.

## Result

- `test/builtin_class_const_call_skips_class_method` BUILDFAIL→**PASS**, output
  byte-identical to CRuby (`registry main`, `[0, 2, 4]`, `{:x=>2}`, `abcd`, `4`,
  `file.rb`, `dir/file.rb`, `[:z, :z]`).
- Emission manifest regenerated: delta is EXACTLY that one program's hash; the
  emitted/refused counts are unchanged at 2,423 / 6,736. Nine other corpus
  programs mention `Integer.sqrt` and all are REFUSED on an earlier obstacle, so
  none moves.

## Process notes (for the next turn)

- A phantom subset list cost a false "6 regressions" reading: five names in the
  hand-typed `/tmp/subset92.txt` are NOT files in `test/` and not corpus rows
  (`crystal_corpus.sh` reports REFUSED for a file it cannot read). Always build
  the list from the results file:
  `awk '$1=="BUILDFAIL"{print $2}' <run>/results.txt | sed 's/^test_/test\//; s/$/.rb/'`.
- Mid-turn, the working tree was restored to HEAD once with no `git` command of
  mine (the source's edits AND the experiment note written earlier in the turn
  were gone; `git stash list` held only an unrelated 2026-11-23 stash). The
  change was re-applied from the experiment's own text. Cheap protection: check
  `git diff --stat` immediately before every build, and write the experiment note
  BEFORE the edits, not after.
