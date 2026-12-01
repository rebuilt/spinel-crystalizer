# Object#clone surface (iteration 12 of the 2026-12-01 driver run)

## Hypothesis

The census says 16 programs still refuse on `method 'clone' is not in the
Crystal subset`, and exactly one (`test_hash_default_through_derived_hashes`)
has it as its ONLY refusal reason. Claiming `clone` on the receivers those
programs use (Hash/Array/String and the immediates) should convert some of them
to PASS.

## Probes

CRuby 4.0.9 answers (probe.rb, /tmp/exp/clone):

```
nil.clone(freeze:false) !! ArgumentError: can't unfreeze NilClass
true.clone(freeze:false) !! ArgumentError: can't unfreeze TrueClass
false.clone(freeze:false) !! ArgumentError: can't unfreeze FalseClass
5.clone(freeze:false) !! ArgumentError: can't unfreeze Integer
:a.clone(freeze:false) !! ArgumentError: can't unfreeze Symbol
1.5.clone(freeze:false) !! ArgumentError: can't unfreeze Float
nil.clone => nil / true.clone => true / 5.clone => 5 / :a.clone => :a
1.5.clone => 1.5
"s".clone.frozen? => false
s=+"s"; s.freeze; s.clone.frozen? => true
s.freeze; s.dup.frozen? => false
a=[1]; a.freeze; a.clone.frozen? => true
h={};  h.freeze; h.clone.frozen? => true
```

Crystal 1.21 answers (p1.cr): `Hash#clone` keeps its default BLOCK
(`Hash(String,String).new { |h,k| h[k] = k*2 }.clone["yy"]` = "yyyy"), and
`Array/String/Integer/Nil/Symbol#clone` answer a copy/receiver. So Crystal's
own `clone` is Ruby's answer for these receivers, except the frozen bit (which
this backend models in the SpFrz identity registry) and the immediate
`freeze: false` ArgumentError.

## Cheapest discriminating measurement

Temporarily add "clone" to the `cr_builtin_ok` allowlist, rebuild, and run the
whole `.clone` bucket through the corpus harness to see what the surface
actually buys and which programs become honest BUILDFAILs.

RESULT: (filled in below)

## Result

Crude measurement (adding "clone" to `cr_builtin_ok`, rebuilt): over the 62
`.clone` programs, **0 PASS gained**, one REFUSED→BUILDFAIL
(`test_dup_drops_singleton_methods`, next seam `extend`) and
`test_hash_default_through_derived_hashes` REFUSED→BUILDFAIL. The buckets a
naive claim leaves are each a further rung: poly ivars (5 programs), `extend`,
`Object.new`, `self.class`, a Hash `freeze`, `instance_variable_defined?`,
`coerce`/`to_int`/`intern`, `__callee__`, OpenStruct, Proc, a default-proc Hash
whose block stores a foreign value kind (`SpDefaultHash(Int64, String)` fed
`[k]`), etc.

The one program the crude claim DID reach, `test_hash_default_through_derived_hashes`,
is a multi-rung one after all: its `clone` is a `SpDefaultHash` (a wrapper whose
`Object#dup` would share the inner Hash, so the copy needs its own helper) and
the emitted `SpDefaultHash(Int64, String)` block stores an Array — a parked
boxed-container seam. It stays REFUSED here; only `Hash#clone` on a plain Hash
is claimed.

## What landed

A sound, narrow `clone` surface in `cr_emit_builtin_clone`, after
`cr_emit_object_copy` (which keeps nil and user objects):

- **immediates** (`TY_INT`/`TY_BIGINT`/`TY_FLOAT`/`TY_SYMBOL`/`TY_BOOL`): the
  receiver itself, or Ruby's `ArgumentError: can't unfreeze <Class>` for a
  literal `freeze: false` (a Bool needs a literal receiver to name
  TrueClass/FalseClass);
- **immutable String / Array / Hash** (not SpStr, not boxed, not a
  default-proc Hash, not nilable): `(recv).dup`, which is Crystal's own shallow
  copy — Ruby's `clone` for these;
- the frozen bit is answered STATICALLY at a direct `frozen?` read of a clone
  result (`cr_clone_node_flag`), which is exact because the emitter spelled the
  copy itself;
- `freeze: true` on a CONTAINER is claimed only when the program mutates no
  container at all (`cr_scan_container_mutation`), since a frozen copy mutated
  later would silently succeed where Ruby raises FrozenError;
- a flagless clone is claimed only when the program has no `freeze` call
  (nothing can carry a frozen bit).

## Measurements

Manifest delta is exactly TWO programs (2,496 → 2,498 emitted of 9,159):
`test_object_defaults_parity` REFUSED→**PASS** (byte-identical to CRuby 4.0.9)
and `test_bool_nil_immediate_edges` REFUSED→BUILDFAIL at its next seam
(`TrueClass.new` — the immediate class allocator, an unrelated rung: the
program's three `can't unfreeze` messages and the `frozen?` read are emitted
correctly). The full 62-program `.clone` bucket re-ran with no other transition.

Trap recorded: the first version answered the flag at EVERY clone result, which
regressed `test_data_dup_clone_frozen` PASS→DIFF — a Data stays frozen through
`clone(freeze: false)`. The static arm therefore mirrors
`cr_emit_builtin_clone`'s receiver gate (`cr_clone_node_flag` accepts only the
builtin kinds) and a user class (Data included) falls through to the Data arm.

