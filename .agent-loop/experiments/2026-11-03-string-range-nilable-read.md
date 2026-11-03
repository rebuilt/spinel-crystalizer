# 2026-11-03 — `String#[range]` is the nilable read (1 DIFF→PASS)

## Item

`test_int_min_range_begin` (an `int64` test with a `-2**63` range begin) died
after its first lines:

```
p s[(m..)]          # s = "abcdef", m = -2**63
Unhandled exception: Index out of bounds (IndexError)
```

Ruby answers nil when a String slice's range starts outside `[-len, len]`.

## Measured first (CRuby vs Crystal, same probes)

```
CRuby:                       Crystal String#[]?:
s[-9..]  -> nil              nil
s[9..]   -> nil              nil
s[2..]   -> "cdef"           "cdef"
s[-4..-2]-> "cde"            "cde"
s[2..7]  -> "cdef"           "cdef"
s[-9..-2]-> nil              nil
```

All six agree, while Crystal's `[]` raises. The emitter already widened the
RANGE-index read for ARRAY receivers under `nil_ok`; String receivers were
excluded, so a print-position String slice kept the raising form.

## Landed

The same rule extended to a String receiver (`TY_STRING`/`TY_STRBUF`) with a
Range index under `nil_ok`:

```c
if (g->nil_ok && argc == 1 && (rt == TY_STRING || rt == TY_STRBUF) &&
    (RangeNode || TY_RANGE)) nilable = 1;
```

A nil-intolerant use keeps the raising `[]` as before (the array rule's existing
discipline).

## Measured

Manifest delta is 6 programs; all were re-run through the corpus harness against
the adopted baseline: exactly ONE transition, `test_int_min_range_begin`
**DIFF→PASS** (byte-identical to CRuby), and **0 regressions** — four baselined
PASSes held and `test_string_index_multibyte_offsets` stays DIFF (its own,
unrelated string-faces row). The target's inventory row is owed to the next
adoption.

## Not taken this turn

The two remaining class-rendering DIFFs (`test_class_in_collection`,
`test_root_constant_shadowed_by_module`) were examined first: both need the
BUILTIN-class VALUE surface in a container (a class constant stored in a
Hash/Array literal must become `SpClassName`, and `.class` on a container value
must render the Ruby name), not a render-position rewrite — the parked
`class-display-name` rung, larger than one iteration's measured scope.
