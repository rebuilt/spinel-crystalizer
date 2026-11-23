# 2026-11-23 — the assigned SpStr comparison rung, and the seam behind it

## Assigned item (driver HANDOFF, iteration 25)

Give the mutable String `SpStr` Ruby's String comparison operators
(`<`, `<=`, `>`, `>=`), target `test/srange_step_enum_roots.rb` (BUILDFAIL).

## Experiment 1 — reproduce

```
bin/spinel --target crystal test/srange_step_enum_roots.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
```

```
In .../crystal-1.19.1-lib/crystal/range.cr:589:23
 589 | if @current > end_value || (@current == end_value && @range.exclusive?)
Error: undefined method '>' for SpStr
```

Confirmed. `(a.."e")` with `a = SpStr.new("a")` is `Range(SpStr, String)` and
Crystal's `Range::Step` compares successive values.

## Experiment 2 — the four comparisons are NOT enough (hypothesis DISPROVED)

Hand-patched the emitted file, adding `<`, `<=`, `>`, `>=` for `SpStr`/`String`
overloads. The build moves one line deeper:

```
In .../crystal-1.19.1-lib/crystal/range.cr:605:31
 605 | @current = @current.succ
Error: undefined method 'succ' for SpStr
```

So `Range#step` walks `succ`, and `SpStr` has only the BANG (`succ!`, which
answers `self`). The rung is FIVE methods, not four: the four comparisons plus
`succ : SpStr` (`SpStr.new(@io.to_s.succ)`).

## Experiment 3 — with those five, the target's NEXT seam

Adding all five and rebuilding reaches the program's *other* construct:

```
prog.cr:1886: `("abc" * 3_i64).gsub("b")`
Error: expected argument #1 to 'String#gsub' to be Hash(Char, _) or NamedTuple(T), not String
```

Ruby's blockless `String#gsub(pattern)` is an Enumerator over the matches;
Crystal's `gsub` requires a block or a replacement, for BOTH the String and the
Regex pattern form. So `test_srange_step_enum_roots` is MULTI-SEAM: it needs the
SpStr rung **and** the blockless-`gsub` Enumerator. Landing the comparison rung
alone moves it from one BUILDFAIL to another and buys **0 PASS**.

Corpus sizing (`grep -l 'for SpStr' <run>/logs/*.build`): exactly **1** of the 87
surviving BUILDFAILs has an SpStr error, so the comparison rung has no other
member to pay for it this turn. PARKED, with the two measured pieces above as its
unblock.

## Experiment 4 — the blockless `gsub` rung, chosen instead

CRuby probe (`ruby -e`) — the semantics the rung must reproduce:

```
"a1b2".gsub(/\d/).to_a      => ["1", "2"]      # matched strings, in order
"abc".gsub("(b)").to_a      => []              # a String pattern is literal
"abc".gsub(/(b)/).to_a      => ["b"]           # NOT a MatchData
"abc".gsub(/(b)(c)?/).to_a  => ["bc"]          # the FULL match, not the groups
"aXbX".gsub("X").to_a       => ["X", "X"]
"abc".sub(/b/).to_a         => ArgumentError: wrong number of arguments
```

So: claim `gsub` only (Ruby's blockless `sub` is an arity error), one argument,
a definite `TY_STRING` receiver, and a `Regex`/`String` pattern; the answer is
the list of full matches.

The three corpus programs whose build error names `gsub`:
`test_string_enum_arg_forms` (blockless, 2 lines — this rung is its ONLY seam),
`test_splat_gsub_runtime_length` (a SPLAT `gsub(*args(n))` plus a blockless
`gsub!` — a different, larger shape), and `test_srange_step_enum_roots`
(the target above, at this seam after its SpStr seam).

Hand-patched `test_string_enum_arg_forms` with the runtime's own materialized
Enumerator (`Enumerator(<array>)`, `src/crystal_runtime.h:322`, the same value
the `each_slice`/`chunk`/blockless-pair rungs emit):

```crystal
Enumerator.new(([] of String).tap { |ms| "aaa".gsub(/a/) { |m| ms << m; m } })
```

`crystal build --release` succeeds and the run is **byte-identical to CRuby**
(all five lines). Chosen: a gated `sp_gsub_enum(s : String, pat : Regex | String)`
overload pair doing exactly that, so the receiver is evaluated once and the
matches come from the same `gsub` Ruby would run.
