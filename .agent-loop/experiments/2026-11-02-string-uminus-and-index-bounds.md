# 2026-11-02 — Ruby's unary minus on a String (and the index bound it hid)

Iteration 488. Frontier item: the first of the three `String#dup` exposures left
by iteration 487 — Ruby's unary minus on a String (`test_string_mutation_plus`,
BUILDFAIL).

## Hypothesis

`-@` on a String is emitted as Crystal's unary minus (`-(recv)`), which no
String type has, so the program is a build error. Ruby's `String#-@` answers a
FROZEN, deduplicated copy whose bytes equal the receiver's. The backend already
models `String` as immutable (literals are frozen in the parser's model), so
returning the operand itself is value-identical; the frozen bit and the dedup
identity are not modelled (`freeze`/`frozen?`/`dedup` keep their refusals). A
mutable `SpStr` operand must NOT hand back the buffer (Ruby answers a frozen
copy), so it spells the immutable `String` copy.

## Measurements

    bin/spinel --target crystal test/string_mutation_plus.rb -S   # before
    Error: undefined method '-' for String            # at p(-("minus"))

Three programs carry that build error at the adopted baseline
(`20261102-063120`): `test_string_mutation_plus` (String receiver — the item),
`test_sort_by_with_index_offset` (receiver typed `Int32 | String`, a union
dispatch seam) and `test_step_boxed_operands` (the `-` is inside Crystal's
`Steppable`, not the emitter). Only the first is a String `-@`.

With the `-@` piece alone the program BUILT and nearly matched — and exposed a
SECOND, previously hidden seam: the two `oob[i] = "x"` lines printed nothing.
`SpStr#[]=` slices with Crystal's clamping (`s[0, 5]` of a 3-char string is the
whole string), so an out-of-range store silently appended instead of raising
Ruby's `IndexError: index 5 out of string`. Ruby's rule (probed): an integer
index in `[-size, size]` is legal (`i == size` appends), anything else raises
and names the ORIGINAL index. So landing `-@` alone would have turned the
BUILDFAIL into a fresh DIFF, which the contract forbids — the exact shape
iteration 460 reverted.

## Change

1. `-@` on a `TY_STRING` receiver emits the operand in parentheses; on a
   `TY_STRBUF` receiver it emits `(recv).to_s` (the immutable copy). A
   program-defined `-@` (`cr_user_method_ok`) keeps the old spelling, which
   calls the emitted `def -`. Numeric/poly receivers are untouched.
2. A mutable-String store with a single INTEGER index routes through a gated
   `sp_mut_aset(s : SpStr, i : Int, v)`:
   `raise IndexError.new("index #{i} out of string") if i > sz || i < -sz`, then
   `s[i] = v.to_s` and answer `v` (Ruby's `[]=` answers the assigned value). A
   Range/String/Regexp index keeps its own `SpStr#[]=` overload. The helper is
   appended only when used (`uses_mut_aset`), so the unconditional runtime is
   untouched (BLOCKERS: a runtime edit re-emits every program).

## Result

`test/string_mutation_plus` emits, builds and matches CRuby byte-for-byte on
all 19 lines (`IndexError: index 5 out of string`, `index -4 out of string`
included).

Manifest delta is exactly four programs: the target plus the three baselined
PASSes that also store through an integer index on a mutable String
(`test_string_alias_accessor_read`, `test_string_index_assign_forms`,
`test_string_index_assign_through_container`). The targeted corpus subset of
those four reports **4 PASS** (3 held, 1 gained), no new DIFF.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those four rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,432**, DIFF **90**, BUILDFAIL **319**, REFUSED
**7,316**.

## Dead ends / not chased

- `test_sort_by_with_index_offset` (`-i` on an `Int32 | String` block
  parameter) needs a runtime `-@` dispatch over the union, not a String rule.
- `test_step_boxed_operands` fails inside Crystal's `Steppable` (`step - step`
  on `Int64 | String`), a boxed-numeric seam.
- The `dedup`/`freeze`/`frozen?` programs still refuse by name, so identity and
  the frozen bit are deliberately not modelled.
