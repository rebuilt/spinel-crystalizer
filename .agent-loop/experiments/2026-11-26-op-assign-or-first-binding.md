# 2026-11-26 — op-assign-or (`||=`) on a local nothing else binds (n136)

## Item
`STATE.md ## NEXT` bucket: `LocalVariableOrWriteNode` + `InstanceVariableOrWriteNode`
("op-assign-or"). The emitter has arms for `NK_LocalVariableOperatorWriteNode`
(x op= v) and `NK_GlobalVariableOrWriteNode` ($g ||= v) only; every Or/And write
on a local, ivar, index or call falls through to the default refusal whose
reason is the raw Prism node-kind name.

## Census (own, this turn — the handoff's counts were stale)
Per-program `SPINEL_CRYSTAL_WHYS=1` over all 9,159 programs (logs kept under
/tmp/opencode/n110/ this session; /tmp is volatile). Sole-obstacle counts:
LocalVariableOrWriteNode 8, InstanceVariableOrWriteNode 7, IndexOrWriteNode 7,
LocalVariableOperatorWriteNode 4, LocalVariableAndWriteNode 3, CallOrWrite 2,
CallOperatorWrite 2, InstanceVariableOperatorWrite 1, IndexAndWrite 1,
CallAndWrite 1. (The handoff's "24" was the union of all op-write kinds.)

Local-or bucket: array_arg_through_sequence, block_local_fresh_per_iteration,
class_eval_text_own_local, empty_array_value_write_slot,
enum_ctor_receiver_root, local_or_write_first_assign,
nil_local_or_assign_empty_container_return, or_write_scalar_nil.

## Crystal probes (/tmp/exp/n110cr/*.cr, Crystal 1.21)
1. `p(x ||= 5)` with no earlier `x` — COMPILE ERROR: `'||=' before definition
   of 'x'`. This is why "first use is an op-assign-or" is a BUILDFAIL-class
   shape even though it is the common Ruby idiom.
2. `x = 3; x ||= 5` prints 3 (no re-assign).
3. `x = nil; x ||= "z"` prints "z" — a nil-initialized var RETYPES, so
   `@a = nil; @a ||= x` ivars build (the ivar bucket's error was the missing
   `initialize`, not the `||=`), and `x : String? = nil; x ||= "z"` also works.

## Ruby probe
`x ||= v` reads x, and x is nil until its first assignment — every binding
kind (write, parameter, pattern capture, rescue/for/masgn target) counts, and
block parameters are re-bound per iteration. So when the `||=` is the ONLY
binding of the name in the whole program, Ruby assigns `v` every time the code
runs, and emitting a plain `x = v` is exactly Ruby's answer — in statement
position and in a body tail (Crystal's assignment expression answers its value
too). A block-local `||=` whose block re-runs is therefore also the plain
write (each entry starts at nil again).

## Design (the smallest safe slice)
New arm `case NK_LocalVariableOrWriteNode` in `cr_emit_stmt`. It fires only when
- `cr_local_only_binding(g, name, node)`: no OTHER node binds the local —
  scans the node table for the four `LocalVariable*Write` kinds,
  `LocalVariableTargetNode` (rescue/for/masgn targets), `MatchWriteNode`,
  and every parameter kind (Required/Optional/Rest/KeywordRest/Block/
  OptionalKeyword), comparing `name`; and
- the RHS subtree does not READ the local (`x ||= x + 1` would emit an
  undefined-variable read — refused conservatively, depth-bounded walk that
  answers "reads" when it runs out of depth).

Emission follows the file's existing single-node view precedent
(`cr_selfres_active` / `cr_setter_val_active`): set a file-scope view id,
recurse into `cr_emit_stmt` with the SAME node, and the dispatch maps
`k = NK_LocalVariableOrWriteNode -> NK_LocalVariableWriteNode` for exactly
that id, so the whole (3,500-line) local-write arm — declaration, pins, gap
model, boxed-carrier decision — runs unchanged.

Everything else keeps the named refusal: value-position spellings (they route
through `cr_emit_expr`, untouched), ivars (their bucket's remaining seams are
the nil READs — `cr_ivar_written_nil` does not count OrWrite as a write, and
several want `@x.nil?`/`to_i` on the read — a nilable-ivar model rung, not
this one), `Index*`/`Call*` writes (nil-extension / dispatch rungs).

## Expected
Statement-position gains among the sole-obstacle programs (array_arg...,
block_local_fresh..., class_eval_text..., enum_ctor..., local_or_write_first...)
with the two-write and value-position ones (nil_local_or_assign...,
empty_array_value...) staying refused. Exposures are possible: the plain-write
arm may route some program into a pin the analyzer did not predict (the
manifest delta is the blast radius; every changed program re-runs).

## Result
(append below after the measured run)

LANDED. Manifest delta exactly 2 programs (2,436 emitted / 6,723 refused of
9,159): `test_nil_local_or_assign_empty_container_return` REFUSED→**PASS**
(byte-identical vs CRuby 4.0.9) and `test_array_arg_through_sequence`
REFUSED→BUILDFAIL (exposure: its next seam is `sp_store_any` on a literal Array
held by a block — the boxed-container model — nothing to do with `||=`). The
programs that stayed REFUSED each keep a named reason: block-local
per-iteration reset (98), a class_eval text lowering with its own `+=`
ordering bug, a slot-write scan, an enumerator ctor, and `while memo ||=`'s
per-entry nil. Full gate GREEN (agree=141 refuse=16 diverge=0, inventory clean
at 34, manifest PASS). Expected adoption: PASS 2,314 / DIFF 34 / EXITDIFF 2 /
BUILDFAIL 86 / REFUSED 6,722.

