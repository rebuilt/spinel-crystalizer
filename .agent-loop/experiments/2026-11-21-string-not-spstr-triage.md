# 2026-11-21 (iteration 20) — the `String, not SpStr` BUILDFAIL family: named obstacles

## The question

`## NEXT` item (1) assigns the `String, not SpStr` BUILDFAILs plus
`test_user_eq_hash_operand` and `test/strarray_push_handle_gc`, and asks for each
one's REAL obstacle before picking: the n24/n25 lesson is that the named family
hides a second, unrelated seam. Which member needs only a rung the emitter can
answer today?

## Method

Fresh emit + `crystal build --no-codegen` of every BUILDFAIL program in the
adopted baseline (104 programs, HEAD `1844ec578`, Crystal 1.19.1), first error
recorded per program:

```sh
awk '$1=="BUILDFAIL"{print "test/"substr($2,6)".rb"}' test/crystal_corpus_baseline.txt > keys
# per key: bin/spinel --target crystal $f -S > $n.cr   (stderr kept OUT of the file)
#          CRYSTAL_CACHE_DIR=$cache/$n crystal build --no-codegen $n.cr
```

Result: 1 BUILDS (n23/n24/n25 already fixed it), 2 EMITFAIL (now refused), 101
ERROR. Sixteen of the 101 name `SpStr` in the first error. The named obstacles:

| program | first Crystal error | real obstacle |
|---|---|---|
| `inline_block_operands_not_held` | `String#+` given `SpStr` | **two emitter seams, no model**: (a) a `+` whose operand is the shared-mutable buffer, and (b) `SpStr#sub!`/`#gsub!` clear the buffer BEFORE running the block, so a block that reads the receiver sees an empty String |
| `string_chomp_scrub_rebind` | `sp_str_scrub_bang` arg #2 given `SpStr` | cheap first seam (`rep : String` — Ruby copies the replacement, so `to_s` is faithful), but the ivar-backed half needs the `String \| SpStr \| Nil` maybe-nil receiver model → multi-seam |
| `attr_assign_value_arg_mutates` | `K#a=` given `SpStr` | the generated attr writer's parameter and the `@a : String?` slot do not admit the buffer (a call-site store through a setter is outside `cr_scan_ivar_written_spstr`'s class-body walk) + the same `+` seam |
| `attr_assign_value_overridden_writer` | `Base#a=` given `SpStr` | the same setter widening, and n742 measured the base/override variant into a BUILDFAIL→CRASH — the parked virtual-dispatch rung |
| `share_stub_raise_target_handle` | `Widget#code=` given `SpStr` | n742's measured, reverted setter widening (Crystal binds the un-widened override) |
| `array_const_aset_reaches_no_user_aset` | `Array(String)#[]=` given `SpStr` | the container STORE of the shared handle: n714 measured that widening the literal makes three programs DIFF because the stored value needs mutable-String IDENTITY — the parked VALUE model |
| `hash_each_value_into_mutable_string_param` | `Hash(String, String)#[]=` given `SpStr` | the same parked container-store identity model |
| `strarray_push_handle_gc` | `sp_shovel_any` given `(Int64 \| SpStr)` | the parked emitted-union MEMBER LIST |
| `user_eq_hash_operand` | `'Expect.new' to be SpValue, not Hash(String, String)` | the parked boxed-container/class-VALUE model |
| `string_boxed_local_iterator_element` | `sp_mut_insert` given `(Int64 \| SpStr)` | emitted-union member list |
| `string_range_shared_ends_enum`, `srange_step_enum_roots` | `Int64#<` / `#>` given `(Int64 \| SpStr)`, `SpStr` | emitted-union member list |
| `string_ivar_sequence_value` | `@r` of `H` must be `(SpStr \| String)`, not `Nil` | an uninitialized ivar slot in the shared-handle model |
| `string_handle_initialize_arms` | `K0.new` given `SpStr` | constructor parameter + ivar slot widening (n542's route, unmeasured) |
| `poly_write_nilable_int_io_converted` | `IO::FileDescriptor#write` given `Int64` | unrelated (IO write kind) |
| `issue_3187`, `regexp_hash_flags` | `sp_box` given `(Char \| String \| Nil)` / `Regex` | unrelated (`sp_box` overload coverage) |

So exactly ONE member is closable without a parked model, and it needs two
measured pieces.

## The discriminating experiment: hand-patch the emitted program

`bin/spinel --target crystal test/inline_block_operands_not_held.rb -S > bf.cr`,
then patch, `crystal build --release`, run, diff against the pinned `.expected`.

1. `to_s` on the `+` operand only (three sites) → builds, and differs in ONE
   line: got `"p0qXY"`, expected `"p2qXY"`. That is seam (b): the last statement
   is `u.gsub!(/q/) { |m| u.size.to_s + m + t }`, and `SpStr#gsub!` is

   ```crystal
   old = @io.to_s
   matched = ...
   @io.clear; @io << old.gsub(pat) { |m| block.call(m) }
   ```

   `@io.clear` runs BEFORE the block, so `u.size` inside the block reads the
   EMPTY buffer and answers 0. Ruby's `gsub!` builds the replacement separately
   and installs it at the end, so the block sees the receiver as it was.
2. Both pieces — `sp_str_plus(<recv>, <arg>)` for the three `+` sites (the
   already-gated helper answers a String for a String or SpStr operand, which is
   also what the `String -> String` block restriction needs: `SpStr#+` answers
   the BUFFER, so `(t + m) + t` would not type at the block) and the two bangs
   reordered to `n = old.gsub(pat) { … }; @io.clear; @io << n` —
   **builds and is BYTE-IDENTICAL to CRuby** (`rc=0`, empty diff).

## Conclusion

`inline_block_operands_not_held` is the one member closable today, and it needs
(a) the `+` gate to consult the emitter's mutable-String scan — the ANALYZER
types the buffer `TY_STRING`, so the existing `comp_ntype(argv[0]) != TY_STRING`
test never fires — and (b) Ruby's build-then-install order in `SpStr#sub!`/
`#gsub!`'s block forms. (b) lives in the unconditional `CR_RUNTIME`, so the whole
emitted set re-emits and the next FULL run re-baselines (the iteration-577/886
precedent); it closes a latent divergence for every program whose in-place
String bang block reads the receiver.

Everything else in the family is a parked model (mutable-String VALUE identity in
a container store, the base/override setter widening, the emitted-union member
list, the boxed-container/class-value model), or `string_chomp_scrub_rebind`'s
cheap first seam hiding the maybe-nil union receiver behind it.
