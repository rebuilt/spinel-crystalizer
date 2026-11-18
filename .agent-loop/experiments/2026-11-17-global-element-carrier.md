# Item C, third slice: the container-element carrier on a GLOBAL slot

Date: 2026-11-17 (driver iteration 20)

## Hypothesis

`test/array_concat_capture_identity` refuses at `$strings[0] << "!"` where
`$strings = [+"a"]`. The carrier helper `sp_boxed_elem_shovel` and the gate
`cr_shovel_recv_boxed_elem` already exist; the missing piece is a new RECEIVER
SPELLING for a global whose slot holds the array literal of handles, plus the
SpGlob slot type (`Array(SpStr)`, since the literal emits `SpStr.wrap` elements
and `Array(String)` rejects them).

## What was built (measured, then REVERTED)

1. `cr_scan_globals` records a global written an array literal of mutable
   handles (`cr_value_is_spstr_array_lit`) in a new `spstr_array_globs` set;
2. `cr_glob_slot_type` spells that global `Array(SpStr)`;
3. `cr_shovel_recv_boxed_elem` accepts a `[]` read over such a global when the
   constant index names a handle element;
4. `cr_read_is_spstr_elem_param` answers for a block over such a global.

Measured with `bin/spinel --target crystal test/array_concat_capture_identity.rb -S`
and `crystal build`. The reduced probe

```ruby
$strings = [+"a"]
$strings[0] << "!"
p $strings[0]; p $strings
```

emits `sp_boxed_elem_shovel(SpGlob.strings.not_nil![0_i64], "!")`, builds, and
prints `"a!"` / `["a!"]` — byte-identical to CRuby 4.0.9.

## Why it was reverted

The manifest delta is exactly one program, and that program goes
REFUSED -> BUILDFAIL, i.e. a named refusal becomes a build error. Two programs
are hit:

- `test/array_concat_capture_identity` next stops at
  `$objects = [Item.new(7)]`: the analyzer types an array literal of USER
  OBJECTS `TY_POLY_ARRAY`, so the SpGlob slot is `Array(SpValue)` while the
  literal is written unboxed (`expected ... Array(SpValue), not Array(Item)`).
  The READ side already boxes (`sp_unbox_i(SpGlob.objects.not_nil![0].sp_send(...))`),
  so this is a pre-existing inconsistency of the boxed-container model, not a
  property of the String carrier. Its third seam is `Array#concat` calling
  `to_ary` on an object argument (`Array(Int64 | String)#concat` rejects
  `ClearStrings`).
- `test/string_container_store_unaffected` line 10 (`$g17 = [s17]` and its
  `each` block) is closed by the change, but the SAME file then stops at
  `$g15 = {a: +"y"}`: a global poly-value hash literal
  (`Hash(Symbol, SpValue)` slot, `Hash(Symbol, SpStr)` literal), and its line 7
  (`$g14 = []; $g14.push(+"y"); $g14.each { |y29| p y29 + "?" }`) already
  CRASHES at run time with `unsupported operand (ArgumentError)` on the boxed
  element.

So the whole family needs the boxed-container model (box a container
LITERAL's elements when the analyzer typed it poly, and dispatch operators on
the boxed element), not another receiver spelling. No PASS is available from
the rung, and shipping it alone downgrades two named refusals to build errors,
so the source change was reverted with the tree left at HEAD.

The unblock for the next attempt: box the elements of a non-empty array/hash
LITERAL written into a `TY_POLY_ARRAY`/poly-value-hash global
(`sp_boxed_arr` is already gated on `uses_widen_boxed`), then `sp_concat_n`
must call `to_ary` on an object argument, then the boxed element's operators
(`+` in the `$g14` line) need `sp_add_any` dispatch.
