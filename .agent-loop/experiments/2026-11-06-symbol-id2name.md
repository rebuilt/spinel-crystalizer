# Symbol#id2name is to_s, including through a fresh literal cast (iteration
760, 2026-11-06)

## Item

The BUILDFAIL singleton `test_boxed_symbol_id2name_user`
(`[:sym, Named.new][0].id2name`).

## Measurement

`Symbol#id2name` is Ruby's symbol name; Crystal spells it `to_s`. The
translate rule needed the receiver's static kind: a definite Symbol, OR the
fresh-literal index read the emitter casts to Symbol (`[:sym, Named.new][0]` is
typed a union by the analyzer but emitted `.as(Symbol)`). A program class's own
`id2name` (a def or attr_reader) keeps its method through the user-method gate.

## Change

`cr_translate_name` maps `id2name` → `to_s` for a `TY_SYMBOL` receiver or a
fresh-array-literal constant-index read whose selected element is a SymbolNode
(`cr_fresh_read_symbol`).

## Result

Manifest delta 2 programs: `test_boxed_symbol_id2name_user` BUILDFAIL→**PASS**,
byte-identical to CRuby (`"named"`, `"held"`, `"sym"`, `"sym"`), and one
recorded REFUSED→BUILDFAIL exposure
(`test_symbol_id2name_ruby_desc_minmax`). No PASS regression, no new DIFF.
Gate green (manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,669 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 248 / REFUSED 7,208**.
