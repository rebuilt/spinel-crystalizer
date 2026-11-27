# n138 — `respond_to?(:name)` on a receiver emitted as a Crystal union (union-member runtime table dispatch)

Date: 2026-11-26 (iteration 112). HEAD at start: `46af03828` (n137).

## Hypothesis

Phases 41–44 built the `respond_to?` machinery: the CRuby method census as
generated data (`cr_respond_rows`), Object's public surface, the CLASS-OBJECT
twin with a measured completeness whitelist, and the plain-IO surface. The one
runtime dispatcher is `sp_respond_any(v : SpValue, name : String)` — it takes a
**boxed** value, so the arm that reads it (`src/codegen_crystal.c:35420`) only
fires when the receiver is a `SpValue`. A receiver the emitter spells as a
**Crystal union** (a mixed-literal element read, a union-pinned local, a poly
method parameter) is not boxed, so `respond_to?` there is refused with
"method 'respond_to?' is not available on this receiver (Crystal's Object has
no such method)".

Frontier census (per-program `SPINEL_CRYSTAL_WHYS=1`, re-run at this HEAD:
2,438 emitted / 6,721 refused of 9,159, 2,125 sole-obstacle): 12 programs refuse
on `respond_to?` as their ONLY obstacle.

| program | receiver | own respond_to? defined? | reachable by this rung |
| --- | --- | --- | --- |
| test_respond_to_poly | poly method parameter | no | yes |
| test_respond_to_generated_tables | poly answer of `mixed[idx]` | no | yes |
| test_respond_to_boxed_regexp | poly param + MatchData/Nil, Regexp/String | no | yes |
| test_range_respond_to_empty | block param over a mixed literal | no | yes |
| test_string_handle_assign_raise_gate | bare call (implicit self) | no (Object reopen) | no |
| test_respond_to_implicit_self | bare call (implicit self, + class object) | no | no |
| test_boxed_respond_to_with_override | union | **yes** (Weird) | no — table cannot reproduce it |
| test_boxed_respond_to_override_answers | union | **yes** (Weird, Never) | no |
| test_object_reopen_predicate_any_value | union | **yes** (Weird) | no |
| test_respond_to_user_definition | union | **yes** (Shy) | no |
| test_class_named_like_monitor | class object (other message) | – | no |
| test_object_new_singleton_reopened_object | class object (other message) | – | no |

So the expectation is **+4 PASS**, and the four `respond_to?`-defining programs
keep their named refusal **on purpose** (`cr_program_respond_override`).

## Discriminating experiment (cheapest first)

Minimal reproduction of the refusal:

```sh
printf 'x = [1, "s"][ARGV.size]\np x.respond_to?(:upcase)\np x.respond_to?(:abs)\n' > /tmp/exp/n112/a.rb
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal /tmp/exp/n112/a.rb -S
# -> two reasons, both "method 'respond_to?' is not available on this receiver
#    (Crystal's Object has no such method)"; unsupported=2
```

The question the program answers is not "is the receiver boxed" (it is not) but
"can the existing per-class name table answer an UNBOXED value". It can: the
table body is `k = sp_ruby_class_name(r); case k ... end` and
`sp_ruby_class_name(x) : String` (src/codegen_crystal.c:55976) is a generic,
unconditional helper that takes any value. The only thing tying the table to
`SpValue` is the wrapper's first two lines (`v.raw`, the `SpBox` unwrap).

## Design

Two pieces, one per layer (the decision stays "the name table answers, per
runtime class"; the emitter only decides *which* value the table reads):

1. **Runtime** (`uses_respond_any` block, ~59361): split the generated function
   so the `case` body lives in `sp_respond_name(k : String, name : String)`, and
   add a **generic** `sp_respond_any(v, name : String)` overload that calls it
   with `sp_ruby_class_name(v)`. Crystal resolves the `SpValue`-typed overload
   first, so the boxed sites keep their exact spelling; the generic one only
   catches values that are not `SpValue` — which is exactly the union/poly case.
   (Trap from iteration 88: an untyped catch-all overload must not *touch a
   member* the union lacks. This body only calls `sp_ruby_class_name` and does
   String compares, so it touches nothing member-specific.)
2. **Emitter**: a new arm AFTER every existing `respond_to?` arm (the last one is
   the concrete-user-object fold at 35677), so anything that answers today keeps
   answering byte-for-byte and the only programs whose emission changes are ones
   that today REFUSE. Gate: `argc == 1`, a literal Symbol name, the call typed
   `TY_BOOL`, no program-defined `respond_to?`/`respond_to_missing?`, and the
   receiver is `TY_POLY`/`TY_UNKNOWN` per the analyzer or
   `cr_value_emitted_union` (the mixed-literal `[]` read or a
   `union_locals`-pinned local) per the EMITTED spelling — the fact the analyzer
   does not carry, which is what n125's `to_f` rung learned too.

Refused on purpose, unchanged: a computed name, a second (include_all) argument
that is not a literal Bool, a program that owns `respond_to?`/
`respond_to_missing?`, and a receiver none of the predicates describes.

Risk written down before measuring: the table's arms cover the builtin classes
`String Integer Float Symbol Array Hash Range Time NilClass Regexp MatchData Proc
Dir` plus every program class and Object's public surface; anything else answers
`false`. A wrong `false` would only ever replace a REFUSAL (the arm sits after
every arm that answers today), so the worst honest outcome is a new DIFF row —
measured below, and every program the manifest delta names is re-run.

## Measurement

Runtime shape: `sp_respond_name` stays per class (the n41/n42/n43/n44 tables);
the generic `sp_respond_any(v, name)` overload answers `is_a?(Nil)` and
`is_a?(Range)` — two spellings the named arms do not cover — and otherwise calls
the per-class table, which ends `else false`.  `cr_value_union_or_poly`
deliberately does NOT claim `TY_UNKNOWN`: three of the 12 are refused for
`respond_to? on a polymorphic receiver`, nine for the union spelling, and the
broadest gate turned a REFUSED program into a wrong answer, so an unknown
receiver keeps its named refusal.

Manifest delta is 6 lines — four newly emitted programs plus two re-emissions
(`test_singleton_parent_object_poly_dispatch` shares the responder block, and
`test_object_new_singleton_reopened_object` went back to its class-object
refusal after the third attempt below).  Run through the corpus harness
(`/tmp/sub112d`, 5 jobs):

```
PASS 2   BUILDFAIL 3   (the same five at HEAD: 1 PASS, 4 REFUSED)
```

- `test_range_respond_to_empty` REFUSED→**PASS** — the gain.
- `test_singleton_parent_object_poly_dispatch` holds **PASS**.
- Three REFUSED→BUILDFAIL exposures, each at its own next seam, all the parked
  union-member dispatch (`experiments/2026-11-16-union-member-kinds-unknown.md`):
  `test_respond_to_poly` (`value.to_css` — "undefined method 'to_css' for
  String"), `test_respond_to_boxed_regexp` (`re.match("xAB")` — Crystal's
  `String#match` cannot take a `Regex` read out of a union), and
  `test_string_handle_assign_raise_gate` (`self.to_json(opts)` on a union).
- 0 new DIFF, 0 PASS regressions, so the inventory is untouched.

A first attempt also claimed the two literal folds for a program that declares
an object singleton (`def (h).m`), on the theory that the synthesized
`<Base>__sg_<node>` class's methods are in no name table.  Two measurements
killed it: `test_object_new_singleton_reopened_object`, which the fold emits,
prints `Object__sg_base__sg_2` where Ruby prints `Object` (the parked class-value
rendering), and standing the fold down for such a program REGRESSED
`test_singleton_parent_object_poly_dispatch` — with the fold off, its boxed
`o.respond_to?(:show)` falls through to the generic `sp_box_send`, which raises
`respond_to?() given 1 arguments, expected 0` at run time.  So the fold stays as
it was (the base-class answer, which is what iteration 111's PASS rests on) and
the stand-down applies only to the new arm.  `test_object_new_singleton_reopened_object`
keeps its named refusal for class-object reflection.

Gate: `scripts/crystal_agent_gate.sh` green (see the commit message).
