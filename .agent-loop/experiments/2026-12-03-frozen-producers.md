# The `frozen?` static-fact producers (iteration 65, phase n249)

## Hypothesis

The 13 programs whose only scanned obstacle is
`method 'frozen?' is not available on this receiver` need one static fact each
about the String their producer answers (Encoding#name, Symbol#name,
MatchData#string, Class#name, ENV reads, File constants, a literal threaded
through a return/call chain), so extending the existing static `frozen?` arm
should turn most of them into PASS.

## Measurement: what is behind the refusal

Each program was emitted with a temporary `SPINEL_CRYSTAL_FRZ_FORCE` override
that answered every `frozen?` read as a literal, then built and compared with
the corpus oracle. `true` and `false` bracket every possible static answer.

```
SPINEL_CRYSTAL_FRZ_FORCE=true  bash scripts/crystal_corpus.sh <13> /tmp/exp/frz65/runT 4
SPINEL_CRYSTAL_FRZ_FORCE=false bash scripts/crystal_corpus.sh <13> /tmp/exp/frz65/runF 4
```

| program | force=true | force=false | measured next seam |
|---|---|---|---|
| boxed_encoding_symbol_name | BUILDFAIL | BUILDFAIL | `name` on `Int64 \| SpEncoding` (union member dispatch) |
| boxed_matchdata_string | BUILDFAIL | BUILDFAIL | `string` on `Int64 \| Regex::MatchData \| Nil` (union member) |
| class_value_own_name_dispatch | DIFF | DIFF | anon `Class.new.name` renders `SpinelAnonClass1` (CRuby nil); also ARGV-dependent `k` |
| clone_freeze_order | DIFF | DIFF | only `d.frozen?` (a `freeze:` flag behind a local) |
| dispatch_raise_arms_fallback_param | BUILDFAIL | BUILDFAIL | `SpGlob.kept=` takes `String \| Nil`, gets `SpStr \| String` |
| env_frozen_reads | BUILDFAIL | BUILDFAIL | `<<` on `String \| Nil` (ENV miss arms) |
| env_pair_frozen_reads | DIFF | DIFF | ENV assoc/rassoc keep/copy a mutable key; mixed answers |
| file_string_consts_frozen | **PASS** | DIFF | `w = ARGV.empty? ? File::SEPARATOR : +"x"`; the true guess is only right for the corpus's empty ARGV |
| share_engine_const_arm | BUILDFAIL | BUILDFAIL | `undefined constant RUBY_VERSION` (the engine constant is not emitted: oracle patch-level drift) |
| share_literal_answer_through_calls | BUILDFAIL | BUILDFAIL | `Picker#pick` takes `Array(String)`, gets `Array(SpStr)` (mutable-handle model) |
| share_literal_return_chain | DIFF | DIFF | mutable-String handle through the return chain |
| share_poly_passthrough_literal | DIFF | DIFF | a `<<"!" unless t.frozen?` parameter that Ruby leaves mutable |
| share_strings_fetch_block_key | BUILDFAIL | BUILDFAIL | `bytes` on `Int64 \| String` (union member), then FrozenError on `<<` |

Only `clone_freeze_order` is close: with the right answer for the two clone
results, everything else already agrees. `file_string_consts_frozen` passes
only because the corpus runs with an empty ARGV; answering its `w.frozen?`
statically would be a latent divergence for any other ARGV, so it is a named
gap, not a fact.

## Why the clone read missed

`c = y&.clone(freeze: (y = [6]; true))` and `d = x&.clone(freeze: f)` are not
plain clone call nodes at the `frozen?` read:

- the analyzer lowers the safe navigation to
  `__kwcrN.nil? ? nil : (<value>, <flag split>)`, and
- `kwb_clone_split` rewrites a non-literal `freeze:` value into
  `__kwcvN = <value>; if __kwcvN.nil? then bare-clone
   elsif __kwcvN == true then clone(freeze: true)
   elsif __kwcvN == false then clone(freeze: false) else raise`.

The read is therefore a local bound to a ParenthesesNode/IfNode sequence. When
the flag value is a literal Bool (through a parenthesised tail or a local's
single write), the copy's bit is exactly that Bool whatever arm runs, so the
read can be answered without modelling the arms. The nil arm of the
safe-navigation wrapper answers nil, whose `frozen?` is true, so the wrapper is
only followed when the tested receiver is provably non-nil.

## Change

`cr_clone_node_flag_x(g, id, loose, depth)` with `loose` for the static
`frozen?` READ only (emission keeps `loose = 0`, so the flag expression's side
effects still run in Ruby's order):

- a ParenthesesNode resolves through its tail statement when it is not a
  single expression;
- a local read resolves through its single write;
- an IfNode: the `__kwcvN` split answers from the flag temp's literal Bool;
  the `__kwcrN` safe-navigation wrapper is followed only when the tested
  receiver is provably non-nil.

`cr_clone_flag_bool` resolves a Bool through parentheses and a local's single
write. The clone emission path is untouched.

## Result

`test_clone_freeze_order` REFUSED -> PASS, byte-identical to CRuby 4.0.9. The
manifest delta is exactly that one program. A 414-program subset (every
`frozen?`/`clone` program in `test/`) has that as its only corpus transition;
0 PASS regressions, 0 new DIFF.

Named gaps, with their measured next seam: union-member dispatch for the boxed
Encoding/MatchData/String receivers, the mutable-String handle model for the
`share_*` family, ENV's assoc/rassoc key semantics, the engine constants
(`RUBY_VERSION`), and the ARGV-dependent `File::SEPARATOR` conditional.
