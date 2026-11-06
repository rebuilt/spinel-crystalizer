# Struct-block `define_method` under literal conditions (iteration 747,
2026-11-05)

## Item

The third `respond_to?` exposure: `test_struct_block_define_method_cond`.

## Measurement

Even a top-level `Struct.new(:a) { define_method(:x) { a + 1 } }` emitted a
class S WITHOUT x (`undefined method 'x' for S`): the analyzer registers no def
for a Struct block's `define_method`, and the emitter dropped the whole block
body. The test additionally puts the calls under literal conditions (`if
true`, `if 1`, `unless true ... else`, `if false ... elsif true`) and a
literal-symbol `[...] .each { |n| define_method(n) { n } }`.

## Change

`cr_emit_struct_defines` walks a Struct block's statements with a static
condition evaluator (`cr_struct_static_pred`: True/False/Nil/Integer/Float/
literal containers) and synthesizes `def <name>; <one-expression body>; end`
for each live `define_method(:name) { expr }`. `elsif`/`else` chains are
followed; a literal-symbol each whose name and body are the block parameter
defines one method per symbol answering that Symbol. A condition that is NOT
statically known is a named refusal (defining or not would silently pick a
branch). The synthesized names are recorded in `struct_defs` so the
`respond_to?` fold answers for them. The methods are emitted with
`g->cur_class` set to the Struct class, so member readers in the body resolve.

## Result

Manifest delta exactly ONE program: `test_struct_block_define_method_cond`
REFUSED→**PASS**, byte-identical to CRuby (`2,3,4,:p,:q,false,false`).
`test_struct_block_define_method_cond_unused` (a define_method under a runtime
`ENV` condition inside a method nothing calls) keeps its refusal. No PASS
regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32 rows
with the stale `display` row, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD expected: **PASS 1,653 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 264 / REFUSED
7,209**.
