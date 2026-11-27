# 2026-11-27 — `MatchData#values_at` (n143)

Item: 4 corpus programs refuse on ONE reason at EVERY site —
`method 'values_at' is not available on this receiver (Crystal's MatchData has
no values_at)` — `test_matchdata_values_at_range` (5 sites),
`test_matchdata_values_at_arg_order` (4), `test_matchdata_values_at_named` (5),
`test_matchdata_values_at_open_range` (17). A fifth,
`test_matchdata_values_at_byteoffset`, refuses first on `byteoffset`, so it is
not this item.

## Hypotheses measured before writing code

H1 — Ruby's group index space is Crystal's. **DISPROVED.** With
`/(?<a>x)(y)(?<b>w)/.match("zxyw")` Ruby answers `size == 3` and
`captures == ["x", "w"]` (only NAMED groups, when the pattern names any), while
Crystal answers `size == 4` and `captures == ["x", "y", "w"]` (every group).
So a Ruby index must be mapped to a Crystal group number.

H2 — the mapping is "named groups in group order". **CONFIRMED**, from
`Regex#name_table` : `Hash(Int32, String)` in group order (probe
`vc1.cr`: `/(?<a>x)(?<a>y)/` → `{1 => "a", 2 => "a"}`, so DUPLICATES are kept
as separate index steps and the LAST one wins for a name, matching Ruby's
`values_at(:a) == ["y"]`). `named_captures` cannot be used for the index space
(it collapses duplicates) but IS the right source for a NAME value, because it
answers nil for a named group that did not participate
(`/(?<a>x)(?<b>y)?/.match("x").values_at(:b) == [nil]`).

H3 — Ruby's integer form counts from the end like Array's. **DISPROVED**:
`values_at(-1) == [nil]` for every pattern, negative and non-negative alike.
The rule is `i < 0 → i += size` (which lands back below 0) → nil.

## CRuby 4.0.9 measured surface (probe `vp1.rb`)

- index space `n` = 1 (whole match) + (`name_table.empty?` ? every group :
  one step per NAMED group, in group order, duplicates separate).
- `values_at()` → `[]`. Integer/Float key `i`: `i < 0 → i += n`, then nil
  unless `0 <= i < n`; so `values_at(0)` is the WHOLE match and `values_at(2)`
  is the second named step. `values_at(1.5) == ["x"]` (truncated).
- Range key: `lo = r.begin.nil? ? 0 : to_int(r.begin)`; `lo += n` if negative
  and a `begin` was given and it is still negative →
  `RangeError: `<range to_s>` out of range` (Ruby's `Range#to_s` with no space
  for a literal range, and the beginless form renders a leading space).
  `last = r.end.nil? ? n - 1 : to_int(r.end)`; with a `end`,
  `last += n if last < 0` (NO error below), then `last -= 1 if excludes_end?`.
  The walk is `lo.upto(last)` INCLUSIVE, emitting `gs[i]` or nil outside
  `[0, n)` — there is NO clamp to `n`, which is why `1..9` answers 9 entries,
  `6..7` answers `[nil, nil]`, `4...` answers one entry, `..-6` answers `[]`
  and `2..1` answers `[]`.
- Unknown name → `IndexError: undefined group name reference: X`; a name the
  pattern has → its group's String or nil; a duplicate name → the LAST group.
- nil key → `TypeError: no implicit conversion from nil to integer`;
  Symbol/Array/TrueClass key → `TypeError: no implicit conversion of <Name>
  into Integer` (Ruby's class name, which `sp_conv_name` renders).
- A `raise`d error escapes `values_at` (the arg-order test proves the whole
  argument list is evaluated before the resolution), and a range's
  begin/end are converted with `to_int` (`values_at((1..2).begin .. 3)`).

## Crystal 1.19.1 facts (probes `vc1.cr`, `nt.cr`, `te.cr`)

- `Regex#name_table` is public and group-ordered; a method OF `MatchData` can
  read `@regex.name_table` and `@regex.source` — a top-level helper cannot
  ("this 'name_table' is private"), so the translation is a gated
  `struct Regex::MatchData` reopen with a method `sp_rb_values_at`.
- `m[i]?` indexes the FULL group space (0 = whole match) and answers nil
  outside it; `m.named(name)` RAISES for an unknown name, so the unknown-name
  test is done against the name list first.
- Crystal has `IndexError` and `RangeError` but NO `TypeError`, so the emit
  declares `class TypeError < Exception` when a program needs it (duplicate
  declarations of the same supertype are legal — measured — but the emit is
  guarded by `comp_class_index(g.c, "TypeError") < 0` anyway).
- The emitted program already declares `class IndexError < Exception` and
  `class RangeError < Exception` under their own gates; they are
  Crystal-compatible for `rescue` and for `sp_std_error?`.

## Design

- Keys arrive as ONE Crystal array literal, `recv.sp_rb_values_at([k1, k2, …])`,
  so every argument is evaluated (in Ruby's order) before any group is read.
- The array is element-typed with `String | Symbol | Int | Float | Range` only
  when a key of that kind needs its real type; a nil key is the literal `nil`,
  an unresolvable kind is `sp_box(value)`, which the helper's catch-all arm
  turns into Ruby's TypeError.
- Receiver: `(<recv>).not_nil!` (Ruby's NoMethodError on nil comes from a
  missing method, not from a nil MatchData), plus `.as(Regex::MatchData)` when
  the emitter's spelling may be a `Tuple` (a mixed array-literal element).
- Claimed only for a `comp_ntype` `TY_MATCHDATA` receiver with no program
  method of the name; a block, a splat/block-pass argument, or an argument the
  emitter may spell as an `SpValue` is refused BY NAME. The arm claims EVERY
  `values_at` on that receiver (translate or refuse), so nothing can fall
  through to a native call that cannot build. `argc == 0` is `Array(String |
  Nil).new`. A `TY_STRBUF` (mutable-String) key is converted with `.to_s`,
  which is exactly Ruby's `to_str` for a String.
