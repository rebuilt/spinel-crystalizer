# Iteration 31 (loop): `test_boxed_transform_poly_answer` measured and PARKED;
`test_nil_answer_user_object` landed (BUILDFAIL→PASS)

## 1. The assigned item: `test_boxed_transform_poly_answer` (PARKED)

Hypothesis (handoff): the `undefined method 'strip' for Int64 (compile-time
type is (Int64 | SpStr))` singleton is one union-dispatch rung, the same
`when <Class>` / catch-all shape iteration 911 measured.

Measurement (emit + hand-patched `.cr`, `/tmp/exp/t31`):

```
bin/spinel --target crystal test/boxed_transform_poly_answer.rb -S > prog.cr
crystal build -> In prog.cr:1749 undefined method 'strip' for Int64
                 (compile-time type is (Int64 | SpStr))
```

The `r = [...]` line needs SEVEN String transforms on a receiver that may be a
mutable `SpStr`: `strip`, `center(14,"*")`, `b`, `swapcase`, `delete("-")`,
`squeeze`, `tr_s("x","y")`. Their answers are then MUTATED (`e << "."` inside
`r.each`), which in this backend means every answer must be a fresh mutable
`SpStr` handle: an immutable-`String` answer makes the emitted `e.<<(".")`
fail to build (`undefined method '<<' for String`).

Three of the seven are not implemented at all — each is a named refusal today,
even for a definite String receiver:

```
$ printf 's = "a"\np s.tr_s("x","y")\n' ... -> refusal
spinel: t.rb:2: method 'tr_s' is not in the Crystal subset
$ s.b     -> unsupported=1   (Crystal String has no #b)
$ s.center(14, "*") -> unsupported=1  (Crystal #center takes a Char, Ruby a String pad)
```

and `tr_s` is the harder one: Ruby's `tr_s` = Ruby's `tr` (ranges `a-z`,
`^` complement, `\\` escapes) followed by squeezing runs of TRANSLATED chars
only (`"hello".tr_s("el","hx")` is `"hhxo"`, not `"hxo"`), while Crystal's
`String#tr` does not even expand ranges (`"hello".tr("a-z","A-Z")` answers
`"hello"`, measured; likewise `^l` is not a negation). So `tr_s` needs its own
Ruby-faithful expansion, and `sp_delete_any`/`sp_case_op0` (the existing union
arms for `delete`/`swapcase`) answer `String`, so the whole family has to agree
on the mutable answer to keep the array literal homogeneous.

A hand-patched `.cr` with all of that (helpers returning `SpStr`, a Ruby
`tr_s` expansion, a String-pad `center`) IS byte-identical to CRuby — the
decomposition is known-good and is recorded here for whoever takes it:

```crystal
def sp_str0_any(x : String, name : String) : SpStr   # strip/squeeze/b
def sp_str2_any(x : String, name : String, a, b) : SpStr  # center/tr_s
def sp_tr_s(s, from, to) : String   # expand ranges/escapes, squeeze translated runs
def sp_str_center(s, width, pad) : String  # Ruby's String-pad centre
  + arms for x : SpStr (answer SpStr.new(...)) and a catch-all raising
    Ruby's NoMethodError for a scalar member
```

Conclusion: not a union-dispatch rung but a five-piece job — three new String
methods (one of them `tr_s`, which needs a Ruby-faithful `tr` expansion the
backend does not have) plus a fresh-mutable-answer decision for the whole
transform family. PARKED in BLOCKERS.md with that unblock; no source change
from this half.

## 2. Taken instead: `test_nil_answer_user_object` (landed)

The current survey's next singleton in the same "method on a union" shape is
`undefined method 'eql?' for Nil (compile-time type is (Sp_Box | Nil))` in
`test/nil_answer_user_object`, a program that already exercises every other
nil-answering call (`to_s`, `inspect`, `==`, `!=`, `nil?`, `hash`, `frozen?`,
`is_a?`) on a `Box | Nil` slot.

Four measured pieces (hand-patched `.cr` first, each one build-tested):

1. `eql?` — `Box` defines its own, so `cr_user_method_ok` suppresses the
   existing nilable arm and the generic call is emitted on the union, where
   Crystal has no `eql?` on `Nil`. Helper `sp_eql_opt(a,b)`:
   `return b.nil? if a.nil?` (Ruby's NilClass#eql?) then `a.eql?(b)`; Crystal
   narrows the union in the else arm (probed).
2. `nil?` — the `sp_nil_pred` arm emitted `(sp_nil_pred(b.not_nil!) ||
   b.not_nil!.nil?)`; the receiver must be read nil-tolerantly (`sp_nil_pred`
   answers false for a union, and the trailing `x.nil?` is what answers
   NilClass's true).
3. `hash` — `nil.hash` exists in Crystal (a randomized value in Ruby too, so
   only self-comparison is meaningful), so `hash` joins the nil-tolerant name
   list.
4. `frozen?` — Crystal's `Nil` has NO `frozen?`. Ruby answers true. Helper
   `sp_frozen_opt(a)` = `return true if a.nil?` then `a.frozen?` (the class's
   own method).

Result: hand-patched `.cr` byte-identical to CRuby, then landed in the C
emitter; manifest delta exactly two programs (`test_nil_answer_user_object`
BUILDFAIL→PASS and `test_issue_3014`, which re-emits and stays PASS because
`m1.hash` on a `MatchData | Nil` takes the nil-tolerant read), 0 regressions.
