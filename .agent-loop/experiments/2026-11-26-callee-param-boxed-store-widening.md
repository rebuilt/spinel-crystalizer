# 2026-11-26 — a callee parameter a boxed value is pushed into (item A1)

## The error, measured at HEAD

`test/array_push_value_poly_elem.rb` (`3fee1b540`):

```
bin/spinel --target crystal test/array_push_value_poly_elem.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
In prog.cr:1873:8
  x.<<((Hash(SpValue, SpValue).new[sp_box(3_i64)]? || SpValue.new(nil)))
Error: expected argument #1 to 'Array(Int64)#<<' to be Int64, not SpValue
```

The program has four shapes. Only three fail: `def add(x) = x << {}[3]` with
`add(a)` where `a = [5, 6]`, and its Float/String twins. The fourth, `q = (r <<
{}[1])` on a local `r`, is ALREADY widened (`r : Array(SpValue) = [sp_box(7_i64)]
of SpValue`, the emitter's tap-store arm) — the difference is that the push sits
in a CALLEE on its PARAMETER, which the emitter spells from the analyzer's
call-site inference (`def add(x : Array(Int64))`).

## Hypotheses, tested by variant programs at HEAD

| shape | argument pushed | emitted param | verdict |
|---|---|---|---|
| `def add(x); x << "s"; end` | a CONCRETE foreign kind | `Array(SpValue)` | already PASS — the analyzer widens the parameter |
| `def add(x); x << {}[3]; end` | a BOXED value (no concrete spelling) | `Array(Int64)` | BUILDFAIL — the analyzer does not widen |
| same, two call sites `add(a)`, `add(b)` | boxed | `Array(Int64)` | BUILDFAIL; both locals must widen |
| same, `a = mk()` (a method's answer) | boxed | `Array(Int64)` | BUILDFAIL — and widening the parameter alone would move the error to the CALL |

So the rung is exactly: a parameter whose BODY receives a boxed value in an
element write is the boxed carrier `Array(SpValue)`, and every call site's
argument has to be spelled as that carrier. A call site whose argument is not a
literal-backed slot must keep today's build error (that is the honest BUILDFAIL
`cr_scan_callee_store_widening` also refuses to chase).

## The two pieces suffice — hand-patched proof

Editing only the three parameter annotations and the three local declarations of
the emitted `.cr`:

```
def add(x : Array(SpValue))
a : Array(SpValue) = [sp_box(5_i64), sp_box(6_i64)] of SpValue
```

`crystal build --release` succeeds and the binary is BYTE-IDENTICAL to CRuby
4.0.9 on all six lines (`[5, 6, nil]`, `ArgumentError`, `[1.5, nil]`,
`["b", nil]`, `[7, nil]`, `true`). `Array(SpValue)#max?` compiles (SpValue is
Comparable) and raises where Ruby raises, so `t { a.max }` answers
`ArgumentError` in both.

## Why the emitter-side mark, not the analyzer

The instruction set keeps the parser and analyzer untouched, and the analyzer
ALREADY widens the concrete-foreign-kind row above; the boxed value is the one
case its join does not widen. The emitter has the machinery: `poly_array_params`
(`cr_param_is_poly_array` → `cr_emit_param_ann` emits `: Array(SpValue)`), and
`arr_box_lits` (the literal emits `([sp_box(…)] of SpValue)` wherever it appears,
so a single-write local declaration picks the carrier through its own value
expression — no extra pin needed).

## Design (landed)

`cr_scan_param_store_boxing`, run with the other boxed-parameter scans before
Pass 1: for a user-method parameter
1. whose analyzer type is a CONCRETE array (`ty_is_array`, not `TY_POLY`), with
   no RBS seed (`rbs_type == TY_UNKNOWN`, the contract `cr_param_takes_boxed_arg`
   protects) and no outranking annotation (SpStr-array, poly-array, gap,
   poly-hash, SpStr, nilable),
2. whose body performs an element write (`<<`, `push`, `append`, `unshift`,
   `prepend`, `[]=`/`insert` at value index 1) whose stored value's analyzer
   type IS `TY_POLY` — the boxed carrier — and
3. that EVERY visible call site (`cr_poly_site_callee`, so the implied-self and
   constructor shapes are seen) hands at that index either a non-empty splat-free
   array literal of boxable elements, or a local whose ONE write is such a
   literal, with no pin of its own and no element evidence of its own
   (`cr_find_pushed_elem` answers `et == TY_UNKNOWN && !widen && refuse_id < 0`),

marks the parameter `poly_array_params` and marks each such literal into
`arr_box_lits`. A site that hands a method's answer, an ivar, a splat or an
omitted argument refuses the whole parameter.

Rejected first: reusing `cr_scan_callee_store_widening`. It asks the same
question but requires `cr_param_takes_boxed_arg`, i.e. a parameter that is
already un-annotated or boxed, and a FRESH slot (`cr_slot_value_fresh`); neither
holds here — the slot is a literal the analyzer typed `Array(Int64)` and the
parameter carries that annotation.

## What the landed guard declines, measured

Two probes past the target, both built at HEAD:

```
def f(q); q << {}[3]; q; end        # a = [1, 2]; f(a)
p a; p a[0]; a.each { |x| p x }; puts a.size; p a.first; p a[5]; p a.dup
```

Emits `def f(q : Array(SpValue))` beside `a = ([sp_box(1_i64), sp_box(2_i64)] of
SpValue)` and is BYTE-IDENTICAL to CRuby on all eight lines: the mark on
`poly_array_params` makes `cr_recv_pin_kind` answer 1 for the parameter inside
the body, so the callee's own push boxes its argument, and the caller's boxed
literal makes every carrier-aware arm (element read, `each`, `size`, `first`,
out-of-range read, `dup`) follow. So the local needs no `poly_arrays` pin.

Naming the callee's parameter the SAME as the caller's local (`def f(a); a <<
{}[3]; end` with `a = [1, 2]`) DECLINES the widening and keeps today's build
error: guard 3's `cr_find_pushed_elem` is keyed by NAME, so the callee's push on
its own `a` reads as element evidence on the caller's `a`. That is an
over-decline, not a wrong answer, and it is the honest cost of a name-keyed fact
— left as measured rather than resolved by an owner-scope walk the set does not
support.

An `a << nil` (literal nil, not a boxed value) is a DIFFERENT rung: the analyzer
types the value `TY_NIL`, guard 2 does not fire, and the program stays the build
error it is today. The nil-extension element model owns it.

## Validation

Manifest delta exactly ONE program (`test_array_push_value_poly_elem`), totals
unchanged at 9,159 programs / 2,423 emitted / 6,736 refused, and
`crystal_emission_manifest.sh check` PASSes at HEAD — nothing else re-emits, so
no other status can move. Ten-program neighbour subset through the corpus
harness (`array_push_value_poly_elem`, `array_push_lift_root`,
`array_push_lift_splat`, `array_aset_boxed_index_widens`,
`array_param_push_beside_user_shift`, `array_chained_push_widen`,
`array_escape_push_general`, `bundle_int_a`,
`typed_array_store_refuses_foreign_kind`, `empty_array_param`): the target
BUILDFAIL→PASS and every other verdict equals the baseline (5 PASS, 4 REFUSED).
Full gate green: refusal gate, manifest, inventory 33 rows, difference ledger
agree=132 refuse=17 diverge=0.
