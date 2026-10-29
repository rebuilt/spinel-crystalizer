# 2026-10-29 — `String#partition`/`#rpartition` (+2 PASS)

## Probe

Crystal's `partition`/`rpartition` answer the same **values** as CRuby but as a
`Tuple` rather than an `Array`:

| input | CRuby | Crystal |
|---|---|---|
| `"hello123world".rpartition(/\d+/)` | `["hello12", "3", "world"]` | same values (Tuple) |
| `"foo1bar2baz".rpartition(/\d/)` | `["foo1bar", "2", "baz"]` | same |
| `"no digits here".rpartition(/\d+/)` | `["", "", "no digits here"]` | same |
| `"a.b.c".rpartition(".")` / `"abc".rpartition("x")` | `["a.b", ".", "c"]` / `["", "", "abc"]` | same |
| `"a:b:c".partition(":")` | `["a", ":", "b:c"]` | same |
| `[1, 2, 3].partition(&.odd?)` | `[[1, 3], [2]]` | same values (Tuple) |

The Tuple is enough for destructuring and for `p` (the runtime reopens
`Tuple#inspect` to print like Ruby's Array), but **not** for `.inspect` (the
no-argument method is Object's), `puts` (Ruby's `puts` flattens an Array, and
the backend's `sp_puts` takes an Array), or `.class`. A plain allowlist entry
therefore measured 0 PASS, 3 REFUSED→BUILDFAIL and 1 REFUSED→DIFF
(`test_string_rpartition_regex` prints `.inspect`).

## Landed

An arm that emits `recv.partition(...).to_a` / `rpartition(...).to_a`, gated on
a statically-known receiver:

- String/StrBuf receiver with one String or Regexp argument (Ruby raises
  TypeError for any other separator, so those keep the refusal);
- Array receiver with a block and no arguments (`Array#partition`).

`.to_a` restores Ruby's Array for `.inspect`, `puts`, `.class`, indexing and
destructuring alike. A receiver whose class is not statically known keeps the
refusal (the String and Array forms differ).

## Measured

All 31 corpus programs mentioning `partition`/`rpartition`:

| old → new | programs |
|---|---|
| REFUSED → PASS | 2 (`test_string_partition_regex_and_puts`, `test_string_rpartition_regex`) |
| REFUSED → BUILDFAIL | 2 (`test_gc_rooted_builders`, `test_string_rpartition_empty_separator`) |
| anything → worse | 0 |

The two conversions advance past `partition` and stop at unrelated gaps: a
`yield` whose block parameter is `Int32` where the argument is `Int64`, and a
poly `(Int64 | String)` receiver (union dispatch). Manifest: the four programs
above. An early poly refusal was tried and **reverted**: it refused a
baselined-PASS program (`test_share_strings_builtin_fallback_arguments`) that
reaches `partition` on a poly receiver today.

Expected adopted-relative: **PASS 1,092**, DIFF 70, BUILDFAIL 351, REFUSED
6,424.
