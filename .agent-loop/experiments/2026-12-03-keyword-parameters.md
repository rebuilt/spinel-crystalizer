# 2026-12-03 — keyword parameters in a user method (phase n236)

## Hypothesis

The def emitter refuses every parameter list carrying a keyword
(`cr_mark_unsupported(g, s->def_node, "keyword/rest parameters")`) although the
analyzer already records the names in `pnames` (requireds, optionals, rest,
posts, keywords, kwrest) and keeps `ps_kws` for the layout. Crystal's named
parameters are the direct spelling, so a Ruby `k:`/`k: default` should emit
`k : T = <default>` after a `*`, and a call site's `k: v` should emit `k: v`.

## Bucket measurement

```
$ bash scripts/crystal_corpus_list.sh > /tmp/kwlist.txt
$ # per file: emit, read "spinel: FILE:LINE: WHY (N total outside the subset)"
$ xargs -P16 -n1 scan < /tmp/kwlist.txt
```

587 of the 9,159 programs name "keyword/rest parameters" at all; **26 are
sole-obstacle**. Parsing every corpus file with Prism for a `def` whose list has
keywords and NO rest/kwrest/posts gives **324 files / 683 defs** — the blast
radius of a keyword-only rung (the rest/kwrest half stays refused).

## Crystal semantics probed (crystal 1.19/1.21)

```crystal
def rect(width : Int64, height : Int64); end
rect(width: 2, height: 3)     # ok -- a restriction makes a parameter nameable
def f(a : Int64 = 1, k : Int64)  # ERROR "parameter must have a default value"
def g(a = 1, *, k = 1); end   # ok -- `*` makes the tail keyword-only
def h(r, copy = r); end       # a default may read an earlier parameter
```

So a RUBY-required keyword cannot be a Crystal-required parameter (anything
after an optional positional needs a default), and a Crystal parameter after
`*` cannot be bound positionally (which is exactly Ruby's rule). The emitter
therefore always writes a default: Ruby's own for `k: v`, and
`sp_missing_kwarg("k")` (`NoReturn`, raising `ArgumentError: missing keyword:
:k`) for `k:`.

## Call-site binding errors are static (CRuby 4.0.9 probe)

```
def f(a, k:)   f()        wrong number of arguments (given 0, expected 1; required keyword: k)
def f(a, k:)   f(1, 2)    wrong number of arguments (given 2, expected 1; required keyword: k)
def p8(a = 1, k:)  p8()   missing keyword: :k          (count 0 fits 0..1)
def p3(a, b = 1, k:) p3() wrong number of arguments (given 0, expected 1..2)
def g(k:, j:)  g(z: 1)    missing keywords: :k, :j     (missing checked FIRST)
def h(k:)      h(k: 1, z: 2)  unknown keyword: :z
```

`cr_emit_kw_call_guard` reproduces each of them as a static `raise`, claimed only
when the receiver and every argument are side-effect-free (Ruby evaluates them
before the binding raises). A `*splat` argument, a `**hash`/computed key or a
repeated key keep a named refusal.

## Result

`test/kw_only_positional_hash_sym_local` REFUSED → **PASS** (byte-identical:
`"wrong number of arguments (given 1, expected 0; required keyword: widget)"`).
The 31-program emission delta was re-run through the corpus harness:

* **21 REFUSED → PASS**, 0 PASS regressions, 0 PASS→anything;
* 8 REFUSED → BUILDFAIL exposures at each program's next seam:
  `test_call_operand_conditional_in_order` (a reopened `Data` class defines the
  same constant twice), `test_default_arg_cond_handle` (a `String | SpStr`
  parameter fed `String | Nil`), `test_default_reads_param_keyword_hash_positional`
  (three positional arguments into `f_plain`), `test_mutable_string_container_shapes`
  (a mixed-literal element typed Int64), `test_nonlocal_return_in_block_of_non_yielding_method`
  (a block handed to a method that never yields), `test_own_def_overrides_module_reader`
  (arithmetic on `Int64 | Nil`), `test_poly_value_into_str_str_hash` (a
  `Hash(String, String)#[]=` fed `String | Nil`) and
  `test_string_range_dependent_default_roots` (an optional positional default
  of Crystal type Int32 restricted to Int64);
* 2 REFUSED → **DIFF** exposures whose real blocker is unrelated:
  `test_optional_class_keyword_argument_hold` (a top-level `@z` read is nil
  before its write, `asserted` by the nil-argument policy) and
  `test_poly_recv_two_arg_slice` (`puts` of a union that may be an Array —
  Crystal prints the inspect form, Ruby one element per line; the `sp_puts`
  flattener is only claimed for a statically-Array argument).

Two more pieces landed with it:

* a Data/Struct `keyword_init` constructor's member argument is parenthesized
  when it is a multi-line control form (a ternary emits as if/else and its
  `end` closed the argument list): `test_call_operand_conditional_in_order`
  moved past that build error to its next seam. No already-emitted program
  changed (the manifest delta has zero modified rows);
* a setter (`def x=(v, k: 1)`) and a required keyword whose default is a `raise`
  are handled: the setter keeps a named refusal (Crystal's setter takes exactly
  one parameter), and the `raise` default drops the type restriction (NoReturn
  cannot be restricted).

## Next probes

* A `**hash` at a keyword call site (2 sole-obstacle programs:
  `test_issue_2885`, `test_sum_block_poly_elems_typed_param`) needs the source
  bound once plus a run-time missing/unknown-key check in Ruby's order.
* 9 sole-obstacle programs still refuse with "a keyword-argument hash in a
  positional position" — the keyword hash reaches a callee the resolver does not
  name as a keyword def (a poly receiver, a builtin name, or a shape whose
  arguments list the analyzer rebuilt).
* The rest/kwrest half (`*args` is a Tuple in Crystal, an Array in Ruby) is the
  next large rung and stays refused by name.
