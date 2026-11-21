# 2026-11-21 — Ruby's `uniq!` answer in value position (phase n25)

## Hypothesis

`Array#uniq!` removes elements, so "nothing was removed" is exactly "the size
did not change". Binding the receiver once, mutating it, and answering it
against its own previous size therefore reproduces Ruby's
`nil`-when-unchanged / receiver-otherwise answer for both the plain and the
block form, and for the poly receiver routed through `sp_uniq_eql` + `replace`.

The emitter already refuses this shape by name (`the value of a uniq! (Ruby
answers nil when nothing was removed; Crystal answers the receiver)`), so the
question is only whether the positive spelling compiles and agrees.

## Commands and results

`crystal run /tmp/exp/n19/p4.cr` (Crystal 1.19.1):

```crystal
u = [1, 2, 1]
p (__t = u; __n = __t.size; __t.uniq!; __t.size == __n ? nil : __t)
```

answers `[1, 2] / [1, 2] / nil` — byte-identical to CRuby 4.0.9's
`p u.uniq!; p u; p u.uniq!`. The block form
`__t.uniq! { |v| v.downcase }` answers `["a", "B"] / ["a", "B"] / nil`, which
is CRuby's answer too. An empty array answers `nil`.

`/tmp/exp/n19/p6.cr` proves the poly spelling on an emitted element union:

```crystal
m = [1, "1", 2, 1] of Int64 | String
p (__t = m; __n = __t.size; __t.replace(sp_uniq_eql(__t)); __t.size == __n ? nil : __t)
```

gives `[1, "1", 2] / [1, "1", 2] / nil`, CRuby's answer.

## Rejected spelling

A runtime HELPER does not work for the block form:

```crystal
def f(a : Array, &block)
  a.uniq!(&block)
end
f(["a", "B", "b"]) { |v| v.downcase }
```

Crystal 1.19.1 rejects the CALL: `wrong number of block parameters (given 1,
expected 0)` — forwarding a received block into `Array#uniq!` loses the
restriction. The emission is therefore INLINE (a temp per site, through
`g->tmp_seq`), not a gated prelude helper; that also keeps the prelude
untouched, so no whole-corpus re-emission.

## Blast radius (measured at HEAD `d4d5d0c8c`)

20 corpus programs mention `uniq!`: 5 are baselined PASS (`array_eql_strict`,
`int_array_uniq_bang`, `poly_poly_hash_each_value`, `uniq_block`,
`uniq_block_pair_splat`) and keep the statement-position spelling, which is
untouched. Of the 15 refused ones, exactly ONE is refused only by this reason —
`test_array_set_ops_large` (4 sites, all `p u.uniq!`). `test_uniq_bang_block_result`
also has the nil-extension gap store, so it stays refused. The rest are refused
by unrelated obstacles (`insert`, poly ivars, `respond_to?`, `Enumerator`,
`__enum_*` desugar calls).

## Result (landed as phase n25)

`bin/spinel --target crystal test/array_set_ops_large.rb -S > large.cr` (stderr
kept out of the file — the `[spinel-crystal] classes=…` summary is a stderr
line) emits four size-tested sites; `crystal build --release` + the run is
**byte-identical to CRuby 4.0.9**.

All 20 programs re-ran through the corpus harness against the REBUILT
`bin/spinel`: 6 PASS / 14 REFUSED, the only status transition
`test_array_set_ops_large` REFUSED→PASS, **0 regressions**. The emission manifest
delta is exactly ONE row, `-` → digest for that program (2,310 emitted / 9,159,
6,849 refused). Full gate green: agree=129 refuse=16 diverge=0, inventory clean
at 34 rows, `crystal_status.sh --check` PASS.

`test_uniq_bang_block_result`, the other program whose first obstacle was this
one, stayed REFUSED as predicted: its next obstacle is the nil-extension gap
store (`b[4] = 1`).

## Conclusion

Land the inline snapshot for (a) a concrete Array receiver and (b) the poly
receiver the `sp_uniq_eql` arm already takes, keeping the named refusal for the
boxed/pinned `Array(SpValue)` carrier (Ruby's `eql?` on a boxed value is the
parked container rung) and for `uniq!` with arguments. Expected: +1 PASS
(`test_array_set_ops_large`), no PASS regression.
