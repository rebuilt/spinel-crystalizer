# 2026-10-28 — the "exception class has no Crystal equivalent" frontier is a raise-site rung, not a name table

## Hypothesis

The obstacle survey's second-largest *sole-obstacle* bucket (128 programs,
`the exception class 'X' has no Crystal equivalent`) looked like a pure naming
gap: Crystal 1.21 has only ~11 exception classes, Ruby has ~40, and the emitter
REFUSES an unmapped class in a `rescue` clause / `raise` argument instead of
guessing. If the prelude defined each missing Ruby class under its Ruby name
with Ruby's parent where both ends exist, and `cr_exception_name` mapped the name
to itself, those programs would stop being refused and the ones whose rescue
clause is never exercised (or is exercised by a class we now raise exactly)
would become PASS.

## What was measured first (no source change)

Over the whole 7,939-program list with `SPINEL_CRYSTAL_WHYS=1`:

- 1,412 programs name at least one unmapped exception class;
- 166 are **sole-obstacle** (every reason line is an exception-class refusal,
  a superset of the survey's 128 after also allowing several such classes);
- per-program distribution of the sole-obstacle set: `NoMethodError` 96,
  `TypeError` 65, `NameError` 35, `Math::DomainError` 13, `RangeError` 11,
  `SystemStackError` 5, `SystemExit` 5, `FrozenError` 4, `FloatDomainError` 3,
  `Errno::EAGAIN` 3, `LocalJumpError` 2, `Errno::ENOTSUP` 2, `Errno::ENOENT` 2,
  `Wrap::Digest::DigestError` 1;
- **every** mention of one of those classes in those 166 sources is inside a
  `rescue` clause. There is no "raise-only" subset: the classes are there to
  *catch* errors, not to be constructed.

Crystal's stdlib probe: `EOFError`, `LoadError` and `NotImplementedError` exist
only as `IO::EOFError`, `Crystal::Loader::LoadError` and the top-level
`NotImplementedError`; every other Ruby name is free at top level. The
`class NoMethodError < NameError` / `EOFError < IOError` / `FloatDomainError <
RangeError` / `LoadError < ScriptError` / `Interrupt < SignalException` /
`FrozenError < RuntimeError` declaration block compiles and its inheritance is
honoured by Crystal's `rescue e : X`.

## Prototype (source patch, since a refused program emits no `.cr`)

1. `src/crystal_runtime.h` (`CR_RUNTIME`, always emitted): the 24-class block
   above plus `module Math; class DomainError < Exception; end; end`.
2. `cr_exception_name`: a `ruby_only[]` table returning the same name.

Measurement: the 166 sole-obstacle programs through
`scripts/crystal_corpus.sh /tmp/exp/exclass/sole-list.txt /tmp/exp/exclass/run 12`.

```sh
bash scripts/crystal_corpus.sh /tmp/exp/exclass/sole-list.txt /tmp/exp/exclass/run 12
awk '{print $1}' /tmp/exp/exclass/run/results.txt | sort | uniq -c | sort -rn
```

## Result

| verdict | count |
|---|---|
| PASS | **2** |
| DIFF | **20** |
| BUILDFAIL | **100** |
| REFUSED | 43 |
| HANG | 1 |

The 2 PASSes are `test_array_unresolved_inspect_no_segv` and
`test_string_hash_fresh_value_compat`. The 20 DIFFs are programs that build and
then diverge — they are exactly the programs whose rescue clause had to fire,
and in Crystal the corresponding error is still a *Crystal* class
(`ArgumentError`, `IndexError`, `IO::Error`, a compile-time method error), so the
Ruby-named class is never raised and the handler does not run. The 100
BUILDFAILs are the next seam (100 new M3 rows for no PASS gain); 8 of them are
also a collision the prelude must not create:

```
Error: superclass mismatch for class NoMethodError (Exception for NameError)
```

— a user program writes `class NoMethodError < StandardError` itself, and
`cr_exception_superclass` maps `StandardError` to `Exception`, so an
unconditional prelude class shadows it.

## Conclusion — reverted, and the refusal stands

The refusal is not a naming gap. A Ruby program names these classes to catch the
error that some *operation* raises, and the Crystal backend raises Crystal's own
class at every such site. Mapping the name without changing the raise sites
converts REFUSED into a silent divergence (20 measured) or into new M3 debt (100
measured) for +2 PASS. A sound version is two things this rung cannot do
locally:

1. **raise-site fidelity** — every runtime/emitter path that Ruby answers with
   `NoMethodError` (nil receiver, undefined method through a boxed value),
   `TypeError` (`Array#+` with a foreign operand, `Integer()`), `FrozenError`,
   `NameError` (`Object.const_get`), `RangeError` (`Integer#+` overflow) must
   raise the Ruby class. That is a runtime-wide change, so it moves every
   emitted program (and the manifest) and must be validated by a full corpus run;
2. **conditional, non-shadowing emission** — emit a class only when the program
   names it and only when the program does not define it itself.

Both patches were reverted (`git checkout src/crystal_runtime.h
src/codegen_crystal.c`); the tree is clean and `bin/spinel` rebuilt from the
committed sources. No counts changed: PASS 994, DIFF 71, BUILDFAIL 305,
REFUSED 6,563 expected against the adopted 969 baseline.
