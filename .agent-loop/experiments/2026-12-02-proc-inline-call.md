# Proc literal invoked where it stands: parentheses and conditional receivers

Date: 2026-12-02 (iteration 27, phase n213)

## Survey

`scripts/crystal_obstacle_survey.sh over the 754 corpus programs that mention
`lambda`/`proc`/`Proc.new` (post-n212 HEAD):

```
programs: 754  refused: 701  sole-obstacle: 154
sole-obstacle top: 73 method 'X' not in subset, 40 a lambda/proc, ...
```

Grouping the 42 sole-obstacle programs that name `proc`/`lambda` by the PIN's
decline reason (read off each program's refusal line and source):

* escaping value (ivar/constant/container store, `default_proc=`): 9
* captured-cell mutation / mutable-String handle (`acc << v`, `s << "Z"`): 6
* non-local `return` inside the body (must stay refused): 4
* passed as an ARGUMENT to a method (`f5(double)`): 3
* strict-lambda arity mismatch at the call: 1
* `.source_location` and other Proc reflection: 2
* `&pr` block argument: 3 (measured: already works where the cell is not
  mutated — see below)
* inline literal whose `.call` receiver is not the literal node: 2

The last group is the coherent, bounded slice, and it is exactly the shape n212
taught the BINDING path: the no-binding arm of `cr_scan_proc_literals` asks
`g->parent[lit]` to be the `.call`, so both a parenthesised literal and a
conditional receiver miss.

## Measurements

```
$ cat p/lit2.rb; bin/spinel --target crystal p/lit2.rb -S      # rc=0
p(->(x) { x * 2 }.call(3))

$ cat p/lit3.rb; bin/spinel --target crystal p/lit3.rb -S      # rc=1
p((->(x) { x * 2 }).call(3))
  spinel: ...:1: a lambda/proc (`-> {}` / `lambda` / `proc`)

$ cat p/tern.rb; bin/spinel --target crystal p/tern.rb -S      # rc=1
(cond ? proc { show("t") } : proc { show("f") }).call           # (in
  test/proc_anon_dot_call.rb:44)
```

So the parenthesised and conditional receivers are both refused only because
the pin does not find the `.call` site. Crystal itself accepts the emitted
shape when both arms have ONE Proc type:

```crystal
p (cond ? (->(x : Int64) { x * 2 }) : (->(x : Int64) { x + 1 })).call(3_i64)
```

(`p tern.cr` with a bare `3` fails only because Crystal types the literal Int32;
spinel emits `3_i64`.)

`&pr` is NOT part of this slice: a minimal probe already emits at HEAD

```
$ cat p/blockarg.rb   # blk = proc { |x| x * 2 }; p [1,2,3].map(&blk); p 5.then(&blk)
rc=0   unsupported=0
```

so the `&` uses in the bucket are refused by something else (the captured-cell
mutation in the same body), not by the block argument.

## Conclusion

Extend the no-binding pin arm with one collector:
`cr_proc_inline_call()` climbs from the literal through `StatementsNode`,
`ParenthesesNode` and a conditional n212's `cr_proc_cond_collect` accepts, and
answers the one `.call` node that invokes it, plus every branch literal. The
existing inline checks (arity, mutable-String argument, captured-cell mutation,
lenient nil safety) then run once per branch literal, and all branches are
pinned. `cr_proc_param_spell`'s `wid < 0` arm uses the same helper, so a
conditional branch's parameter is spelled from the shared call's argument;
`cr_proc_receiver_literal` learns the same two hops for the emission side, and
`cr_proc_param_maybe_missing` asks the new membership predicate so a lenient
branch still records a short call.

Expected: `test/proc_anon_dot_call.rb` REFUSED→PASS. Measured over all 754
proc-mentioning programs for regressions.

## Measured outcome (iteration 27)

The first implementation climbed the parent chain from the literal and still
failed on `(->(x) { x * 2 }).call(3)`. A debug trace showed why: the ANALYZER
DROPS the parentheses around a receiver literal (`CallNode.receiver` becomes the
`LambdaNode` directly) but leaves the detached `StatementsNode`/`ParenthesesNode`
subtree in the table, and `an_parent_map` assigns a parent on EVERY ref, last
one wins — so `g->parent[lit]` pointed at the orphan statement, not at the call.
The site is therefore found by its RECEIVER (`cr_proc_inline_call` scans the
`.call` nodes and asks `cr_proc_recv_invokes`), with a second guard: two matching
sites keep the refusal.

`test/proc_anon_dot_call.rb` also contains the factory shape
(`def factory; proc { show("factory") } end; factory.call`), which the
conditional fix alone did not clear (its lone remaining refusal). The same
receiver scan resolves a zero-argument top-level method whose whole body answers
a proc literal (`cr_proc_method_tail_lit`).

Recursion guard: the parameter spelling (`cr_proc_param_spell`, `wid < 0`) needs
the shared `.call` argument, and `cr_proc_cond_collect` validates branches by
asking their parameters — a cycle. A `check` mode on the collector (0 = record
branch values only) breaks it; the pin uses 1, the spelling and the emission
path use 0.

Validation over all 754 proc-mentioning programs (`scripts/crystal_corpus.sh`):
PASS 49, REFUSED 700, EXITDIFF 1 — the only change against the baseline is
`test_proc_anon_dot_call` REFUSED→PASS, 0 PASS regressions, no new DIFF, no
BUILDFAIL exposure. Manifest delta is exactly that one program (2,662 → 2,663
emitted). `test_proc_universal_return`'s obstacle count halves (16 → 8: its
parenthesised inline lambdas now emit) but its poly ivar keeps it refused.
