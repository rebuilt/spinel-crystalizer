# 2026-11-20 — phase n14: pushing the mutable String handle into an Array(String)

## The question (n12's residual, item (1))

`@cookies = [""]` (an ivar the emitter declares `Array(String)`), a fresh String
`line = name + "=" + value` that the program mutates in place (so the n12 rung
binds it as the `SpStr` buffer), and `@cookies.push(line)`. Ruby stores the same
object; Crystal's `Array(String)` cannot hold an `SpStr`:

    Error: expected argument #1 to 'Array(String)#push' to be String, not SpStr

for `test/issue_3325_poly_str_shl_store.rb` and
`test/issue_3327_strbuf_push_typed_array.rb` — n12's two REFUSED→BUILDFAIL
exposures.

Two representations were possible:

* widen the carrier to `Array(SpStr)`/`Array(SpValue)` so the element keeps the
  handle;
* convert the pushed value to the String the buffer holds (`push(line.to_s)`).

The first is the container-widening family: iteration 707 measured 1 PASS for 10
exposures, and here it also breaks the READ side — the element flows into
`"Set-Cookie: " + line + "\r\n"`, and the analyzer types the element `TY_STRING`,
so the `+` arm does not route through `sp_str_plus` and Crystal rejects
`String + SpStr` at compile time. The second keeps every read site in the
program exactly as it is.

## Experiment 1 — is the copy the right VALUE? (hand-patched emission)

    bin/spinel --target crystal test/issue_3325_poly_str_shl_store.rb -S > a.cr
    sed 's/@cookies\.push(line)/@cookies.push(line.to_s)/' a.cr > a1.cr
    crystal build --release -o a1.bin a1.cr && ./a1.bin
    ruby test/issue_3325_poly_str_shl_store.rb | diff -u - got.out

Both programs: byte-identical to live CRuby (4.0.9). Ruby's `String#<<` mutates
in place, but in both programs every mutation runs BEFORE the push, so the
buffer's bytes never change after the store and the copy is exactly the element
Ruby shows.

## Experiment 2 — is the copy ever the WRONG value? (aliasing probes)

The conversion is wrong exactly when the buffer changes after the push, which
needs a later mutation through the handle or an alias of it. Probes:

| program | shape | result |
|---|---|---|
| `probe_after.rb` | `@items.push(line); line << "!"` | NOT converted — keeps the honest build error |
| `probe_alias.rb` | `copy = line; @items.push(line); copy << "!"` | refused at `copy << "!"` (named refusal, the alias-marking wall) — never a wrong value |
| `probe_printafter.rb` | mutate before push, `puts line` after | converted (a print renders, it does not hold) |

So the gate has to prove "nothing changes this buffer after the push", and it
must fail closed (a refusal/old error), which the probes show.

## The gate landed (`cr_spstr_push_snapshot_ok`)

Scan over the node table for reads of the pushed local's NAME:

* a read in a different lexical `def` names that def's own local (Ruby locals do
  not cross a def; a block nested in this def keeps this def as its region
  through `g->parent`), so it is skipped — this is what makes the three-method
  program (3327) work, since its methods each own a `line`;
* a read as a receiver of a `cr_name_is_str_mutator` call must run at a line
  before the push (`node_line`, node-id tiebreak) — a later mutation would be
  visible through Ruby's element;
* a read as an argument of a NEW-value operator (`+`, `*`, `==`, `!=`, `<=>`,
  `equal?`, `eql?`) or of Kernel's printers (`p`, `pp`, `puts`, `print`,
  `printf`) is allowed: they render or copy;
* any other role (a write's value, a container element, another call's argument,
  a return) refuses: the handle escapes and something could keep or change it.

The receiver side of the arm: `comp_ntype(recv) == TY_STR_ARRAY`, not an
`Array(SpStr)` receiver (`cr_recv_is_spstr_array`, iteration 429's arm above
handles the other direction), no program-defined `push`/`<<`/`unshift` on the
kind, `CR_POLY_CONTAINERS`, one argument, no block; the argument is a definite
`cr_value_is_spstr`.

## Result

Manifest delta EXACTLY 2 rows (2,305 emitted unchanged): the two exposures. A
corpus run of those two programs: **2 PASS**, byte-identical to CRuby. No other
program's emitted `.cr` changed, so no other verdict can move; no new DIFF;
inventory clean at 34 rows.

## Residuals (not wrong answers today)

* A post-push mutation through an ALIAS the scan cannot see (the handle handed
  to a user method that stashes and mutates it) is outside the scan's reach;
  every such program in the corpus refuses at its own seam first. The gate
  refuses rather than converts whenever the handle reaches any call argument.
* A same-line mutation and push (`line << "x"; @items.push(line)`) is ordered by
  node id, not column.
* The parked immutable-String element model is unchanged: a program that mutates
  an `Array(String)` element through the array (`items[0] << "x"`) is still the
  `String#<<` refusal family, converted or not.
