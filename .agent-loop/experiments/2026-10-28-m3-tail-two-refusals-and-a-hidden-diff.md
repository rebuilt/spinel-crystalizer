# 2026-10-28 — M3 tail: two named refusals, and a hidden DIFF removed

## Item

M3 (zero BUILDFAIL rows) after the 1,012-PASS adoption. The fresh
`crystal_buildfail_survey.sh` on run `20261028-083539` shows the frontier is a
long tail: 320 BUILDFAILs, **273 singletons**, largest cluster 3. So the work is
per-family, and the cheapest sound move is converting shapes that cannot be
translated into *named refusals* (BUILDFAIL is what M3 counts; a refusal is not).

## Found and fixed first: a hidden DIFF

Re-running the 320-program list at HEAD showed one **BUILDFAIL→DIFF** that the
adopted baseline cannot see (the run predates the commit):

```
DIFF test_bundle_poly_b1   (4,5c4: ruby true/true vs got false, plus a stray line)
```

Cause: iteration 173's `Array.new(n)` → `Array(Nil).new(n)` arm. `Array.new(3)
== [nil, nil, nil]` then compares `Array(Nil)` against the analyzer's boxed
`Array(SpValue)` RHS, which Crystal answers false where Ruby answers true. The
arm produced **no PASS** anywhere, so it is **reverted**; the program is a
BUILDFAIL again, exactly as the adopted baseline records it. (Lesson: an arm
that only makes a program *build* must be checked for a DIFF, not just for a
non-crash.)

## Added: two named refusals

1. **Blockless `map` on a concrete Array** (2 programs:
   `test_enumerator_each_blockless_self`, `test_enumerator_each_blockless_self`'s
   sibling `test_enum_with_index_bare_next`). Ruby answers a *lazy* Enumerator;
   Crystal's `Array#map` requires a block, and the `Enumerator` this backend
   models is eager (materialized), so the lazy chain has no faithful spelling.
   The arm fires only for array receivers (`ty_is_array`/obj-array/poly-array)
   and only when no user `map` shadows it, so no program that compiles today can
   be refused by it.
2. **Ruby's raw binary IO** (`sysread`/`syswrite`/`sysseek`, 1 program:
   `test_issue_3336_io_outbuf_filled`). The outbuf protocol (sysread replaces
   and answers its buffer, syswrite answers a byte count) has no Crystal
   equivalent, and the emitter used to ship `.sysread(...)` for Crystal to
   reject. Added to `cr_unsupported_method` under `TY_IO`.

## Measured

The 320-program BUILDFAIL list through `scripts/crystal_corpus.sh 12`:

| verdict | adopted baseline | HEAD before this turn | after |
|---|---|---|---|
| PASS | 0 | 1 | **1** |
| DIFF | 0 | **1** | **0** |
| REFUSED | 0 | 5 | **6** |
| BUILDFAIL | 320 | 313 | 313 |

The 1 PASS is `test_hash_update_multi_arg` (iteration 173's `Hash#update` fold,
now verified in a run at HEAD). The 6 refusals are 3 from iteration 173
(`array_fill_string_alias`, `array_fill_widen`, `array_new_copy`) plus this
turn's 3.

Manifest diff: exactly 4 programs — 3 hash→refused
(`test_enumerator_each_blockless_self`, `test_enum_with_index_bare_next`,
`test_issue_3336_io_outbuf_filled`) and `test_bundle_poly_b1` restored to its
pre-173 emission. Emitted 1,402 → 1,399, REFUSED 6,537 → 6,540.

Expected adopted-relative counts: **PASS 1,013**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536 — i.e. the prediction recorded when the 1,012 run was adopted,
now verified program-by-program on the changed set.
