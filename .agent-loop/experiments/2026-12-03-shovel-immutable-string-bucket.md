# The `<<` on an immutable String bucket: sizing and the landed slice (2026-12-03, iteration 35)

Assigned item: re-derive the `method '<<' is not available on this receiver`
sole-obstacle set from `SPINEL_CRYSTAL_WHYS=1`, classify the programs by the
receiver's provenance, and land only a slice worth >= 3 gains with no PASS
regression and no REFUSED→DIFF.

## Sizing

The n219/n220 survey logs were still in `/tmp/exp/alllogs` (one log per corpus
program, 9,159 files). A single awk pass over the `spinel-crystal-why:` lines
answers the per-program DISTINCT-reason set:

```
awk '/^spinel-crystal-why:/{r=substr($0,21);
     key=FILENAME SUBSEP r; if(!(key in seen)){seen[key]=1;
     if(r !~ /method .<<. is not available/) other[FILENAME]=1}}
     END{for(f in seen) if(!other[f]) print f}' *.log
```

That gives **62** sole-obstacle `<<` programs (the handoff's 40 counted a
narrower reason set; 253 programs mention the reason somewhere).

### Classification of the 62, by receiver shape

| receiver | programs | needs |
| --- | --- | --- |
| a local bound to a call/conditional the emitter ALREADY spells `SpStr` | 15 | only the emitter's own predicate, not a new model (see below) |
| a plain immutable `String` (literal, an ivar/param the model has not widened) | 45 | the mutable-String value model |
| an `Array(SpStr)` element / global / top-level ivar | several of the above | the container pins |

The decisive experiment was to disable the `TY_STRING, "<<"` row in
`cr_missing_method` and run the 62 through the corpus harness:

```
BUILDFAIL 45   DIFF 1   PASS 15   REFUSED 1
```

**15 of the 62 emit correct Crystal already** — the refusal was a false
positive: the receiver's emitted type is `SpStr` (Crystal's own type check
accepts the native `<<`) while the analyzer types it `STRING`. The 45
build fails are the receivers whose emitted type really is an immutable
`String`, so a blanket lift is wrong. The DIFF
(`test_dispatched_yield_override`) is precisely the kind of program the item
forbids turning into a DIFF.

Key fact measured on the way (`/tmp/exp/u2.cr`): **Crystal instantiates a
union-restricted parameter per ARGUMENT type** — `def f(x : String | S2)`
called with an `S2` answers `S2` and called with a `String` answers `String`.
That is what makes `def choose(x, y, f) = f ? x : y` answer `SpStr` at a call
site that passes an `SpStr`, and it is the soundness argument for the
parameter-answer rule below.

## Landed slice (4 gains, 1 recorded exposure)

Four pieces, each keyed on an emission the emitter already makes:

1. **A conditional with an `SpStr` arm bound to a local** joins `spstr_maybe`
   (`cr_flow_may_spstr` in the two local-write registrations). The emitted
   if-expression is the union of its arms, so the `sp_mut_shovel` dispatch the
   may-arm emits is the right spelling. `test_string_conditional_elsif_ladder`.
2. **A method whose value is one of its own `String | SpStr` parameters**
   (`cr_ret_param_mask` + `cr_call_ret_param_spstr`): parentheses, statement
   lists and both `if`/`unless` arms are peeled into a parameter bitmask, and
   the call is an `SpStr` when EVERY parameter it can answer was handed an
   `SpStr` at THIS site (Crystal's per-argument instantiation).
   `test_string_returned_arg_second` (bare call) and its `_append` sibling's
   re-emission held PASS.
3. **`scrub!` answers its receiver** — probed on CRuby 4.0.9
   (`r = +"ok"; r.scrub!.equal?(r)` is `true`, unlike the other bangs), and the
   emitter's `sp_str_scrub_bang` answers the handle for an `SpStr` receiver.
   `test_scrub_bang_retained_append`.
4. **A chained `<<` rooted at a mutable-String IVAR** (`r = @s << "x" << "q"`):
   each link is `sp_mut_shovel`, whose `SpStr` arm answers the handle, so the
   retained name reaches the field's buffer.
   `test_strbuf_ivar_chained_append`.

Validation: the 62-program bucket run reads **4 PASS / 1 BUILDFAIL / 57
REFUSED** (1 PASS at HEAD). The emission manifest moves exactly **7** programs
(the four gains, the exposure, and two baselined PASSes that only re-emit:
`test_scan_subject_conditional_alias_changed`,
`test_string_returned_arg_second_append`); all 7 were run through the corpus
harness — `PASS 6 / BUILDFAIL 1`, 0 PASS regressions, 0 new DIFF.

The one exposure is `test_share_between_handle_bound` (REFUSED→BUILDFAIL): its
`hi = grow(hs[0])` is genuinely an `SpStr` in the emission (`grow` answers its
`String | SpStr` parameter, and an `Array(SpStr)` element is passed), and the
program's next seam is an ordered comparison with an `SpStr` operand
(`String#<` takes a `String`). That is a real next rung, not an emission this
change got wrong.

## Measured and NOT landed

- Disabling the refusal outright: 15 PASS but 1 REFUSED→DIFF (forbidden) and 45
  BUILDFAILs.
- An `IfNode` arm in `cr_scan_is_spstr_d` (the pre-pass "may be SpStr" scan):
  +1 PASS over the bucket but it made `test_return_parenthesized_write`
  REFUSED→DIFF, because the scan's `+` arm is a MAY fact (`String + String`
  emits a plain `String` via `sp_str_plus`), and a method tail of
  `"@x + \"p\""` was then taken for a definite `SpStr`.
- `cr_value_is_spstr` for a global array element, a top-level ivar array, and
  the `test_handle_shape_r17_poly_masgn_value` multi-assign target: each still
  needs a container/element pin (the top-level ivar slot's declaration is
  emitted before the statements, so an emission-order predicate cannot answer).
