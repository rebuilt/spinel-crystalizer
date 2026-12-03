# Method introspection slice 1: `.name`/`.arity`/`.class` on a certified bind, and the receiverless any-count wrapper

HEAD `09e94424e` (iteration 15's end), 2026-12-02.

## Question

The handoff item: fold `m.name` / `m.arity` for a bound method held in a local,
and claim the receiverless any-count `method(:puts)` / `:print` / `:p` / `:pp`
wrapper. How many corpus programs does that buy, and is the rung single-seam?

## Measurements

### 1. The whole-corpus sole-obstacle histogram (the frontier)

`JOBS=16 bash scripts/crystal_obstacle_survey.sh` over all 9,159 programs:
2,271 sole-obstacle programs. The `method 'X'` bucket is the largest first
obstacle (898) but only 325 are sole-obstacle, and by NAME they split:

```
 42 proc | 26 Complex | 24 class | 22 method | 18 ffi_func | 10 define_method
  9 lambda | 9 b | 5 hash | 4 lazy | 4 eval | 3 pack | 3 Integer | 3 insert
```

So the `method`-name bucket is 22 programs, not 466. (The survey's `only`
column counts a normalized reason, which is why its 466 figure overstates the
`method` family.)

### 2. The 22 `method 'method'` sole-obstacle programs, by Method surface

Classified the `.method(...)` suffix of each source. The 22 need, in
aggregate: Method values stored in containers (`method_in_container`,
`method_out_of_container`, `bound_method_oint_boxed_call`), returned from
methods (`bound_method_obj_recv`), passed as arguments/params
(`method_name_symbol`'s `id(c.method(:add)).name`), passed as blocks
(`&method(...)`, `builtin_method_block_pass`, `issue_3252`'s clone/dup),
`#owner`/`#receiver`/`#source_location`/`#unbind`/`#curry`/`#super_method`/
`#to_proc` (the rest), and multi-write locals (`call_plan_method_source`).

Only these are shaped like "bind held in a local, read only through
`.call`/`.name`/`.arity`/`.class`":

- `test/i960.rb` (`m = method(:puts)`, `d = method(:dbl)`; `.class`, `.name`,
  `.call`) — needs the name/class folds AND the receiverless `puts` wrapper.
- `test/method_undefined_name_error.rb` — additionally needs
  `method(:nope)` to raise Ruby's NameError at the bind (a separate raise
  model), so it does not close here.
- `test/method_recv_local_rewritten_from_dup.rb` — SOLE obstacle is
  `__bam_3`; the receiverless `puts` wrapper alone closes it.
- `test/method_name_symbol.rb` — one line routes a bind through a method
  parameter (`id(c.method(:add)).name`), which is the Method VALUE model.

Probe (`/tmp/exp/bam-value/p3.rb`): `m = x.method(:first); p m.call, m.arity,
m.name` refuses only at the `arity`/`name` reads — the `.call` rewrite already
works for a single-write-local receiver.

## Conclusion

Single-seam implementation, small yield: pieces (a) certify `.name`/`.arity`/
`.class` reads and fold them and (b) the receiverless any-count wrapper close
**i960** and **method_recv_local_rewritten_from_dup** (2 PASS). The rest of the
22 need the Method VALUE model proper (`owner`/`receiver`/containers/params/
`to_proc`), which is parked in BLOCKERS with this measurement.

Safety rules measured/probed while designing:
- `Method#name` is the literal the program passed, `#class` is `Method`, and
  `#arity` comes from the shared facts (`builtin_method_arity`) for a builtin,
  from the DefNode for a user method (`method_scope_arity`).
- A bind whose target does NOT resolve (`x.method(:nope)`) must stay refused:
  Ruby raises NameError BEFORE `.name` could answer, so folding there would
  silently answer `:nope`. The fold is gated on target resolution.
- `SpClassName` is in the unconditional prelude (`p(a.class)` on a program
  that uses nothing else has it), so `SpClassName.new("Method")` is safe.

## Reverted / not attempted

- `method(:nope)` raising NameError (a raise-model slice of its own).
- the `.class`-of-a-container / `owner` / `receiver` family (Method VALUE).
- the enum-helper cluster (`__enum_*`, ~37 sole-obstacle programs; measured as
  the next candidate, see STATE) was not touched this turn.

## Result (landed)

- Manifest delta: exactly 4 programs.
- REFUSED->PASS: `test/i960`, `test/method_recv_local_rewritten_from_dup`.
- REFUSED->BUILDFAIL exposures (recorded): `test_combination_blockless_boxed_enumerator`
  (its `__bam_` refusal was the `&method(:p)` block; it now calls `p` and stops
  at `combinations` on a union receiver) and
  `test_method_query_leaves_target_unreached` (the refused node was
  `method(:each_twice).arity`; behind it `c.method(c.name)` is emitted verbatim
  on a poly receiver). Neither is a PASS regression; both are the program's real
  next seam and are recorded as debt.
- 290-program `.method`/`method(` subset: 18 PASS / 6 BUILDFAIL / 266 REFUSED,
  the only transitions those four, 0 PASS regressions, 0 new DIFF.
- Gate green (agree=177 refuse=18 diverge=0), inventory 34 rows / 0 fixable.
