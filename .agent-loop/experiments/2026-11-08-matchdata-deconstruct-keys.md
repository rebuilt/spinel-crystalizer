# 2026-11-08 — MatchData#deconstruct_keys for a literal pattern

The sibling iteration 819 parked: `test_matchdata_deconstruct_keys_type`
(BUILDFAIL, `undefined method 'deconstruct_keys' for Regex::MatchData`).
Crystal's `MatchData#deconstruct_keys` does not exist, and (measured at 819) a
helper cannot spell Symbol keys at run time because Crystal has no
`String#to_sym`.

## Hypothesis

The pattern is a literal (`"ab".match(/(?<a>a)/)` stored in a local), so the
emitter can know the named groups at compile time and emit one `when :a` arm per
group — the only way to produce Symbols.

## Measured Ruby semantics (CRuby 4.0.9)

```
m = "a".match(/(?<a>a)(?<b>b)?/)
m.deconstruct_keys(nil)        # {a: "a", b: nil}   (all named groups, nil when absent)
m.deconstruct_keys([:b])       # {b: nil}
m.deconstruct_keys([:a, :b])   # {a: "a", b: nil}
m.deconstruct_keys([:b, :a])   # {b: nil, a: "a"}  (keys order preserved)
m.deconstruct_keys([:a, :a])   # {}                (a name asked twice)
m.deconstruct_keys([:a, :c])   # {}                (a name not in the pattern)
m.deconstruct_keys(["a"])      # TypeError         (elements must be Symbols)
m.deconstruct_keys(1)          # TypeError         (the argument must be an Array)
```

The `{}` answers are observable: Ruby takes each requested name out of a
working copy, so a miss — including the second sighting of a repeated name —
answers an EMPTY hash, not the entries collected so far.

## Commands

```sh
bin/spinel --target crystal test/matchdata_deconstruct_keys_type.rb -S > p.cr
crystal build --release -o p.bin p.cr
ruby test/matchdata_deconstruct_keys_type.rb > ref.out; ./p.bin > got.out
diff -u ref.out got.out
```

A first helper that merely filtered (returning the collected entries) answered
`{a: "a"}` where CRuby answers `{}` for `[:a, :b]`; the delete-based rule fixed
it and the diff is empty.

## Change

- `cr_regex_named_groups` (beside `cr_regex_ncaps`) extracts a literal pattern's
  named groups (`(?<name>` and `(?'name'`, skipping escapes, character classes
  and lookbehinds); it answers 0 for an unmodelled construct, and the call then
  keeps its previous path.
- `cr_match_regex_literal` finds the pattern behind a MatchData receiver (a
  `match`/`match?` call with a regexp-literal argument, or a local whose single
  write is one).
- `cr_mddk_register` shares one helper per distinct group set (up to 8).
  `cr_emit_call_special` routes `deconstruct_keys` on a `TY_MATCHDATA` receiver
  through `sp_mddk_<n>`; a computed pattern or a pattern with no named groups
  keeps its old path.
- The helper: `nil` keys → every group as a Symbol; an Array → per key a
  `case` arm that takes the name out of a working `named_captures` copy and
  answers `{}` on any miss; TypeError for a non-Array argument or a non-Symbol
  element. `class TypeError` is appended once when this or the Struct rung
  emitted a body (Crystal has no TypeError).

## Result

`test_matchdata_deconstruct_keys_type` BUILDFAIL→PASS, byte-identical to CRuby.
Manifest delta is exactly that one program; a 6-program MatchData/pattern subset
reported it as the only transition. No PASS regression, no new DIFF.

## Residual

A *computed* pattern (`re = Regexp.new(...); s.match(re).deconstruct_keys(...)`)
keeps its BUILDFAIL: without a static group list no Symbol can be produced.
The emitted helper also treats a pattern with no named groups as unhandled
(Ruby answers `{}` for every form), which is a named-path gap, not a wrong
answer.
