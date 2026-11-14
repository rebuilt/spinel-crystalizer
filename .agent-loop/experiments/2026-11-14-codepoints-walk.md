# 2026-11-14 — String#codepoints / #each_codepoint (the codepoint walk)

Item from `STATE.md ## NEXT`: three programs whose whole `why` set is that one
name (`test/gc_str_arg_rooted`, `test/each_codepoint_widened_receiver`,
`test/string_codepoints_block`), and a fourth the handoff did not name
(`test/each_codepoint_block`, 7 sites, all codepoints/each_codepoint).

## Hypotheses to settle, and the probes that settled them

**H1 — Crystal's `codepoints` element type is wrong for Ruby, and its
`==` does not save us.** Probe (`exp/cr1.cr`):

    p "héllo".codepoints.to_a            # => [104, 233, 108, 108, 111]
    p([97, 98] of Int32 == [97, 98] of Int64)

DISPROVED as stated: the comparison answers **true** (Crystal's `Array#==`
does compare across numeric element types), so an Array comparison alone would
not have forced Int64. Int64 is still required for the OTHER two shapes:
`keep << bytes_array` beside `keep << codepoints_array` (one slot, one element
type) and `sum`/arithmetic on the yielded value. Conclusion kept: the walk
answers `Array(Int64)`, never the native `Array(Int32)`.

**H2 — Crystal's walk is NUL-safe and reads the whole buffer.** Probe
(`exp/cr1.cr`):

    p "\0a".codepoints.to_a     # => [0, 97]
    p "a\0b".codepoints.to_a    # => [97, 0, 98]
    m = IO::Memory.new; m << "a\0b"; p m.to_s.codepoints.to_a   # => [97, 0, 98]

CONFIRMED. `String#codepoints` decodes over the byte length (not a
NUL-terminated read) and `IO::Memory#to_s` — what `SpStr#to_s` returns — keeps
the whole buffer, so a NUL is a codepoint on both receivers without a
`sp_str_setbyte`-style manual walk.

**H3 — a `break` inside the block stops the walk and abandons the call, as
Ruby's does, even though the `yield` sits inside the helper's own inner block.**
Probe (`exp/brk.cr`), the exact helper shape plus did_you_mean's `prefix`:

    def sp_cp_iter(s : String, &)
      s.codepoints.each { |c| yield c.to_i64 }
      s
    end
    sp_cp_iter(word) { |c| ((c == others[i]? && i < 4) ? (i += 1) : break); nil }

Answers `3` for `prefix("martha", "marhta")` — CRuby's answer — and
`sp_cp_iter("a\0b") { }.class` is `String` with the receiver as the value.
CONFIRMED, so the block form needs no self-returning-iterator flag dance: the
helper answers the receiver and a `break` behaves.

**H4 — a local named `out` cannot be emitted.** Writing the probe as
`out = [] of Int64` then `p out` fails with
`Error: unexpected token: "res"` — `out` is a Crystal KEYWORD, and the error
surfaces on the NEXT line. Any probe (or emitted name) using `out` is a trap.
Recorded because `test/string_codepoints_block.rb` writes `out = []`.

**H5 — the blockless `each_codepoint` needs no chain gate for `to_a`.** With the
chain gate replaced by `1` (a temporary patch, reverted), the emission for

    p "abc".each_codepoint.to_a
    p "abc".each_codepoint.with_index(1).to_a

is exactly one call each:

    p(sp_codepoints("abc").to_a())
    p(sp_codepoints("abc").each_with_index((1_i64).to_i32).map(&.to_a).to_a)

so claiming it is not a double-emission. WHY the gate was still needed: the
node-table `"parent"` REF is **not** a general AST back-link — for the `to_a`
node it reads `-1` (measured with a temporary `SPINEL_CP_DEBUG` print), so a
parent test must use the real parent map (`g->parent`, falling back to
`an_parent_map(g->nt)`, the idiom at codegen_crystal.c:34015). The gate keeps
`p str.each_codepoint` (Ruby prints an `Enumerator`, the Array answer would not)
refused while `.to_a` / `.with_index(1).to_a` translate.

**H6 — `test/gc_str_arg_rooted` is not my seam.** It builds to

    Error: expected argument '#1' to 'Array(Array(Int64))#<<' to be
           Array(Int64), not Array(UInt8)

Minimal reproducer WITHOUT any codepoint (`exp/by1.rb`):

    keep = []
    2.times { |i| keep << "ab#{i}".bytes }

reproduces it identically at HEAD's emitter. So a definite String's `.bytes`
emits Crystal's `Array(UInt8)` where the analyzer types the slot as an Integer
array — a pre-existing emitter seam, and the named blocker of that program.
155 corpus programs mention `.bytes`; the carrier rung is its own item.

## Result of the rung

Manifest delta exactly 4 programs (2,112 → 2,115 emitted). All four run through
the corpus harness: `test_each_codepoint_block` and
`test_each_codepoint_widened_receiver` REFUSED→PASS (both byte-identical to
live CRuby 4.0.9 by hand too), `test_each_codepoint_with_index_boxed` holds
PASS (it re-emitted: the widened-receiver arm now covers `codepoints` too), and
`test_gc_str_arg_rooted` REFUSED→BUILDFAIL at H6's seam.

`test/string_codepoints_block` keeps its refusal — on `b`, exactly as predicted
from the binary-string byte/char model (its 7 `codepoints` sites are gone; a
refusal that fires first had been hiding that name, so the "sole obstacle"
reading was one layer shallow, as the handoff warned).
