# 2026-11-15 — mutable split/lines elements (`## NEXT` item (a))

Item: the mutable-**ELEMENT** model — "a `String#split`/`#lines` answer whose
elements the program mutates in place should be `Array(SpStr)`; the 13 refused
`test/string_split_*` / `test/string_lines_*` programs are the reproducer."

## Probes

1. `s.split.map { |p| p << "!" }` (an `Array(String)` element mutated through
   `SpStr#<<`) and `s.split.each { |p| p << "!" }` (a `String` parameter handed
   to `t << x`) — both **build** in Crystal 1.21. An unannotated block
   parameter accepts a mutable `SpStr`; the mutation writes through the handle
   and prints nothing, exactly as in CRuby. The programs fail for the
   emitter's *refusal*, not for Crystal's typing.
2. The `mutable string receiver: <call>` reason comes from the ARGUMENT side of
   the pre-emission scan: `cr_scan_is_spstr` is asked whether the block's
   parameter is a mutable String (it is a mutator's receiver, so the answer
   must be yes) and nothing said what the yielded element is. A parameter's
   mutator-ness was already *recorded* (a callee reached through the call site
   is widened to `String | SpStr`) but never *returned*.
3. Spelling matters at the value level: `Array(String)` → `Array(SpStr)` is a
   Crystal type error, so the whole expression must be re-spelled, and SpStr's
   own `to_s`/`inspect`/`==`/`<=>` are Ruby's String's, so `p`, `join`, sorting
   and a content comparison answer the same.

## Refusal census (`SPINEL_CRYSTAL_WHYS=1` over the 13 family programs)

| program | obstacle |
|---|---|
| `string_split_local_each_mutation` + 6 variants, `string_lines_element_alias_mutation`, `string_lines_local_each_mutation` | `mutable string receiver: each` / `: map` — the element seam alone |
| `string_split_map_bang_retry`, `..._local_each_retry`, `..._local_each_in_retrying_rescue` | the element seam **and** `retry` |
| `string_split_invalid_utf8_raises` | the element seam **and** `String#b` |
| `string_split_inline_arg_gc_root` | the element seam **and** `GC.stat` |

## What landed

- **`cr_str_elems_shape`** — the shape: `split` with the (separator, limit) pair
  at most, or `lines` with at most a separator, over a `TY_STRING`/`TY_STRBUF`
  receiver, no block, and no program-defined method of that name.
- **`cr_elems_mutated`** — "is some String mutator run on an ELEMENT of the
  array this call answers?" (`a.each { |e| e.strip! }`, `a[0].upcase!`,
  `x = a.first; x.chomp!`). `<<`, `insert` and `clear` are String mutators
  **and** Array mutators, so a mutator whose receiver's analyzer kind is
  Array/Hash is skipped: `parts << "x"` grows the container, it does not mutate
  one of its Strings.
- **`cr_elem_container_step`** — one element→container hop, by node kind only so
  it answers in the pre-pass and during emission alike: the receiver of
  `[]`/`fetch`/`first`/`last`/`shift`/`pop`/`sample`; the receiver of the
  iterator whose block binds the FIRST required parameter; a local's single
  write value (scope-bounded); and a pair-parameter read (`lines.each_with_index
  { |line, i| }`) continues through the iterator's receiver.
- **`cr_str_elems_value`** — the public question, claimed at the **call site**:
  through parentheses, the shape test, and Ruby's `to_a` hop — including the
  receiver LOCAL of that hop (`lines = src.lines.to_a; lines.each { |l|
  l.chomp! }`). Off for a program that reopens `class String`.
- **The wrap** — `sp_str_elems(<inner spelling>)`: `cr_emit_call` renders the
  inner arms into a temp buffer and wraps them, so a separator, a limit, a
  `chomp:` keyword or `to_a` all ride unchanged and the shape test never sees
  the wrapper. The helper is `a.map { |e| SpStr.new(e) }`.
- **The scan answers** — `cr_scan_is_spstr` / `cr_value_is_spstr_array_lit` /
  `cr_value_mut_container` answer for such a call, so the block parameter **is**
  the element handle and a callee reached through the call site gets
  `String | SpStr`; `cr_spstr_mutator_recv` accepts a block's first parameter
  over it (which is what makes the mutator evidence visible at all, and the
  allowlist gate in `cr_emit_call_inner` then lets the call through);
  `cr_pushed_spstr` accepts the same parameter and a mutable push-write, so
  `out = []; parts.each { |x| out << x }` carries `SpStr`.
- **A nilable mutable-String local** — `x : SpStr? =` when the value is typed a
  String but `cr_value_is_spstr` says it is the buffer (an element read);
  without the annotation Crystal refuses the initialiser.
- **`chomp!(separator)`** — Crystal defines no `chomp!` with an argument, so the
  separator form of the shared-mutable buffer routes through `sp_mut_chomp_b`
  (SpStr, `String | SpStr` and generic overloads; Ruby's answer is the receiver,
  nil when nothing was dropped). Ruby's paragraph mode (`chomp("")`) is NOT
  claimed: Crystal's `chomp("")` is not Ruby's rule. A StringNode keeps its
  bytes under `"content"`, not `"value"` — the first version read the wrong
  field and the arm silently never fired.
- **Gating** — `sp_str_elems` and `sp_mut_chomp_b` are appended under
  `uses_str_elems`, so the unconditional prelude is untouched and only the
  programs that ask the question re-emit.

## Result

- **9 REFUSED→PASS**: `string_split_local_each_mutation`,
  `..._local_each_in_loop`, `..._local_shift_after_each`,
  `..._map_bang_read_before`, `..._result_iterator_append`,
  `..._select_mutation`, `..._element_read_mutation`,
  `string_lines_element_alias_mutation`, `string_lines_local_each_mutation`.
- Manifest delta **10** rows (2,135 → 2,144 emitted): the 9 targets plus
  `test_mutable_str_into_str_array`, a baselined PASS that re-emits (it gains an
  `SpStr` local annotation) and was re-run PASS.
- 0 new DIFF; five family programs stay refused at their **named** next seam —
  `retry` (×3), `String#b` (×1), `GC.stat` (×1) — recorded, not hidden.

## Traps measured on the way

- `cr_emit_call_special` claims `chomp!` on an SpStr receiver before
  `cr_emit_call_inner` is ever reached (its generic `.%s(` tail); the argument
  arm belongs in the special arm. A `nil` separator answers the receiver (Ruby's
  no-op) rather than raising.
- `SpStr.new` takes exactly one `String`, and `String#to_spstr` does not exist,
  so the helper is the map over `SpStr.new(e)` and nothing else.
- A "does this local's write matter?" test keyed on a *deferred* write set is
  not needed: `cr_str_elems_value` answers at the write site through the same
  node-kind walk, which keeps one question in one place (CONTRIBUTING's "one
  place per decision") instead of a parallel store model.
- `cr_scan_is_spstr` is reached from the pre-emission pass with only node kinds
  available; every helper here therefore walks node kinds and scope-bounded
  local writes, never the emission-order name sets.
