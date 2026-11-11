# Iteration 899: a nilable sub/gsub argument, and the Int-enumerator rung

## Part A — `test_int_step_blockless_enumerator` is a multi-seam rung (parked)

The HANDOFF predicted an analyzer union whose `upto` dispatch reaches a String
arm. That is not what happens: Crystal monomorphizes the unannotated identity
helper `def box(v); v; end`, so `box("a")` is a `String`, and the error is
simply **Crystal's `String` has no `upto`** (`crystal eval 'p "a".upto("c")'`
is the same error). The program then needs a first-class, RE-ITERABLE,
labelled `Enumerator` model for the Integer iterators.

Measurement: hand-patched the emitted `.cr` through five seams and then ran it
against the expected file. Patches applied (each individually needed):

1. `box("a").upto(...)` — String#upto does not exist in Crystal, so the two
   labelled values were replaced by literals.
2. `t.peek` on `4.times` — `undefined method 'peek' for
   Int::TimesIterator(Int64)` (Ruby's Enumerator#peek).
3. `0.times.first` — the emitter's `take(1)[0]?` does not compile: `take` is
   not on `Iterator` at all (`3.times.take(1)` is the same error); `first(1)`
   exists but answers a lazy `FirstIterator`, so `.to_a` is needed too.
4. `5.times.select.with_index { }` — Crystal's `each_with_index` on an
   `Iterator` demands a block; the emitter's materialization has to happen
   before the pairing.
5. `3.upto(10**9).take(2)` — the `take` seam again.

With those hand-patches the program BUILDS, and the diff then shows the real
blocker: ~half the lines are wrong because a Crystal `Iterator` is
SINGLE-USE and unlabelled. `t.map{...}` drains it, so the next `t.to_a` is
`[]`; `p 7.downto(1)` prints `#<Int::DowntoIterator(...)>` instead of
`#<Enumerator: 7:downto(1)>`; `e.size` after two `next` calls answers 1 where
Ruby answers 3; `1.upto(Float::INFINITY)` prints `[1, 2, 3]` where Ruby prints
"Infinity" for the size; `zip`/`each_slice` over those values answer the
iterator object.

Conclusion: one rung, not one seam — it needs an `SpIntEnum` value (the source
`n`/`lo`/`hi` kept, so every read re-creates the iterator) with Ruby's label,
`next`/`peek`/`rewind`, `size` (3 for `7.downto(5)` after consumption, Infinity
for an endless limit), and the Integer iterators' `first`/`take`. Parked in
BLOCKERS.md; no source change from this part.

## Part B — `test_issue_3198`: BUILDFAIL→PASS (landed)

```
Error: expected argument #1 to 'String#sub' to be String, not (String | Nil)
```

`class Config; attr_accessor :name; end` gives `@name : String?` and
`def name; @name; end`, so `config.name()` is emitted `String?` and neither
`String#sub` nor `String#gsub` has an overload for it. Ruby raises `TypeError`
at exactly that call, so the emitter routes a definite-String receiver's
two-argument sub/gsub through a new gated helper:

```crystal
def sp_str_sub_nil(s : String, pat : String?, rep : String?, gs : Bool) : String
  raise TypeError.new("no implicit conversion of nil into String") if rep.nil?
  raise TypeError.new("wrong argument type nil (expected Regexp)") if pat.nil?
  gs ? s.gsub(pat.not_nil!, rep.not_nil!) : s.sub(pat.not_nil!, rep.not_nil!)
end
```

The order is CRuby's, probed on 4.0.9:

| call | message |
| --- | --- |
| `"app".sub(nil, nil)` | `no implicit conversion of nil into String` |
| `"app".sub(nil, "x")` | `wrong argument type nil (expected Regexp)` |
| `"app".sub("a", nil)` | `no implicit conversion of nil into String` |
| `"app".sub(nil) { }` | `wrong argument type nil (expected Regexp)` |

The replacement's conversion runs first, the pattern's second. (The
block form is not claimed here — it keeps its existing path.)

Hand-patched emitted `.cr` first: with the helper (and `class TypeError <
Exception`) the four lines print `"app"`, `"banana"`, `"f0o"`, `"f00"`,
byte-identical to `test/issue_3198.rb.expected`. Measured along the way:
Crystal's `String#sub(String, String)` replaces the FIRST occurrence (like
Ruby) and `gsub` all, so the helper's `gs` flag is the only difference.

Gate: `cr_arg_maybe_nil_string` (static `TY_STRING` plus one of
`cr_arg_may_emit_nil` / `cr_recv_nilable_reader` / `cr_local_write_may_nil`),
so a Regexp pattern, a mutable `SpStr` argument and a user-reopened `sub` keep
their paths.

Measurement: manifest delta is exactly the target program; the 254-program
`.sub(`/`.gsub(` subset re-run through the corpus harness reports 36 PASS /
5 BUILDFAIL / 213 REFUSED with exactly one transition,
`test_issue_3198` BUILDFAIL→PASS and no regression.
