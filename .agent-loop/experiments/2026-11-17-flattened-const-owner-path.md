# 2026-11-17 — a flattened constant read through a qualified path

Item: (n2) the nested-class/constant emitted name, `test/compact_path_builtin_parent_const_reads`
(BUILDFAIL -> PASS).

## Hypothesis

`p Regexp::Syntax::Token::All` emitted `Regexp::Syntax::Token::Syntax__Token__All`
and Crystal reported `undefined constant`. The analyzer rewrites a colliding
qualified constant read to the constant's registered flattened name
(`Syntax__Token__All`) while the ConstantPathNode keeps the written parent path;
`cr_emit_const_path` walks that parent and then writes the leaf verbatim, so the
declaration (`Syntax::Token::Syntax__Token__All`, because the modules are emitted
without the `Regexp` segment) and the read disagree.

## Command / result

```
bin/spinel --target crystal test/compact_path_builtin_parent_const_reads.rb -S
crystal build --release
```

Before: `Error: undefined constant Regexp::Syntax::Token::Syntax__Token__All`
(plus the same shape for `PROPS`, `Report::All`, and the `Shadow.read` path).

## Change

In `cr_emit_const_path`, after the flattened-class-leaf arm: a leaf that carries
`__`, is NOT a registered class, and whose owner `cr_const_owner_of` can name,
is emitted as `<owner emitted name>::<leaf>` — the same spelling the bare
ConstantReadNode arm already used. The owner walk is the same one, so a constant
declared inside `module Shadow::Regexp::...` takes that full owner path too.

After: the emitted reads are `Syntax::Token::Syntax__Token__All`,
`Syntax::V1_9_1::Syntax__V1_9_1__PROPS`, `Report::Report__All`, the `Shadow`
path inside its own module, and `prog.bin` is byte-identical to CRuby
(`diff -u ref.txt got.txt` empty).

## Regression proof

`bash scripts/crystal_emission_manifest.sh generate` changed exactly one hash
(2,165 emitted / 9,159, same totals) — the target program. A one-program
`crystal_corpus.sh` run reports PASS. `scripts/crystal_agent_gate.sh` green
(ledger agree=117 refuse=17 diverge=0; inventory 32 rows).
