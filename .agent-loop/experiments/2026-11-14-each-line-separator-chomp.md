# 2026-11-14 — String#each_line with a separator argument and `chomp:`

Item: the six programs whose ENTIRE why-set is the single line
`a String#each_line with a separator argument (Crystal's each_line has no
separator form)`: `test/each_line_nil_separator_and_paragraph_chomp`,
`test/each_line_separator_with_chomp`, `test/route_line_nil`,
`test/string_each_line_expr`, `test/string_each_line_separator`,
`test/string_enum_arg_forms`. Re-measured with HEAD's binary: all six confirm
that one line and nothing else (`SPINEL_CRYSTAL_WHYS=1`, sorted-unique why set).

## Question 1 — is `each_line(sep, chomp:)` really the `lines(sep, chomp:)` split?

Iteration 474/916's `sp_rb_lines_split` already carries the measured piece model
(the 1,012-row CRuby matrix of
`2026-11-14-string-lines-separator-block.md`). The only new fact needed is the
BLOCK form's yielded VALUE and the call's answer. Probe
(`/tmp/.../exp/el/p2.rb`, CRuby 4.0.9), printing for each call
`[receiver, sep, chomp, [[piece, piece.equal?(receiver)], ...],
returned.equal?(receiver)]`:

```
["a\nb\n", nil,  false, [["a\nb\n", true]],  true]
["a\nb\n", nil,  true,  [["a\nb\n", true]],  true]
["a\n",   nil,  true,  [["a\n", true]],      true]
["",      nil,  false, [["", true]],         true]
["a\n\nb\n", "", false, [["a\n\n", false], ["b\n", false]],  true]
["a\n\nb\n", "", true,  [["a", false], ["b\n", false]],      true]
["a-b-",  "-",  false, [["a-", false], ["b-", false]],       true]
["a-b-",  "-",  true,  [["a", false], ["b", false]],         true]
["a\nb\n", "\n", true, [["a", false], ["b", false]],         true]
```

Readings:

1. Every shape yields exactly the pieces `lines(sep, chomp:)` answers, so the
   splitter is shared and needs no change.
2. The call ANSWERS THE RECEIVER for every shape (`returned.equal?(receiver)`
   is true everywhere) — which is what `sp_rb_lines_each`/`_each_mut` already
   do, so the value position needs no tap.
3. **The nil separator yields THE RECEIVER ITSELF** — `piece.equal?(receiver)`
   is `true` only in the nil rows. So the nil case must NOT be modelled as a
   copy: `sp_rb_lines_split(s, nil, _)` returns `[s]`, and yielding that would
   hand the block a fresh immutable Crystal String. `test/route_line_nil` is
   exactly this program: `u = +"whole"; u.each_line(nil) { |line| line << "+" }`
   prints `"whole+"` in CRuby (a copy would print `"whole"`).
4. `chomp:` has nothing to drop when the separator is nil (`"a\n"` survives),
   which is what the splitter already does for `sep.nil?`.

## Question 2 — one helper with a run-time nil arm, or a separate gated helper?

Adding `return (yield x; x) if sep.nil?` inside the existing `sp_rb_lines_each`
would force EVERY block reaching it to type its parameter as the union
`SpStr | String` (the nil arm yields the receiver, which for the mutable
representation is an SpStr), breaking a block body that asks a String-only
method. Decision: a NEW gated helper `sp_rb_lines_each_nil(x, &) : it yields x
once and answers x`, chosen when the emitter proves the separator is nil, and a
new `uses_str_lines_nil` flag so only the programs that need it re-emit.
`sp_rb_lines_each`/`_each_mut` keep yielding String pieces.

## Question 3 — which of the six actually reach the new arm?

The gate is the `lines` arm's gate (the separator's KIND must be provably a
String or nil; the `chomp:` value must be a literal), so:

- `test/string_each_line_separator` — `"1-2-3".each_line("-") { }`,
  `.each_line("-").to_a` → claimable.
- `test/string_enum_arg_forms` — `each_line("-")` block + blockless `e.to_a` →
  claimable (Ruby's blockless answer is an Enumerator; the Array spelling agrees
  on `to_a`, exactly as the `lines` arm already accepts).
- `test/string_each_line_expr` — `each_line(chomp: true)` in a USED block
  position → claimable through the `"\n"` default separator.
- `test/route_line_nil` — `each_line(nil)` with a mutating block → claimable
  through the nil helper (the aliasing of question 1).
- `test/each_line_separator_with_chomp` — STAYS refused: `s.each_line(sep,
  chomp: ch)` binds `chomp:` to a parameter (and one site to `[true, nil][0]`).
  A computed chomp is the named refusal the handoff keeps.
- `test/each_line_nil_separator_and_paragraph_chomp` — STAYS refused:
  `s.each_line(maybe(false))` is `String | Nil` and `s.each_line(boxed(nil))` is
  poly, so the separator's KIND is not provable.

Expected measured effect: the emission manifest gains EXACTLY FOUR programs
(the two still-refused ones emit nothing at all), so a four-program subset run
through `scripts/crystal_corpus.sh` is the whole regression proof.

## Measured outcome

Manifest delta is EXACTLY four programs (emitted 2,118 -> 2,122), each a
`-` (refused) line turning into a hash — nothing else in 9,159 re-emitted.
Through the corpus harness: `test_route_line_nil`, `test_string_each_line_expr`
and `test_string_each_line_separator` **PASS**, each built `.cr` separately
diffed byte-for-byte against live CRuby 4.0.9. `test_string_enum_arg_forms`
stepped REFUSED→**BUILDFAIL**, on a seam the why-set could not show: its first
line is `p "aaa".gsub(/a/).to_a`, and Crystal answers

    expected argument #1 to 'String#gsub' to be Hash(Char, _) or NamedTuple(T), not Regex

Ruby's blockless `gsub(/re/)` is an Enumerator over the matches, i.e. the parked
Enumerator-VALUE model. The general lesson: a refused program is never compiled,
so `SPINEL_CRYSTAL_WHYS` cannot report a build error that sits behind a refusal —
`REFUSED → BUILDFAIL` is a normal outcome of lifting a refusal.
