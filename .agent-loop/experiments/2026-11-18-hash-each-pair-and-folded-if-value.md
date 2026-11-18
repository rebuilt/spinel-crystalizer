# Hash `each_pair` and the folded-`if` SELF-RETURN value — Item G slice 1

Date: 2026-11-18 (driver iteration 31)

## Hypothesis

Iteration 30 turned `test/iterator_tail_returns_receiver.rb` REFUSED -> DIFF with
its lambda arm, but the two divergent lines are not the lambda:

- `def ep(h) = h.each_pair { |k, v| nil }` answers nil in the emitted program,
  the hash in CRuby;
- `def each006(h) = if true then h.each { |k, v| nil } else h end` answers nil
  too.

`each_pair` is in `cr_iter_returns_self`, so the suspicion was that an earlier
arm consumes the call before `cr_emit_self_return_wrap` runs, and that the
folded `if` emits the taken branch as a discarded statement.

## Measurement

`/tmp/exp/g1` (the target program, both divergent lines present):

```
ruby prog.rb > ref.out; crystal build prog.cr; ./prog.bin > got.out
diff -u ref.out got.out
  -{"a" => 1}   (each006)
  -{"a" => 1}   (ep)
  +nil
  +nil
```

Emitted at HEAD:

```crystal
def each006(h006 : Hash(String, Int64))
  h006.each() do |k006, v006|
  nil
end
end
def ep(h : Hash(String, Int64))
  h.each do |k__bp2ep_6, v__bp2ep_6|
  nil
end
end
```

Two independent causes:

1. `ep`: the `Hash#each_pair` alias arm in `cr_emit_call_special` emits
   `recv.each` and returns before `cr_emit_self_return_wrap`, so the value
   position never gets the `tap` wrapper.
2. `each006`: `cr_emit_if_folded` emits the taken branch through `cr_emit_stmts`,
   and `cr_emit_stmt` decides value position from `id == g->tail_value` -- but
   the body tail here is the IfNode, not the branch's `each`, so `ctx.value` is
   0 and the wrap is skipped.

## Change

- The `each_pair` arm wraps the call in `(<recv>).tap { |r| r.each do … }` when
  `g->cur_ctx.value` and the block cannot `break` (a break value is the Ruby
  answer; `tap` cannot express it).
- `cr_emit_if_folded` names the taken branch's single statement as the new
  `g->fold_tail`; `cr_emit_stmt` treats it as a value position. `fold_tail` is
  deliberately NOT `tail_value`: the body-tail rule is what suppresses the
  nil-tolerant `[]?` for a trailing index read, and a folded branch read must
  keep that tolerance (a first version reused `tail_value` and silently changed
  `test_splat_typed_scalar_into_builtin`'s emission from `__splr87[0]?` to
  `__splr87[0]`; harmless there because the index is in range, but the wrong
  rule in general).

## Result

Target program is byte-identical to CRuby. The 20-program iteration-30 set
moves 12 PASS / 5? BUILDFAIL / 2 DIFF -> 13 PASS / 6 BUILDFAIL / 1 DIFF: the
only transition is `test_iterator_tail_returns_receiver` DIFF -> PASS (the
experiment note's "5 BUILDFAIL" was a miscount; the list had six names).

Manifest delta is exactly that one program. Full gate green
(agree=122 refuse=17 diverge=0).
