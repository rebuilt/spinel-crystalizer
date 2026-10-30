# `Hash.new(default)` in value position (iteration 274)

## Hypothesis

The 14 sole-obstacle programs under "Hash.new(default) in value position" are
first-binding locals whose ANALYZER type is already a concrete `Hash(K, V)`, but
the decl wedge only pins what the analyzer left unresolved (`lt == TY_UNKNOWN`),
so the RHS reaches the value-position refusal. Emitting
`Hash(K, V).new(default)` when the default's kind is V should clear them.

## Experiment

Change 1 (measured, reverted): in the local-write wedge after `lt`/`wedge_ok`,
claim `hdefarg >= 0 && cr_hash_kv(lt, &kt, &vt) && comp_ntype(hdefarg) == vt`
and emit `name = Hash(K, V).new(default)`.

Command:

```sh
make -j"$(nproc)" bin/spinel
# 79 corpus programs whose SPINEL_CRYSTAL_WHYS=1 output contains the reason
bash scripts/crystal_corpus.sh /tmp/exp/hashnew-default/subset.txt /tmp/exp/hashnew-default/run 4
```

## Result

79-program targeted run: **REFUSED 77, DIFF 1, BUILDFAIL 1** (baseline for the
subset: 79 REFUSED). Only two programs changed:

- `test_sub_hash_default`: REFUSED → **DIFF**. The hash now emits, and the
  program then exposes a second seam: Crystal's `String#gsub(pattern, hash)`
  ignores the hash's default value for an unmatched key (`"hello".gsub(/[el]/, h)`
  prints `hello`/`heo` where CRuby prints `he?lo`/`he??o`). The rung needs a
  default-preserving sub/gsub hash helper.
- `test_string_conformance_wave2`: REFUSED → **BUILDFAIL**; it additionally
  needs string index-range assignment (`z[..1] = "HE"`).

The other 12 sole programs do not even reach the new arm: their `Hash.new(default)`
is a method return value (`def mk_str; Hash.new(""); end`), a class-constant
receiver (`h = Hash; h.new(9)`), a ternary arm (`true ? Writer.new :
Hash.new("")`), an argument to `.default(...)`, or a symbol-keyed hash whose
analyzer kind is poly. The call node carries `TY_UNKNOWN` and has no `parent`
ref, so the concrete local type is only reachable from the enclosing write node.

## Conclusion

The plan is **disproved as a one-arm rung**: a concrete-spelling arm yields no
PASS, adds a DIFF and a BUILDFAIL, and the bucket's actual blockers are four
different seams (default-preserving sub/gsub, `.default`/`.default_proc` on
non-local hashes, union receivers, and context back-propagation for value
positions). Reverted; source unchanged at iteration 273's commit. The bucket
needs either the sub/gsub default helper first (with `test_sub_hash_default`
as its canary) or the boxed value-position fallback as a separate rung.
