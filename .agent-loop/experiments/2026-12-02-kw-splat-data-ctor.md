# 2026-12-02 — a statically resolvable `**` splat into a Data constructor

Item: `test/data_new_kwsplat` (the keyword-splat member of the n184 keyword-hash
bucket).

## Hypothesis

Both refusing sites are `Point.new(**h)` / `Point.new(**{...})`. Crystal has no
`Hash` splat (`**` needs a NamedTuple), so the only spelling of Ruby's call is
the resolved keyword form `Point.new(x: …, y: …)`. The splat source is a
symbol-keyed hash LITERAL in both sites, so the member/value pairs are known
statically.

## Measurement

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/data_new_kwsplat.rb -S
spinel-crystal-why: a keyword-argument hash in a positional position
spinel-crystal-why: a keyword-argument hash in a positional position
[spinel-crystal] classes=1 methods=0 poly_sites=0 unsupported=2
```

The Data class's members are typed POLY here (the only constructor sites are
splats, which the analyzer cannot see through), so the emitted slots are
`SpValue` and the call site boxes with `sp_box`, exactly as the keyword arm does.

## Design (what is claimed, and why the gates are needed)

`cr_kw_splat_static_pairs` resolves a `KeywordHashNode` that carries at least
one `AssocSplatNode`: a plain assoc names its member by a literal Symbol, and a
splat splices a `HashNode` written inline or reached through
`cr_local_single_write_value`. Claimed only when the resolved list names every
member exactly once.

Every value must be a side-effect-free literal of an IMMUTABLE Ruby kind
(`cr_kw_splat_value_static`: Integer/Float/Symbol/nil/true/false): Ruby
evaluates the source hash where it was written, while inlining re-evaluates the
value expression at the call, and a String literal is the hash's one mutable
object, which a later mutation would show through (`h[:k] << "!"`), so it is
excluded. A local source must also satisfy `cr_local_container_mutated` (no
`h[...] =` / mutator) and `cr_local_never_escapes` (not handed to a call that
could mutate it), because Ruby reads the hash as it stands at the call.

Probes (`/tmp/exp/kwsplat`), all refused by name, confirming the gates:

| probe | shape | result |
|---|---|---|
| `mut.rb` | `h[:x] = 9` before the call | REFUSED |
| `esc.rb` | `touch(h)` before the call | REFUSED |
| `part.rb` | `h = { x: 1 }` (missing `:y`) | REFUSED |
| `localval.rb` | `h = { x: i, y: 2 }` with `i` re-written | REFUSED |
| `inline.rb` | a value that is an Array literal | REFUSED |
| `only1.rb` | `**{ x: "a", y: 2 }` (a mutable String value) | REFUSED (alias) |
| `late2.rb` | read before the (only) write | REFUSED (Prism parses the read as a call) |

Claimed and byte-identical to CRuby:

```
$ bin/spinel --target crystal test/data_new_kwsplat.rb -S   # emits
p(Point.new(x: sp_box(1_i64), y: sp_box(2_i64)))
p(Point.new(x: sp_box(3_i64), y: sp_box(4_i64)))
$ ./bin   -> #<data Point x=1, y=2> / #<data Point x=3, y=4>   (cruby same)
```

## Manifest delta

`scripts/crystal_emission_manifest.sh check` reports exactly
`NEW-EMIT test_data_new_kwsplat` (2606 -> 2607 emitted). A 57-program
Data/Struct/`kw_splat` subset run through the corpus harness moves only
`test_data_new_kwsplat` REFUSED -> PASS among the programs this change can
affect (the five other PASS moves in that subset are the already-landed
n186-and-later drift relative to the 2026-12-01 baseline).

## Not folded in

`kw_splat_struct_data_arg_order` / `kw_splat_struct_data_key_check` /
`kw_splat_merged_in_source_order` need source-order merging and Ruby's key
checks across several sites plus the `keyword_init` spelling — a separate rung.
`struct_kw_splat_member` (a keyword_init Struct with nil/boxed members) is
untouched: its emission does not change because the Struct arm's literal-keyword
path is not part of this change.
