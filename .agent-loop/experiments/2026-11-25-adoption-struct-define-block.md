# 2026-11-25 — adoption: why `test_struct_block_anonymous_name` DIFFs (iteration 75)

Run `20261125-153319` (HEAD `6c80703d7`) is measured and blocked from adoption by
one unclassified DIFF: `test_struct_block_anonymous_name` (BUILDFAIL→DIFF: the
`Hash.new(default)` rungs of iterations n102–n104 made the program build). The
inventory must carry a MEASURED disposition, so the cause was reproduced at HEAD
rather than taken from the run's log alone.

## Probe 1 — the whole program, re-run at HEAD

```sh
bin/spinel --target crystal test/struct_block_anonymous_name.rb -S > /tmp/opencode/exp/n105/p.cr
crystal build --release -o p.bin p.cr && ./p.bin > got.out
diff -u test/struct_block_anonymous_name.expected got.out
```

It builds and exits 0 in both languages; stdout is 10 lines where CRuby's is 21.
Every missing line is a `p` **inside** a `Struct.new(...) do ... end` or
`Data.define(...) do ... end` block, and `$kept = self` never runs either —
line 14 answers CRuby's `Point`/`true` as `nil`/`false`. The block's nested
`def show` does work (`"Point(3, 4)"` is printed), so only the block's
*executable* statements are lost.

## Probe 2 — the minimal shape

```ruby
Point = Struct.new(:x) do
  p name              # CRuby: nil (the class is anonymous while the block runs)
  def show = "s#{x}"
end
p Point.name
p Point.new(1).show
```

CRuby: `nil`, `"Point"`, `"s1"`. Emitted program: `"Point"`, `"s1"` — the `p
name` line is gone. One statement, no dependence on the anonymous-name rule
itself: the statement is simply never emitted.

## Conclusion (the inventory row's disposition)

`Struct.new`/`Data.define` with a block runs that block as the new class's body,
with the anonymous class as `self`, at the point of definition. The backend
synthesizes a Struct/Data as a compile-time Crystal type whose body is only
declarations, and the analyzer hands the emitter no runtime class value to run
statements against — the parked **class-value** model. A define block's
non-`def` statements are therefore not executed at all, and no per-call-site
spelling of them exists.

Disposition: `class-value`, **structural**. Not `fixable`: it needs the class
value (the anonymous class object as a first-class, order-aware runtime value),
which is BLOCKERS' parked rung; `cr_emit_struct_defines` (iteration 747) covers
only literal-condition `def`s, which is why the method survives and the
statements do not.

## Adoption measurement

`20261125-153319` vs the committed baseline (`20261125-054408`, 2,277 PASS):
18 status moves — 8 PASS gains (`test_poly_aref_hash_default`,
`test_sub_hash_default`, `test_sub_hash_default_interp`,
`test_sym_hash_default_through_poly_receiver`, `test_sym_int_hash_missing_key_nil`,
`test_lrama_features` REFUSED→PASS, `test_issue_3112` BUILDFAIL→PASS,
`test_poly_compare_recv_before_operand` DIFF→PASS), 9 REFUSED→BUILDFAIL
exposures at each program's own next seam, and this one BUILDFAIL→DIFF.
**0 PASS regressions.** Inventory after the fix: 33 rows (0 fixable, 27
structural, 6 environmental), the new family `class-value` —
`test_poly_compare_recv_before_operand`'s row is removed (it is PASS now),
`test_struct_block_anonymous_name`'s is added.
