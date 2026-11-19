# 2026-11-19 — the statement-position String/Range `[]=` on a `String | SpStr` receiver (phase n5e)

**Hypothesis** (carried from n5d): the 2-argument `[]=` arm sends a String or
Range key through `sp_mut_aset` **only in value position** ("the statement form
keeps the native spelling"), so a statement

```ruby
c.name["el"] = "IP"        # c.name is the reader over a `String | SpStr` ivar
```

emits `c.name()["el"] = "IP"` and dies in `crystal build` with
`undefined method '[]=' for String (compile-time type is (SpStr | String))`.
n5d put the four `s : String | SpStr` arms on the helper, so the emitter site is
the whole rung; in statement position the answer is discarded.

## Change

`src/codegen_crystal.c`, the 2-argument `[]=` arm: the String/Range-key
condition becomes

```c
(kt == TY_STRING || kt == TY_RANGE) &&
(g->cur_ctx.value || !(cr_read_is_spstr(g, recv) || cr_value_is_spstr(g, recv)))
```

i.e. value position keeps `sp_mut_aset` as it was, and the statement form takes
it too **unless** the receiver is a definite mutable `SpStr`, which keeps the
native `recv[key] = v`.

## Probes (`/tmp/opencode/exp/n5e`)

| program | before | after |
| --- | --- | --- |
| `p1.rb` `c.name["el"] = "IP"` | `c.name()["el"] = "IP"` → BUILDFAIL | `sp_mut_aset(c.name(), "el", "IP")` → builds, byte-identical to CRuby (`aIPz`) |
| `p2.rb` `f.n[(0..1)] = "XX"` | `f.n()[(0_i64..1_i64)] = "XX"` → BUILDFAIL | `sp_mut_aset(f.n(), (0_i64..1_i64), "XX")` → builds, byte-identical (`aXXbXXc`) |
| `p4.rb` `s = +"abc"; s["b"] = "X"` | `s["b"] = "X"` | `s["b"] = "X"` (unchanged — definite handle) → PASS `aXc` |

## Sizing (this decides what landed)

`bash scripts/crystal_emission_manifest.sh generate` with the new binary over all
9,159 programs: **the manifest diff is EMPTY — 0 changed programs.** The same is
true with the definite-`SpStr` gate removed (`cr_ctx_stmt()` only), so the gate
buys nothing on the corpus and is kept only because it costs nothing and leaves
the definite handle's spelling untouched. `bin/spinel` rebuilt from the
pre-change source (`/tmp/opencode/exp/n5e/spinel.head`) emits identical text
too: **this shape appears nowhere in the corpus.** The fix is therefore latent —
it stops the emitter producing Crystal that cannot compile — and the durable
guard is a new ledger case, not a corpus PASS:

    expect_agree "mutable_string_statement_index_write"

(`led2.rb`: the two union statement shapes plus the definite-handle statement,
`aIPz` / `aXXbXXc` / `aXc`). Ledger: **agree 128 → 129**, refuse 16, diverge 0.
`scripts/crystal_reject_test.sh` PASS, `crystal_diff_inventory.sh` clean at 32
rows, whole gate green.

## Why the corpus program with this shape still does not move

`test/string_index_assign_through_reader.rb` contains the statement form, but it
is REFUSED one seam earlier and never reaches the arm:

    spinel: test/string_index_assign_through_reader.rb:36: cannot translate:
    method '[]=' on a String is not available (Crystal's String is immutable
    and has no []=)

Line 36 is `[P.new, Q.new].each { |o| o.label[0] = "T" }` — the receiver is an
array-element/POLY read, not a `String | SpStr` slot. `uni3.rb` (a poly local)
and `uni4.rb` (a union-parameter receiver) reproduce the same refusal for both
`[]=` and `<<`: **the named gap is a call whose receiver is a POLY/unknown read**,
the parked per-member runtime `case` (BLOCKERS: the emitted union's MEMBER
LIST). That, not this arm, is what keeps the program refused; its other five
lines are all shapes n5d/n5e now cover.
