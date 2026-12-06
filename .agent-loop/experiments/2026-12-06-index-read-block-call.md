# 2026-12-06 — an index read on a block-form call (n293)

## The item and its premise

`## NEXT` named "an index read on a `do … end` call — 11 sole-obstacle programs",
with iteration 231's comment as the design constraint: *Crystal cannot parse
`end[0]`, and parenthesizing builds a divergent program*. Both halves turned out
to be wrong as stated, and the census changed the shape of the rung.

## Census (not a hypothesis — the emitted logs)

All 9,159 programs were re-emitted with `SPINEL_CRYSTAL_WHYS=1` into
`/tmp/opencode/n291/why` (the n291 frontier run); the 11 programs whose log names
exactly ONE distinct obstacle, the index read, were read one by one at their
indexing line. **None of them indexes a self-returning iterator** — which is what
the handoff predicted (phases 483/617/656's `(t = recv; …; hit ? v : t)` / `tap`
wrap). The receivers are:

| program | the index read | receiver | value | verdict |
|---|---|---|---|---|
| `test_range` | `(0..3).map { \|i\| i * 10 }[2]`, `(0...3).map { \|i\| i }[2]` | literal Range | Array | **PASS** |
| `test_default_call_name_body_local` | `def h(a, b = [a].map { _1 * 2 }.first, …)` | literal Array | Array | **PASS** |
| `test_toplevel_include_yield_value_tail` | `[3].map { \|x\| twice { x } }.first` | literal Array | Array | claimed → **DIFF** (see below) |
| `test_block_local_widens_map_result` | `ws.select { … }.last[0]` | LOCAL (a parameter) | Array | refused |
| `test_issue_3235` | `a.map { \|v\| v }.first.round(2)` | LOCAL | Array | refused (canary) |
| `test_string_range_walk_upto` | `("a".."bb").to_a.last(3)`, `r.first(3)` | a `to_a` CALL / LOCAL | Array | refused (canary) |
| `test_hash_pair_array_value_mutation` | `g.max_by { \|k, v\| v.size }.last << 4` | LOCAL Hash | — | refused |
| `test_bundle_hash` | `h1.transform_keys { \|k\| k }["alpha"]`, `{a: 1}.transform_values { }[:c]` | call / Hash literal | Hash | refused |
| `test_builtin_iter_block_stragglers` | `Hash.new { _1[_2] = _2 * 2 }[3]` | block-form default Hash | — | refused |
| `test_issue_2925` | `table.find { \|l, _\| l == t[-1] }[1]` | literal Array | `Int64 \| Nil` | refused |
| `test_issue_2936` | `UNITS.find { \|l, _\| l == label }[1]` | constant Array | `Int64 \| Nil` | refused |

`.first` / `.last` are not a separate surface: the analyzer lowers them to this
same index read, so one arm covers all three spellings.

## Probe 1 — the parse (kills the comment's premise)

Crystal here is **1.19.1** (not 1.21 as the comment says) and it *does* parse the
postfix after a closing brace (`/tmp/opencode/n293/p1.cr`):

```crystal
puts [10, 20, 30].map { |q| q }[1]     # -> 20, parsed as (.map{ })[1]
```

What does not parse is exactly what the comment described for `do … end`, and the
reason is the emitter, not the grammar: `cr_emit_block` closes a `do` block with
`end\n`, and a line-initial `[` opens a NEW expression
(`/tmp/opencode/n293/noff/work/test_range.cr:1918`:
`Error: expecting token ')', not '['` on the `end` + `[2_i64]?` pair).

## Probe 2 — the spelling that builds (`/tmp/opencode/n293/p2.cr`)

A leading-dot call after `end\n` is a continuation, and Crystal's index operator
is a method:

```crystal
a = [10, 20, 30].map do |q| q end .[](1)     # -> 20
b = [10, 20, 30].map do |q| q end .[]?(9)    # -> nil (no raise)
```

So the rung's emission is the **dot call**, `.[](` / `.[]?(` … `)`, chosen over
parenthesizing because the parenthesized form is the shape the existing comment
measured as BUILDING divergent programs, and because the dot form keeps every
other `end`-terminated emission rule untouched.

## Probe 3 — what a naive arm costs

Disabling the refusal (claiming EVERY block-call index receiver) over the 11:
**0 PASS, 8 BUILDFAIL, 3 REFUSED** (`/tmp/opencode/n293/noff`). The refusal was
never the only thing protecting those programs; the *value* is what has to be
right. That is why `cr_idx_blk_value` is gated on three facts:

1. the receiver call's own receiver is a **literal `ArrayNode` or `RangeNode`**
   (both measured canaries have a LOCAL or a `to_a` CALL there),
2. the call's analyzer type **is an array kind** (`find { }[1]` and the Hash
   transforms fail here — their value is nilable or a Hash),
3. the name is a **materializing** iterator (`map`/`collect`/`select`/`filter`/
   `reject`/`filter_map`/`flat_map`/`collect_concat`/`grep`/`zip`/`sort`/
   `sort_by`/`compact`/`uniq`/`reverse`/`take_while`/`drop_while`) — Ruby builds
   a new Array there and Crystal's answer for that name is the same eager Array,
   whereas `each`/`each_with_index` answer Nil in Crystal and the RECEIVER in
   Ruby (that is iteration 231's real finding).

Plus the read itself must be a single-argument index (`argc == 1`) and carry no
block of its own.

## Result

`bash scripts/crystal_corpus.sh /tmp/opencode/n293/idx11.txt /tmp/opencode/n293/gate11 4`:
**PASS 2 / DIFF 1 / REFUSED 8**, where all three movers were REFUSED at baseline
and both canaries (`test_issue_3235`, `test_string_range_walk_upto`) keep the
named refusal, now worded "an index read on a `do ... end` block call (its value
is not the collection Ruby answers: Crystal's iterator answers Nil, and the read
itself builds only as `.[](i)`)".

## The DIFF is a pre-existing seam, isolated

`test_toplevel_include_yield_value_tail` builds and prints nothing: its first
statement, `check("raising block") { raises? { raise DbErr, "boom" } }`, raises
`FAIL: raising block` where CRuby prints `ok raising block`. Isolated —
`head -34` of the program (`/tmp/opencode/n293/t1.rb`) has **no index read at
all**, emits `t1.cr:1916-1923` as

```crystal
check("raising block") do
  raises?() do
  raise(DbErr.new("boom"))
  nil
end

  nil      # <- the block's tail is the call; the value form is not taken
end
```

and fails the same way at `t1.cr:1888`. So the block-tail VALUE form for a bare
call that carries its own block is the program's real first obstacle (its own
header describes exactly that bug), the whole-program refusal at line 50 had been
hiding it, and the index rung only moved the program to its next seam. The step
does not ship a *new* wrong answer; it drops a refusal that was hiding one.
Inventory row owed at the next adoption:
`test_toplevel_include_yield_value_tail	yield-value	structural` — it cannot be
added now, `crystal_diff_inventory.sh` fails a row whose program is not a DIFF in
the newest measured run (verified: "stale inventory row(s)").

## Probe 4 — the DIFF's cause, named (the next item's diagnosis)

`cr_emit_block`'s raise-only tail arm (`src/codegen_crystal.c:28500-28508`) appends
`nil` so a block whose tail raises has a type to infer. Its predicate,
`cr_subtree_has_void_call` (`:27607`), walks **every** ref of the tail node:

```c
if (nt_kind(g->nt, id) == NK_CallNode && comp_ntype(g->c, id) == TY_VOID) return 1;
int nr = nt_num_refs(g->nt, id);
for (int i = 0; i < nr; i++) if (cr_subtree_has_void_call(...)) return 1;
```

so a `raise` that lives inside a **nested block of the tail call** counts as the
tail's own void value. Ruby's block's value belongs to the block: `raises?() do
raise DbErr end` answers `true`, and the enclosing `check`'s block must answer
`true`, not `(Bool | Nil)`. The arm must not see through a `block` ref.

## Conclusion

Land the dot-call spelling for the materializing-iterator-over-a-literal shape:
**2 REFUSED→PASS**, **1 REFUSED→DIFF** at a pre-existing seam, 8 refusals kept,
manifest delta exactly those 3 new-emit rows (2,859 → 2,862 emitted, refusals
6,300 → 6,297), full gate green.
