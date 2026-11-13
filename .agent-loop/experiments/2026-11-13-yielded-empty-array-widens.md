# A yielded empty-array local widens when the block pushes a foreign kind

Date: 2026-11-13 (iteration 22 of the resumed loop)
Item: `test/inlined_return_under_ensure` (BUILDFAIL at HEAD, REFUSED in the
frozen baseline).

## Hypothesis

The program's `with_cleanup` binds `log = []` and yields it; the CALLER's block
does `log << guard(2) { "kept" }`, where `guard` answers `String | Symbol | Nil`.
The declaration of `log` is decided by `cr_find_pushed_elem`, which (once a
same-scope push exists: `log << :cleaned` in the `ensure`) only scans pushes
written in the DECLARATION's scope, so the element is Symbol and the carrier is
`Array(Symbol)`. The caller's block stores onto the same array through the block
parameter, and there is no `sp_store_any` overload for
`Array(Symbol)` + `String | Symbol | Nil`.

## Command

```sh
cd /tmp/exp/ensure_store
bin/spinel --target crystal prog.rb -S > prog.cr
crystal build --release -o orig.bin prog.cr      # build error (measured, below)
sed 's/log : Array(Symbol) = \[\] of Symbol/log : Array(SpValue) = Array(SpValue).new/' \
    prog.cr > patched.cr
crystal build --release -o patched.bin patched.cr
ruby prog.rb > ref.out; ./patched.bin > got.out; diff -u ref.out got.out
```

Build error at HEAD (exactly as the handoff states):

```
Error: expected argument #2 to 'sp_store_any' to be Symbol, not (String | Symbol | Nil)
```

The emitted declaration: `log : Array(Symbol) = [] of Symbol` (line 1781).

## Result

The hand-patched `.cr` with ONLY the carrier changed to
`Array(SpValue) = Array(SpValue).new` builds and prints byte-identical output to
CRuby (`[:skipped, "kept", :skipped, "given", :cleaned]` /
`["inner kept", :skipped, :inner_cleaned, :cleaned]` / `:after`), and equals
`test/inlined_return_under_ensure.rb.expected`.

Conclusion: the whole fix is the CARRIER DECISION. The stores already go through
`sp_store_any`, whose `Array(SpValue)` overload boxes; the block parameter is
inferred from the yield, so boxing the callee's local fixes the call site too.

## Implementation

`cr_yield_push_widens` plus a pass in `cr_scan_pin_flow`: for each call with a
block whose callee yields a local bound to an empty array literal, look inside
the block for a `<<`/`push`/`append`/`unshift`/`prepend` on the matching block
parameter whose argument kind disagrees (and is boxable) with the local's own
pushed element kind, and pin that local into `poly_arrays` (the boxed-carrier
pin the empty-literal wedges use). The pass runs BEFORE the callee's
`!callee->pnames` guard: `def with_cleanup(&)` has no positional parameters, so
the existing yield-flow block is never reached for it.

Gates: no splat argument, an element kind that has an `sp_box` overload, and
`cr_local_binds_empty_array` on the callee's own scope.

## Validation

- `crystal build` + run: PASS, byte-identical to `.expected`.
- Emission manifest delta: exactly one line, `test_inlined_return_under_ensure`.
- `scripts/crystal_agent_gate.sh`: green (manifest, inventory, ledger).
- Targeted 6-program subset (the target plus the inlined-ensure and
  empty-array-argument neighbours): 5 PASS / 1 REFUSED, the REFUSED one
  unchanged (`test_block_return_through_inlined_ensure`), no regression.
