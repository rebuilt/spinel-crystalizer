# 2026-11-25 — the Struct member whose type `cr_map_type` cannot name (iteration 66)

## Hypothesis

`cr_map_type` (src/codegen_crystal.c:2056) appends its placeholder `untyped` and
returns 0 for a kind it cannot name — including `TY_POLY`, despite the comment
above it claiming "TY_POLY maps to SpValue" (there is no `TY_POLY` case: the
switch falls through to `buf_puts(b, "untyped"); return 0;` at :2118). Three
Struct sites call it and ignore the return: the synthesized constructor
(:52292, "known to succeed"), the member writers `[]=` (:52513/:52528/:52543,
"known to succeed"), and `cr_struct_elem_types` (:32253), which appends its
`SpValue` fallback ON TOP of the placeholder — the text `untypedSpValue` is that
concatenation. So a Struct with a widened (POLY) member emits Crystal that cannot
parse. n93 made the *ivar declaration* legal (`@x : SpValue`) and made the
generated attr writer box, but left these three sites spelling the placeholder.

## Census (not a patch, first)

`grep -lw untyped .agent-loop/corpus/20261125-054408/work/*.cr` → exactly four
programs, all BUILDFAIL in that run, and all four carry the SAME three sites:

| program | class | sites |
|---|---|---|
| `test_issue_3112` | `U` (`Struct.new(:direct, b)`, `b = :y`) | ctor `@direct : untyped, @y : untyped`, `include Enumerable(untypedSpValue)` + the two `Enumerator(...)` returns, three `[]= (key : …, value : untyped)` |
| `test_poly_aref_struct_class_beside_instance_new` | `Pair` | same three |
| `test_struct_block_anonymous_name` | `Note` | same three |
| `test_struct_class_aref_arity_guard_scope` | `S` | same three |

The declaration lines are already `@x : SpValue` in all four, so the slots are
right and only the PARAMETER/SURFACE spellings are wrong.

## Discriminating probe 1 — the annotated spelling

`sed 's/untypedSpValue/SpValue/g; s/: untyped/: SpValue/g'` on the emitted
`test_issue_3112.cr`, `crystal build --release`, run: **byte-identical to CRuby**
(`[:port] / 5 / [:x, :y] / 2 / [:direct, :y] / [:label] / "hi"`). No call-site
change: none of the four CONSTRUCTS its poly-membered Struct (`grep` finds no
`U.new` / `Pair.new` / `Note.new` / `S.new` in the emitted statements — the
programs touch `.members`, `.class[...]`, or construct with keyword args on a
*differently-typed* struct).

The other three, same patch:

- `test_struct_class_aref_arity_guard_scope` → build error `undefined method '[]'
  for S.class` — the parked CLASS-VALUE model (a class value in a union, indexed).
  Stays BUILDFAIL at its next seam.
- `test_poly_aref_struct_class_beside_instance_new` → `undefined method '[]' for
  Pair.class (compile-time type is (Pair.class | Point.class))` — the same parked
  seam. Stays BUILDFAIL.
- `test_struct_block_anonymous_name` → **builds and runs**, and answers a DIFF:
  CRuby prints 21 lines, the program 10. Two causes are visible in the emitted
  file: the `Struct.new(...) do … end` block's own statements (`p name`,
  `p new(1, 2)` …) are not emitted at all (`grep -c 'name()'` over the class
  finds none), and Ruby's anonymous-class names (`#<struct x=1, y=2>`, `nil` for
  `name`) are the parked naming/class-value model. So this one is a
  **BUILDFAIL → DIFF** step, not a PASS.

So the four are one spelling rung: **+1 PASS, 0 PASS regressions, one new DIFF,
two programs unmoved** (their blocker is the parked class-value model).

## Discriminating probe 2 — who boxes the constructor argument?

`def initialize(@x : SpValue)` requires the CALL SITE to pass a boxed value; a
constructed poly-membered Struct would then fail `must be SpValue, not Int64`.
`sp_box` is the runtime's box, and n93's generated attr writer boxes INSIDE the
writer (`@x = sp_box(v)`), which is the model the synthesized ctor should follow.
Probed the shape in `/tmp/exp/inc66/probe.cr`:

```crystal
class Never            # ctor and member writer NEVER called
  @direct : SpValue
  def initialize(direct, y) ; @direct = sp_box(direct) ; … end
  def []=(key : Symbol, value) ; case key ; when :direct then @direct = sp_box(value) ; end ; end
end
class Made
  @a : SpValue
  def initialize(a) ; @a = sp_box(a) ; end
end
p Made.new(5).a        # => 5
p Made.new("s").a      # => "s"
```

`crystal build` accepts it — an UNANNOTATED parameter typed from the call site,
boxed in the assignment, compiles both when the class is constructed and when it
is not (Crystal instantiates the method per call site and never needs the type of
an un-called one), and the member read answers the `SpValue`, whose `inspect`
renders Ruby's `5` / `"s"`.

## Conclusion / design

Fix all three sites at once, and where a value is STORED, box inside the setter
(n93's writer shape) rather than making the call site box — probe 2 shows that
compiles with no call-site change and no annotation, so a constructed poly struct
works instead of build-failing. The three changes:

1. `cr_struct_elem_types`: reset the buffer before appending `SpValue` (the
   placeholder is not a prefix of anything);
2. the synthesized constructor: a non-concrete member takes an UNANNOTATED
   parameter and gets `@x = sp_box(x)` in the body — the concrete members keep
   their `@x : T` ivar-params, so every concrete Struct emits byte-identically;
3. the three `[]=` member writers: when the overload's group is non-concrete,
   `value` is unannotated and the arm assigns `sp_box(value)`.

Expected: +1 PASS (`test_issue_3112`), 0 PASS regressions, one new DIFF row
(`test_struct_block_anonymous_name`, family `class-value`), two programs unmoved.
Recorded debt: a poly member read that needs a CONCRETE face (e.g.
`S.new(1,2).a + 1`) unboxes at the read site only where the read path already
unboxes; nothing in the corpus exercises it with a constructed poly struct, so no
attempt is made here.
