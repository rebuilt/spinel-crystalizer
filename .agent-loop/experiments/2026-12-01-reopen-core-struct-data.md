# 2026-12-01 — a reopened `class Struct` / `class Data` is inherited by every generated class

Item: the `to_h` bucket the driver's handoff named — 3 programs whose only
recorded obstacle is `method 'to_h' is not in the Crystal subset`
(`test/data_reopen_method.rb`, `test/struct_reopen_method.rb`,
`test/issue_2890.rb`).

## Hypothesis

The refusal is not the missing `to_h` model: the emitter already synthesizes
`def to_h` into every generated Struct and Data class (two sites in
`cr_emit_class`). It is (a) the allowlist excluding a DATA receiver
(`cl->is_struct && !cl->is_data`) and (b) the reopened CORE class: Ruby makes
every `Struct.new`/`Data.define` class a subclass of `Struct`/`Data`, so a
method written in a reopened `class Struct` body is inherited by every generated
struct class. The emitted program writes that reopening as a standalone Crystal
class (`class Struct`, which Crystal rejects: "Struct is not a class, it's a
struct") and the generated classes inherit nothing.

## Measurements

1. `SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/data_reopen_method.rb -S`
   → one reason, `to_h` at line 5 (inside the reopened body). Same for
   `struct_reopen_method.rb`; `issue_2890.rb` refuses at line 9
   (`d.with(b: …).to_h`).

2. A plain Data receiver refuses `to_h` today, independent of any reopening:

   ```ruby
   C = Data.define(:a)
   p C.new(1).to_h
   ```
   → `method 'to_h' is not in the Crystal subset`. Cause: the allowlist arm
   `if (cl->is_struct && !cl->is_data && sp_streq(name, "to_h")) return 1;`
   (`cr_user_method_ok_own`). The synthesized `def to_h` exists for data classes
   too (second site), and the emitted answer is byte-identical to CRuby
   (`{a: 1}`), so `!is_data` is simply stale.

3. Probe: with that arm widened to `cl->is_struct`, both
   `p C.new(1).to_h` (`{a: 1}`) and
   `d.with(a: 10).to_h` (`{a: 10, b: "x"}`) build and match CRuby, and
   `test/issue_2890.rb` emits, builds and is byte-identical to CRuby 4.0.9
   (`[2, 3]`, `[10, 20]`, `[{a: 1, b: "X"}, {a: 2, b: "Y"}]`).

4. The reopened body still refuses even with (3): inside `class Data` the
   receiverless `to_h` resolves against the REOPENED program class (a plain
   class named `Data`, `is_struct == 0`), so the allowlist has no arm for it.
   That confirms the reopened class is not the generated data class.

5. The emitted form of a reopened `class Struct` is a literal `class Struct`
   body, which Crystal refuses ("Struct is not a class, it's a struct"); the
   generated `class Point` has no `as_json` ("undefined method 'as_json' for
   Point"). Hand-patching the emitted file — delete the `class Struct` body and
   inject `def as_json … end` into `class Point` — builds and answers CRuby's
   `42`. So DISTRIBUTING the reopening's instance methods into each generated
   class is the right spelling; an emitted Crystal superclass cannot work,
   because the reopening's own body (`to_h`, `to_a`) has no member surface to
   type-check against (Crystal would need a fixed return type for a generic
   `to_h`, and the member types differ per class).

## Landed shape

- allowlist: `to_h` accepted on any generated struct/data instance;
- `cr_core_inherit_ci`: the reopened `Struct`/`Data` class a generated class
  inherits, resolved through the analyzer's ClassInfo parent chain;
- in `cr_emit_class`, every instance def of that reopened class that the class
  does not define itself (and whose name is not a member/reader/writer) is
  emitted into the class body with the scope's `class_id` pointed at the
  generated class for the duration of the emission — so its `to_h`/`to_a` bare
  calls resolve against the concrete member surface, exactly as Ruby runs them;
- `cr_core_reopen_distributable`: the reopening itself is not emitted (no
  independent Ruby value) when its bodies are instance defs only, it declares no
  ivars or singleton methods, and every other use of the constant is a
  `Struct.new`/`Data.define` receiver.

## Result

All three programs are REFUSED→PASS, byte-identical to CRuby 4.0.9. The
manifest delta is exactly those three (2,543 emitted / 6,616 refused of 9,159);
a 550-program `Struct.new`/`Data.define`/`to_h` family subset re-ran with exactly
those three transitions (115 PASS / 1 DIFF / 11 BUILDFAIL / 423 REFUSED, 0
regressions against the baseline); the ledger gains
`struct_data_reopen_method_inherited` (`agree=162 refuse=17 diverge=0`).

Measured traps/limits recorded for later turns:

- the analyzer does NOT set `ClassInfo.parent` to the reopening (it is -1 for a
  generated struct/data class); the relation is the per-class
  `is_include_copy` scope copy whose `origin_module_ci - 1` names the
  reopening. That copy is why `sp_box_send` already listed `as_json` for
  `Point` before this rung — the missing piece was emitting the body;
- suppressing the reopening means no Crystal type named `Data`/`Struct`
  exists, so the gate refuses to suppress when any OTHER read of the constant
  exists (`p Struct`, `Struct::X`, `Struct === x`). A program that calls
  `Struct.new` on the reopening itself (`Data.new`, which Ruby raises
  NoMethodError for) now hits an undefined constant instead of building an
  instance: no corpus program does it, and the old behaviour was a silent
  divergence, so this is a recorded residual;
- a copied `initialize` is never injected (it would be a second constructor
  overload beside the generated one); no corpus program needs it.
