# 2026-11-24 — `split` on a `String | SpStr` receiver (iteration 42)

Item: the exposure phase n74 recorded. `test/byref_string_param_instance_method`
builds its appends correctly and then stops at `p b.log.split("\n")`: `log` is
`attr_reader` over `@log = String.new`, so the reader's emitted return type is
`SpStr | String` and the gated `sp_ruby_split(s : String, sep : String?, limit
: Int64? = nil)` had no arm for it.

## Hypotheses

H1 (the handoff's plan): widen the helper's `s` annotation to `String | SpStr`
and take `s.to_s` inside the helper.
H2: keep the prelude untouched and let the EMITTER route the receiver through the
`case` dispatch the union arms already use (iteration 757), i.e. teach
`cr_split_recv_unionish` that a `String | SpStr` receiver IS a union.

## Cheap discriminating measurement

1. Reproduced the build error with the current emitter:

   ```
   bin/spinel --target crystal test/byref_string_param_instance_method.rb -S > a.cr
   crystal build --release -o a.bin a.cr
   → Error: expected argument #1 to 'sp_ruby_split' to be String, not (SpStr | String)
   ```

   `cr_split_recv_unionish` (src/codegen_crystal.c:31462) answers 0 for a
   `NK_CallNode` receiver unless it is `not_nil!`, so the typed arm emitted the
   raw union into a `String` slot.

2. H1's cost, read off the source rather than measured: the `sp_ws_char?` /
   `sp_split_*` / `sp_ruby_split` block at codegen_crystal.c:52705 is emitted by
   an UNGATED `buf_puts` in the prelude — a signature change re-emits all 2,346
   emitted programs, i.e. a whole-corpus manifest churn for one PASS.

3. H2 probed first for the one thing that could make the `case` route illegal —
   Crystal refusing a `when` arm whose type cannot match the subject (the marking
   sometimes spells a slot a definite `SpStr`):

   ```crystal
   class SpStr; def initialize(@s = ""); end; def to_s; @s; end; end
   def f(x : SpStr)
     case x
     when String then 1
     when SpStr  then 2
     else 3
     end
   end
   p f(SpStr.new)   # → 2, builds clean
   ```

   So a non-overlapping `when` is not an error and the `case` route is safe for
   every spelling the marking produces.

4. H2 implemented (one clause in `cr_split_recv_unionish`, three predicates the
   marking already uses for mutators — `cr_call_may_spstr_value`,
   `cr_ivar_read_is_spstr`, `cr_read_may_spstr`) and measured:

   ```
   bin/spinel --target crystal test/byref_string_param_instance_method.rb -S > b.cr
   crystal build --release -o b.bin b.cr && ./b.bin > got.out
   ruby test/byref_string_param_instance_method.rb > ref.out; diff -u ref.out got.out
   → IDENTICAL
   ```

   The emitted shape is the landed one:
   `(__sp_su0 = b.log(); __sp_ss0 = "\n"; case __sp_su0 when String then
   sp_ruby_split(__sp_su0, __sp_ss0) when SpStr then
   sp_ruby_split(__sp_su0.to_s, __sp_ss0) else raise(NoMethodError) end)` —
   receiver, separator and limit still evaluated once in Ruby's order, and the
   `else` arm keeps Ruby's answer for a receiver that is not a String at all, so
   the gate CANNOT turn a build error into a silent `.to_s` of a non-String.

## Conclusion

H2. The prelude is untouched (the manifest moves only the programs whose split
receiver actually takes the new route), and the dispatch is strictly more
faithful than the `.to_s` the handoff suggested: a non-String arm raises Ruby's
`undefined method 'split' for …` where `.to_s` would print `"7"` for `7.split`.

Manifest delta is EXACTLY two rows: the target (`-` → hash, it was REFUSED) and
the baselined PASS `test_invalid_utf8_split_one_and_setbyte`, whose `s` is a
marked local (`cr_read_may_spstr`) and whose `s.split(",", 1)` now takes the same
`case` with the limit. Validation is therefore the corpus's 170 `.split` users
(the set iteration 757 used), re-run whole through the corpus harness.

## Method note (a self-inflicted measurement hazard)

The first subset run was discarded: while it was in flight I ran
`git stash && make … && git stash pop && make …` in another shell to diff the old
against the new emission, which swapped `bin/spinel` under the running harness.
Compare an emission by re-emitting with the two binaries into files (build the
old one in a scratch checkout, or keep the previous `bin/spinel` copy), never by
stashing under a running corpus/subset job.
