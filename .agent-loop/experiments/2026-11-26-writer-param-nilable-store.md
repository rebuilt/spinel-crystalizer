# 2026-11-26 — a writer parameter a nil can reach, whose body only stores it

Item A1 of the handoff: `test/setter_value_poly_root.rb`, BUILDFAIL at HEAD.

## Hypotheses

H1. The row is a live build error at HEAD (standing rule: the adopted run's
    verdict is a cache entry, not a measurement).
H2. The error is a missing nil arm on the WRITER's parameter annotation — the
    885 assert-or-widen trade-off, which for a value-position setter cannot
    assert at all because the argument is the emitter's own temporary.
H3. Widening that parameter (and nothing else) makes the program build and
    answer CRuby byte-identically.

## Commands and results

1. Re-emit and build the row at HEAD (`935b9be5f`):

   ```
   bin/spinel --target crystal test/setter_value_poly_root.rb -S > prog.cr
   crystal build --release -o prog.bin prog.cr
   ```

   Real error, exactly the frontier's text:

   ```
   In prog.cr:1899:42
     1899 | r = (pick(i__bp9)).tap { |__spset| b.v=(__spset) }
   Error: expected argument #1 to 'Sp_Box#v=' to be String, not Nil
   Overloads are: - Sp_Box#v=(x : String)
   ```

   H1 holds. The ivar is emitted `@v : String?`; only the writer's parameter is
   definite. The value-position setter arm (iteration 576) wraps the argument in
   `.tap { |__spset| … }`, so `cr_arg_needs_nn` — which asks about the ARGUMENT
   NODE (`pick(i)`) — sees the temporary instead and asserts nothing: the build
   error is the whole story, there is no Ruby raise to reproduce.

2. Why the scan declines today: `cr_scan_nilable_params` does see the call and
   does classify the argument as may-nil (`cr_call_may_nil(pick(i))` = the
   callee's tail is an `if` with a nil arm), but it accepts the widening only
   when the body TESTS the parameter for nil. `def v=(x); @v = x; end` tests
   nothing, so the parameter keeps `String`.

3. Cheapest discriminating program — hand-patch ONE character class in the
   emitted file, then build and run against the live oracle:

   ```
   sed '1860,1880s/def v=(x : String)/def v=(x : String?)/' prog.cr > patch.cr
   crystal build --release -o patch.bin patch.cr && ./patch.bin > got.out
   ruby test/setter_value_poly_root.rb > ref.out; diff -u ref.out got.out
   ```

   Builds, runs, and `diff` is EMPTY (`100000`, `"s199999"`; ruby 4.0.9).
   H2 and H3 hold: the parameter's nil arm is the whole gap. Nothing else in the
   program needed a change (the getter already returns `String?`, and
   `n += 1 if r` is Ruby-truthy on `String | Nil`).

4. Deciding the gate on the widening. `cr_scan_nil_default_params` accepts
   "body does not use the value as a receiver" — too broad here (iteration 885
   measured that a may-nil argument must keep the assertion when the body can
   raise on nil). The narrow, semantically complete fact is: **the body's only
   read of the parameter is as the value of a store into a slot that holds nil**.
   Such a body cannot raise on nil in either language — Ruby's `@v = nil` is not
   an error and the store type-checks against a declaration that already carries
   the nil arm. Slot nilability is asked of `cr_ivar_decl_nilable` through the
   write node's own class chain (the same walk `cr_ivar_recv_decl_nilable` uses
   for a read), so a concrete `@v` is not widened and the rungs stay separate:
   `cr_scan_nilable_ivar_writes` runs AFTER this scan and owns declaration
   widening on its own terms.

## Conclusion

Landed: `cr_ivar_write_slot_nilable` + `cr_body_nilable_store_reads`, and a
third acceptance in `cr_scan_nilable_params`' non-literal-nil branch.

Measured: the emission manifest (9,159 programs) changes for **exactly one**
program — `test_setter_value_poly_root` — so nothing else can move; the
25-program setter/def-`=`-method subset re-ran through the corpus harness with
that one move (BUILDFAIL→PASS) and 24 rows equal to the baseline (5 PASS, 19
REFUSED, 1 DIFF — the DIFF is another program's existing row).
