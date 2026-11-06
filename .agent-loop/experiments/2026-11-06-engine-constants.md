# The RUBY_* engine constants a program reads are defined once, gated on use

(iteration 782, 2026-11-06)

## Item

`test_symbol_id2name_ruby_desc_minmax` (`undefined constant RUBY_DESCRIPTION`)
and the sibling `test_ruby_revision`.

## Measurement

The C backend answers the `RUBY_*` engine constants (builtin_names.c /
codegen_expr.c); the Crystal emitter defined none, so any program reading one
failed to build. Defining them unconditionally would re-emit every program, so
they are emitted only for the names the program actually reads (and does not
itself write). Measured values: `RUBY_DESCRIPTION` → `spinel 4.0.7
[x86_64-linux]`, `RUBY_REVISION` → the C backend's literal, etc.
`RUBY_VERSION`/`RUBY_ENGINE_VERSION` are deliberately NOT emitted: this host's
oracle Ruby is 4.0.6 while the C backend's `SP_RUBY_VERSION` is 4.0.7, so a
program that PRINTS the value (`test_ruby_version_value`) would turn a
BUILDFAIL into an oracle-drift DIFF (measured: it did, so those two names are
skipped and the program keeps its BUILDFAIL).

## Change

A pre-scan collects the `RUBY_*`/`RUBY_PATCHLEVEL` constants the program reads
and does not write (`g.engine_consts`), skipping the version-valued pair; the
helper section emits one Crystal constant per collected name with the C
backend's values.

## Result

Manifest delta exactly 2 programs (vs HEAD), both re-run:
`test_symbol_id2name_ruby_desc_minmax` and `test_ruby_revision`
BUILDFAIL->**PASS**, byte-identical to CRuby. `test_ruby_version_value` keeps
its BUILDFAIL (oracle drift avoided). No PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,694 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 224 / REFUSED 7,207**.

Also measured and reverted this turn: `SpValue` bitwise operators (`|`, `&`,
`^`, `>>`, `<<`) — they changed only `test_bundle_classd_19`, which still needs
three more bundled models (a Float/Integer formatting case and a boxed index
read), and the mutable-String `dup` model behind `test_issue_3172`.
