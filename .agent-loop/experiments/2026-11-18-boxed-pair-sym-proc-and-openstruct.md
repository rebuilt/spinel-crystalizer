# `test_boxed_pair_sym_proc_in_proc`'s union value, and the OpenStruct cluster

Date: 2026-11-18 (driver iteration 35)

## Item I (as assigned): where does the union in `test_boxed_pair_sym_proc_in_proc` come from?

Hypothesis: `pairs(i)` answers an Array/Iterator/Nil union because the
`each_with_index` arm answers nil where the analyzer expects the receiver, or
because of the mixed literal, or the ternary fold.

Commands:

```sh
bin/spinel --target crystal test/boxed_pair_sym_proc_in_proc.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
grep -n 'def pairs' -A 6 prog.cr
```

Result: `def pairs(i : Int64?)` emits `if i == 0 then [[1,2],[3,4]].each_with_index().to_a
else [[5,6]] end`, i.e. the union is exactly the two branches' Array types
(`Array(Tuple(Array(Int64),Int32)) | Array(Array(Int64))`) -- no Nil and no
Iterator. Crystal cannot call a BLOCK-carrying method on a union of two
different Array types: `pairs(i).map { |x| x }` fails with
`type must be Array(Int64), not (Array(Int64) | Tuple(Array(Int64), Int32))`,
because the block's parameter is the union and the block body cannot unify.

Hand-patching BOTH branches to the same `each_with_index().to_a` shape makes it
compile, and then the answers are still wrong:
`p firsts.call(0)` prints `[[1, 2], [3, 4]]` where CRuby prints `[[], [3]]`.
Two further seams are behind the build error:

1. Ruby's `map(&:first)` over a two-value yield calls `first(element, index)` --
   `[1,2].first(0)` is `[]`. The analyzer has an `&:m`-takes-two-values desugar
   (`desugar_enum_pair_lone_param`), but it is gated on
   `bs_enum_yield_count`, which cannot see through a USER METHOD's return
   (`pairs(i)`), so the block keeps `_spx.first`.
2. `pick(1)` answers `[Ev.new(:c)].each` (a blockless Enumerator) and the
   emitted `map` over it is lazy -- `p names.call(1)` prints Crystal's
   `Iterator::MapIterator(...)`.

Conclusion: the program needs the emitted-union MEMBER LIST (a per-member
`case` for a block-carrying call), a two-value `&:m` desugar that reaches a user
method's return, AND the eager-map over a blockless enumerator. PARKED, per the
handoff's instruction; nothing landed for it.

## Meanwhile: the biggest coherent BUILDFAIL cluster is OpenStruct (5 programs)

Commands:

```sh
bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261118-005613
awk '$1=="BUILDFAIL"{print "test/" substr($2,6) ".rb"}' ... > /tmp/bf116.txt
bash scripts/crystal_corpus.sh /tmp/bf116.txt /tmp/bf116 8      # at HEAD
```

Result at HEAD: 113 BUILDFAILs remain (3 of the stale 116 are now PASS), and
the largest first-error cluster is `undefined constant OpenStruct` (5); every
other cluster is <= 2 and 100 are singletons. Of the 39 programs that mention
OpenStruct, 33 are REFUSED for unrelated constructs, 1 PASSes and 5 were the
BUILDFAILs.

Hypothesis: modelling Ruby's OpenStruct as a String-keyed `Hash(String,
SpValue)` plus call-site translation of its member surface is enough for all
five.

Probe of the shapes (the five programs use only these):
`OpenStruct.new`, `OpenStruct.new(hash)`, `o[:k]`, `o[:k] = v`, `o.k`, `o.k = v`,
the value arriving either directly or through a user method whose tail it is
(`Crash#foo`, `Main#parse`).

Measured traps:
* Crystal cannot create a Symbol from a run-time String (`"a".to_sym` is
  undefined), so the table key must be a String and `OpenStruct.new(h)`
  normalizes `h`'s keys with `Hash#transform_keys { |k| k.to_s }`.
* `{a: 1}` in Crystal is a NamedTuple; the emitter spells hash literals
  `{ :a => 1 }`, which is a Hash, so no special case was needed.

Landed (see codegen_crystal.c, `cr_scan_openstruct` / `cr_ostruct_call`):
the scan marks the scopes that construct one and closes over calls (so
`parse -> result` is reached), the locals bound to such a value, and a
`Hash(String, SpValue)` runtime with `sp_ostruct_new/get/put`; a receiver that
may be one has `[]`/`[]=`/`o.k`/`o.k = v` translated, and a name that is an
OpenStruct/Object/Hash method rather than a member is a NAMED refusal.

Result: 5 BUILDFAIL -> PASS, byte-identical to CRuby, over an emission delta of
exactly those five programs; the 33 REFUSED and the 1 PASS OpenStruct programs
are unchanged.
