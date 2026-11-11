# `test_string_hash_alias_block_param_store` — the boxed-local hash, measured

Date: 2026-11-10 (iteration 5 of this driver's loop; iteration 885 of the loop)
Item: STATE.md `## NEXT` — the hash half of the `sp_hash_store_any`
fall-through cluster, receiver a LOCAL bound to a hash literal (`options =
{ dirs: [] }`) aliased by another name (`g = options`).

## Hypothesis

The handoff proposed that, unlike the two `block[:attrs]` programs, this one is
reachable through the existing `cr_mark_hash_box` LOCAL path: the receiver is a
local whose only write is a non-empty hash literal, so gating the mark on the
observed store evidence (`g[:dirs] = g.delete(:name)` storing a foreign kind)
would make the literal the boxed `Hash(SpValue, SpValue)` carrier and the store
would compile through the existing `sp_hash_store_any(Hash(SpValue,SpValue))`
overload.

## Command and result

```sh
bin/spinel --target crystal test/string_hash_alias_block_param_store.rb -S > prog.cr
# prog.cr: options = { :dirs => Array(SpValue).new }
#          sp_hash_store_any(g, :dirs, g.delete(:name))
#          -> hh[k] = v  (the generic else arm)
# build error: expected argument #2 to 'Hash(Symbol, Array(SpValue))#[]=' to be
#              Array(SpValue), not String
```

Hand-patched the emitted program (no emitter change) with the boxed carrier and
the mutable-String handle the test is about:

```crystal
options = { sp_box(:dirs) => sp_box(Array(SpValue).new) }
g = options
each_opt() { |v| sp_hash_store_any(options, :name, v) }
sp_hash_store_any(g, :dirs, g.delete(sp_box(:name)))
sp_probe_shovel(options[:dirs], "x")     # unbox the SpValue, mutate the SpStr
p(options)
# and `def each_opt; yield(SpStr.wrap("a" + "")); end`
```

`crystal build` succeeds and the program prints `{dirs: "ax"}`, byte-identical
to CRuby.

## Conclusion: PARKED (three pieces, one of them the boxed-container model)

The hand-patch shows the shape is expressible, but it needs three separate
mechanisms, and none of them alone moves a program:

1. the local hash literal must become `Hash(SpValue, SpValue)` — reachable
   through `cr_mark_hash_box` if gated on store evidence;
2. the RESULT of a boxed read (`options[:dirs]`) needs an unboxing arm at the
   `<<` — this is the boxed-container model the handoff names, and the
   measured condition for parking;
3. the yielded String must be a mutable `SpStr` handle, otherwise the mutation
   in step 2 is invisible and the program would print `{dirs: "a"}` — a DIFF
   instead of a BUILDFAIL.

Piece 3 is a new "escaping value from a user `yield`" analysis
(`cr_block_escapes_param` only covers a parameter handed to a call on a USER
object, not one stored into a container), and piece 2 is the parked
boxed-container model. Per the handoff's own instruction — "if the reads need
an unboxing element arm, park it under the boxed-container model" — this item is
parked next to `test_hash_store_via_local_from_param_element`, and the frontier
moved to the nilable-parameter model for `issue_3211`.

Measured, not guessed: the boxed local ALONE builds nothing; adding only the
unboxing arm builds the program and answers `{dirs: "a"}` (wrong).
