# 2026-11-19 — `String#prepend`: zero-argument form and the ivar mutator chain

Item: iteration 46's frontier item. Two programs, each refused on EXACTLY ONE
node (`spinel-crystal-why: method 'prepend' is not in the Crystal subset`), both
REFUSED in the committed baseline:

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/issue_3339_zero_arg_string_mutators.rb -S
spinel: ...:3: method 'prepend' is not in the Crystal subset (1 total outside the subset)
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/string_append_chain_prepend.rb -S
spinel: ...:19: method 'prepend' is not in the Crystal subset (1 total outside the subset)
```

## Probe 1 — Ruby's zero-argument mutators

Hypothesis (from the handoff): Ruby 4.0 takes ZERO arguments for `concat` and
`prepend` and answers self with no mutation, so the call is a no-op on every
String-ish receiver.

```
$ ruby -e '
  f1 = "hello"; p f1.concat; f2 = "hello"; p f2.prepend
  u = +"abc"; p u.concat; p u            # no mutation
  s = +"abc"; s.freeze; p s.concat       # frozen?
  t = +"abc"; t.freeze; p t.prepend
  p [1,2].prepend; p [1,2].prepend(0); p [1,2].concat'
"hello"        # String#concat, 0 args -> self
"hello"        # String#prepend, 0 args -> self
"abc" / "abc"  # answers self, receiver unchanged
FrozenError    # the frozen bit IS checked, even at 0 arguments
FrozenError
[1, 2] / [0, 1, 2] / [1, 2]              # Array#prepend exists in 4.0
```

Conclusion: the no-op answer is exactly Ruby for a String-ish receiver — but
ONLY for a program that cannot freeze, so the arm is gated on
`!g->has_freeze_call` (the same program-wide fact the `frozen?` rung uses). An
Array receiver keeps its own path (`Array#prepend`/`#concat` are not no-ops
with an argument, and the emitter's `unshift` arm is name-keyed elsewhere).

## Probe 2 — the zero-argument call does not build today

The DEFINITE String/SpStr receiver is not claimed by any arm: it falls through
to the generic call spelling, and neither Crystal `String` nor the emitted
`SpStr` buffer takes the zero-argument form.

```
$ printf 'f1 = "hello"; p f1.concat\n' | ... ; grep 'concat()' x.cr
f1.concat()
Error: undefined method 'concat' for String
$ # and for the mutable one
f1 = SpStr.wrap("hello"); m1.prepend()
Error: wrong number of arguments for 'SpStr#prepend' (given 0, expected 1)
```

So both of program 1's String lines need the arm, not only the refused
`prepend` one; the `+@` line was refused-free but equally unbuildable, which is
why the program was never a BUILDFAIL (the `prepend` refusal stopped it first).
Emitting the RECEIVER ALONE evaluates it once and answers the same object — no
helper needed.

## Probe 3 — the ivar mutator chain (program 2's line 19)

The multi-argument arm (`sp_mut_prepend_n`, iteration 792) already reaches the
LOCAL spelling — `(s << "x").prepend("p","q")` emits
`sp_mut_prepend_n(sp_mut_shovel(s, "x"), "p", "q")` — because
`cr_value_is_spstr`'s chained-mutator arm asks `cr_read_is_spstr`, which reads
only `NK_LocalVariableReadNode`. The IVAR form `(@s << "x")` answers 0, so the
maybe-SpStr gate at the mutator dispatch never fires and the name refuses.

Cheapest discriminating program: emit the ivar half with the `prepend` dropped
(the rest of the line already emits), hand-patch the helper call in, and run it
against CRuby.

```
$ bin/spinel --target crystal /tmp/exp/prep/ivar.rb -S > ivar.cr   # r = (@s << "x")
  @s : String | SpStr?
  @s = SpStr.wrap("a")
  t = @s
  sp_mut_shovel(t, "!")
  r = sp_mut_shovel(@s, "x")
  p(@s, t, r, sp_ident(r, @s))
$ sed 's|r = sp_mut_shovel(@s, "x")|r = sp_mut_prepend_n(sp_mut_shovel(@s, "x"), "p", "q")|' ...
$ crystal build --release -o ivar2.bin ivar2.cr && diff <(ruby ivar2.rb) ./ivar2.bin
HANDPATCH-SAME      # "pqa!x" x3 and `r.equal?(@s)` true
```

Conclusion: ONE predicate is the whole gap for program 2 — the mutator chain
must be recognised as a MAYBE SpStr through an ivar slot. It goes into
`cr_value_may_spstr` (the "may" predicate), NOT `cr_value_is_spstr`: the ivar
slot is `String | SpStr`, so the value is not DEFINITELY an SpStr and the "is"
predicate feeds the container-element typing (`Array(SpStr)`), where a wrong 1
would mis-type the element.

## Design

1. `cr_value_may_spstr`: for a `<<`/`concat`/`prepend` call, answer its own
   receiver's `cr_read_may_spstr` — Ruby's String mutators answer the receiver,
   so `(@s << "x")` may be an SpStr exactly when `@s` may hold one.
2. A zero-argument `concat`/`prepend` arm emitting the receiver alone, claimed
   for `TY_STRING`/`TY_STRBUF` and for the two ivar spellings whose emitted type
   is `String | SpStr` (`cr_ivar_read_is_spstr`, `cr_call_returns_spstr_ivar`),
   gated on `!g->has_freeze_call` (a frozen String raises at 0 args) and
   `!cr_any_method_named(g, name)` (a program that defines the name keeps it).
   POLY/UNKNOWN receivers keep the existing `sp_prepend_none` runtime dispatch.

Gates kept on purpose: a DEFINITE immutable String with a NON-zero argument
count stays refused (the parked immutable-String mutation family), an Array
receiver keeps the `unshift` arm, and a program with a `freeze` call keeps the
zero-argument refusal.

## Addendum -- the exposure's own bug (measured, not landed)

`test_array_concat_frozen_misfit_fallback` (REFUSED -> BUILDFAIL, the one status
move outside the two targets; its emitted hash equals the committed HEAD's, so it
predates this rung) has exactly ONE Crystal error left:

```
Error: can't use variable name 'r' inside assignment to variable 'r'
```

The emitted shape shows why: the `cr_frz_static_array_mutator` arm writes an
opening `(` and never closes it --

```crystal
  r = (ConcatFallbackSource.new(); concat_fallback_argument(); SpFrz.raise_frz(a, "can't modify frozen #{sp_ruby_class_name(a)}: #{a.inspect}")
  p(r)
```

so `p(r)` is swallowed into the assignment's expression. In statement position
the same open paren parses (the following `rescue` clause is absorbed), which is
why the program's first half builds today. Adding the two closing `)` by hand
made the program build and print byte-identical to CRuby:

```
FrozenError
[:argument, :conversion]
[1]
FrozenError
[:argument, :conversion]
[1]
```

Not landed here because it belongs to iteration 916/917's frozen arm, not to
this rung, and closing the paren changes the parse of every program that emits
`SpFrz.raise_frz` in statement position -- it wants its own subset run. It is
the `## NEXT` item for the iteration after this one.
