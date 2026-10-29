# Method and global names Crystal cannot spell

Date: 2026-10-29 (iteration 245)
Frontier item: the `expecting any of these tokens: … (not 'X')` build-fail
cluster (2 programs), after a hash-store probe was abandoned (see the note at the
end).

## Hypothesis

Crystal's method names must start lowercase: an uppercase name is a CONSTANT, so
`def Foo` is a parse error. Ruby has no such restriction — `def Integer(m)` is a
class method, `$DEBUG` is an ordinary global. Both shapes are refused by name
instead of shipping the parse error.

## Experiment 1 — a `def` with an uppercase name

Probe: `def Foo; 1; end; p Foo()` in Crystal → "expecting any of these tokens:
… (not 'Foo')" at the def. `test_module_function_shadows_kernel` defines
`def Integer(m)`, `def Float(m)`, `def String(m)` in a module.
`cr_emit_method` now refuses any method whose name starts with `A`–`Z`. One
program changes, baselined BUILDFAIL → REFUSED.

## Experiment 2 — an uppercase global

`test_unassigned_global_in_and_or` spells `$DEBUG` (Ruby's built-in debug flag).
The globals rung emits one `SpGlob` accessor per global, so it generated
`def self.DEBUG` — the same parse error. Two candidate fixes were measured:

- **mangling the accessor** (`def self.g_DEBUG`, one helper used by the
  definition and every read/write) builds the program, but the output then
  DIVERGES: Ruby prints `"plain"` where the binary prints `"bt"`, because the
  boxed global is an `SpValue` and `backtrace && $DEBUG` uses Crystal's own
  `&&`, where a boxed nil is truthy. Extending `cr_node_is_spvalue` to a poly
  global read did not reach the `&&` lowering, and the program became a
  BUILDFAIL→DIFF conversion — reverted.
- **refusing the name** (`cr_glob_spellable` rejects an uppercase first letter)
  keeps the program honest: its `$DEBUG` use takes the existing "the global
  variable '$DEBUG'" refusal. Measured and kept.

## Result

Manifest delta is exactly two programs, both baselined BUILDFAIL:
`test_module_function_shadows_kernel` and `test_unassigned_global_in_and_or`
become REFUSED with line-anchored reasons. 0 PASS lost, no new DIFF.

Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 326, REFUSED 6,427.

## Open thread recorded

The `$DEBUG` experiment found a real gap: **a poly global read is an SpValue, and
its Ruby truthiness is not Crystal's** (a boxed nil is truthy). The accessor
mangling is the right translation, but it needs the `&&`/`||`/`if` lowering to
route a poly global read through `sp_or`/`sp_and` first. That is a small,
measurable rung of its own (`cr_node_is_spvalue` extension plus the condition
lowering), and the uppercase-global refusal above is what keeps the program
honest until it lands.

## Abandoned probe: typed `Hash#[]=` stores

The other candidate cluster (`expected argument #2 to 'Hash(…)#[]=' to be
Int64, not String`, 3 programs) was instrumented and not landed: the receivers
either have analyzer type `TY_POLY` while the emitted Crystal type is a concrete
`Hash(String, Int64)` (`test_hash_store_boxed_returns`,
`test_hash_store_via_local_from_param_element`) or are poly-hash parameters
emitted concretely (`test_hash_store_through_widened_param`). Both need the
boxed-container model, not a store-site guard — the refusal added at iteration
181 already covers the shapes it can see. Recorded, not claimed.
