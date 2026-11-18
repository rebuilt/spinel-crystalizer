# The multi-argument `concat` on a plain String, and why `srange_step_enum_roots` waits

Date: 2026-11-18 (iteration 39)

## A. `test/string_concat_rebound_receiver` — landed

Hypothesis: the first build error is a stale helper spelling, not a model gap.

Command:

```sh
bin/spinel --target crystal test/string_concat_rebound_receiver.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
```

Result: `undefined method 'concat' for String (compile-time type is (SpStr | String | Nil))`
inside `sp_concat_n`. Crystal 1.21 removed `String#concat`; the generic helper
(`d.each { |x| r.concat(x) }`) is instantiated per receiver type and the
program's `@text` slot is declared `String | SpStr?` (the generated initialize
seeds nil), so the instantiation includes String and Nil.

Hand patch (measured first): the same helper split on the runtime kind,
`if r.is_a?(SpStr) … else s = r; s += x.to_s … end`, built and answered CRuby
byte-identically. The String arm returning a fresh value matches the
immutable-String model `sp_str_shovel(s : String, x) : String; s + x.to_s` already
uses; the Nil case never runs in this program because the slot is nil only from
the generated nil seed, and Ruby's answer there is NoMethodError.

Landed shape (gated on `uses_concat_n_str`, set at the call site):
- `sp_concat_n(r : String | SpStr, *args)` overload (more specific than the
  unrestricted generic, so Array receivers keep their arm);
- a nilable receiver (an ivar whose DECLARED slot carries `?`:
  `cr_ivar_recv_decl_nilable`, new) is wrapped in `sp_nil_recv(…, "concat")`
  before the helper, so Ruby's NoMethodError is raised rather than a Crystal
  dispatch failure.

Manifest delta: 8 programs (all `*concat*`), each re-run in a targeted subset;
9 PASS / 2 BUILDFAIL over the 11 `sp_concat_n` users, the target the only
transition (8 PASS / 3 BUILDFAIL before).

## B. `test/srange_step_enum_roots` — sized, NOT landed

Hand-patched the emitted `.cr` until it reproduced CRuby (13 lines,
`diff` clean). Three independent pieces are needed:

1. an SpStr Range bound must be spelled `.to_s` (a `Range(SpStr | String)`
   cannot compare: Crystal's `StepIterator` calls `>`/`==`/`succ`);
2. `r.step(n)` must be a value whose `inspect` is
   `#<Enumerator: "aa".."ad":step(3)>` — Crystal's `Range::StepIterator`
   inspect is its own object dump, and the program also calls `m.inspect`;
3. blockless `gsub` (both a String and a Regexp pattern) must produce an
   Enumerator of the matches whose `p`/`inspect` is
   `#<Enumerator: "abcabcabc":gsub(/b/)>` and whose `next` answers `"b"`;
   Crystal has no blockless `gsub` at all.

Piece 1 is small; 2 and 3 are an Enumerator value model (label + external
iteration), shared with `test_srange_step_inspect`/`_enum_size`/`percent_label`
(all REFUSED at earlier seams). One PASS for three pieces, so it is deferred,
not reverted as a dead end. `test/string_ivar_sequence_value` was read and is
the nilable-ivar + attr-writer + Struct/Data-member nil model (several seams).
