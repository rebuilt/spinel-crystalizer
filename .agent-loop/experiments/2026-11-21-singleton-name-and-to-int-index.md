# 2026-11-21 — an object singleton renders its host name; `a[obj]` reads `to_int` (phase n23)

Item: STATE `## NEXT` item (3), the exposure `test/unreferenced_class_beside_used_class`
(left BUILDFAIL by iteration 916's frozen rung). Its first obstacle is `## NEXT`
item (2)(a) — an Array `[]` whose index is a user object, which Crystal's
`[]`/`[]?` refuses at COMPILE time — and behind it a second, named seam: the
object-singleton class renders Crystal's synthesized `<Host>__sg_N` where CRuby
names the host class.

## Measurement that killed the assigned item (1): gating `sp_ruby_class_name`

Hypothesis: gate the emitted `sp_ruby_class_name` definition so a program that
never renders a class name does not carry it (BUILDFAIL-size win per program is
zero, but the prelude is what the 6,851 refusals' programs pay; the ledger item
was "shrink the emitted prelude").

Command / evidence — over a whole-corpus emission at HEAD (`/tmp/opencode/n23-cr`,
9,159 programs, 2,308 emitted):

    grep -L 'sp_ruby_class_name' /tmp/opencode/n23-cr/*.cr | wc -l   # 0

Every one of the 2,308 emitted programs references the helper: the definition
itself plus the `sp_box_send` `<<`/`inspect` arms and `sp_class_of` /
`sp_class_of_exc`, which are in the unconditional prelude. A gate therefore has
no program to fire on. **DEAD: prize = 0 PASS.** (Recorded so the item is not
picked again.)

The same turn re-surveyed the frontier: `crystal_obstacle_survey.sh` output in
`/tmp/opencode/n23-obstacle-survey.txt`; `crystal_buildfail_survey.sh
.agent-loop/corpus/20261121-030624` gives 104 BUILDFAIL of which 98 are
singletons — the unit of work is a rung, not a test.

## Discriminating programs (before state, HEAD b81faf4db)

`bin/spinel --target crystal test/unreferenced_class_beside_used_class.rb -S`
builds to one error:

    expected argument #1 to 'Array(Int64)#[]?' to be Int or Range, not Child

at `puts([10_i64, 20_i64, 30_i64, 40_i64, 50_i64][ch]?)` (`Child#to_int` answers
4; CRuby prints `50`). `/tmp/exp/n23/u2.cr` is that emission hand-patched to
`sp_arr_at_i([...], ch)` with the existing `sp_slice_bang_int` coercion inlined:
it builds and prints correctly for every line except

    [#<Single__sg_94:XX @x=1>, 1]     # CRuby: [#<Single:XX @x=1>, 1]

so the two seams are independent and both are needed (`/tmp/exp/n23/u3.cr`).

`/tmp/exp/n23/sg.cr` answers the second question: Crystal's default
`Reference#inspect(io)` bakes `{{@type.name}}` into the text, so the name cannot
be rewritten from outside; an override that runs the parent's own walk through
`String.build` and rewrites the result compiles and prints `#<Host:0x… @x=1>`:

    def inspect(io : IO) : Nil
      io << String.build { |__sgs| super __sgs }.sub("#<Host__sg_7:", "#<Host:")
    end

Note also measured here: the simpler `sp_demangle_class_name` / `sp_ruby_class_name`
`__sg_` strip is INERT for this program (its output goes through the default
walk, not through the name helpers) — it was not landed.

## What landed

1. `cr_index_needs_to_int(TyKind)` + an emission arm in `cr_emit_index_call`:
   a FRESH array-literal read whose index kind is DEFINITELY neither Integer nor
   Range (a user object, Float, String, Symbol, nil, Bool, a container) routes the
   call site through `sp_arr_at_i(a, idx) : T?`, the existing
   `sp_slice_bang_int` `to_int` coercion without the removal. POLY/UNKNOWN stay
   with `sp_arr_at_1` (its answer covers the slice case); the
   `cr_index_read_stored_through` guard the sibling arm carries applies here too.
2. The synthesized `<Host>__sg_N` class is reopened right after its declaration
   with `to_s(io)`/`inspect(io)` that run `super` through `String.build` and cut
   the name at `__sg_` (keeping the `:0x…` that follows). Gated off when the host
   chain defines `to_s` or `inspect` — that program owns its rendering.

## Result

Target: byte-identical to CRuby (`/tmp/exp/n23/u6.cr`, BUILDFAIL→PASS).
Manifest delta is exactly 8 programs — the 6 users of the gated
`uses_arr_slice_idx` prelude block (they gain the one new def) and the 2 emitted
`__sg_` programs whose host defines neither `to_s` nor `inspect`, plus the
target. All 9 (8 + `test_singleton_parent_object_poly_dispatch`, whose host `A`
does define `to_s` and which therefore did NOT change) re-ran through the corpus
harness: 7 PASS, `test_case_when_matcher_any_subject` still DIFF (its
method-version inventory row), `test_float_range_index_boxed` still BUILDFAIL
(parked union-member rung), 0 regressions. `test_singleton_deep_paren_receiver`
and `test_singleton_parent_object_poly_dispatch` — both baselined PASS — hold.

Residual, named: the cut is textual (`index("__sg_")` then the next `:`), so an
instance variable whose inspect text itself contains `__sg_` BEFORE the address
would be mis-cut; no corpus program has such a name. A singleton class whose host
defines `to_s` keeps Ruby's `to_s`-without-ivars answer only because Crystal's
default already agrees (checked by `test_singleton_parent_object_poly_dispatch`).
