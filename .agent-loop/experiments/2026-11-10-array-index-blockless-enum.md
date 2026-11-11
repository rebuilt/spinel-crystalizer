# Blockless `Array#index`/`#rindex`/`#find_index` — the Enumerator value

Date: 2026-11-10 (iteration 9 of this loop segment; iteration 890 of the loop)
Item: `test_array_index_blockless_enum` (BUILDFAIL at `__enum_src_9.index()`)

## Question

Ruby's `a.index` with no argument and no block answers an `Enumerator` over the
receiver's elements whose own `each` answers the index of the first element the
block accepts (in reverse for `rindex`), whose `.to_a` is that element order and
whose `.size` is nil. Crystal's `Array#index` has no zero-argument form, so the
emitted call is a build error. Does the shape need the parked stored-enumerator
model (`.next`/`rewind`), or is a small fixed wrapper enough?

## Measurement (hand patch first)

CRuby oracle (`ruby test/array_index_blockless_enum.rb`):

```
Enumerator
#<Enumerator: [3, 1, 4, 1, 5]:index>
nil
1
#<Enumerator: [3, 1, 4, 1, 5]:rindex>
nil
3
[3, 1, 4, 1, 5]
nil
#<Enumerator: ["a", "b"]:index>
2
4
2
[5, 1, 4, 1, 3]
#<Enumerator: [3, 1, 4, 1, 5]:rindex>
```

Note `a.rindex.to_a` is the REVERSED element order and `e.each { }` answers the
last matching index in the ORIGINAL order (3 for `x == 1`).

The stored-value `e.each { |x| ... }` is already correct: the analyzer's
`stored_enum_write` rewrites it to `a.index { |x| ... }` on the source. Only the
VALUE itself (`e = a.index`, `a.index.to_a`, `a.rindex`, `a.find_index.size`,
`p e.class`) is missing.

Hand patch of the emitted `.cr` (a wrapper class carrying the items, a reverse
flag and the Ruby method name) was **byte-identical to CRuby** on all 15 lines:

```
class SpIndexEnum(T)
  def initialize(@items : Array(T), @reverse : Bool, @mode : String); @i = 0; end
  def items : Array(T); @reverse ? @items.reverse : @items; end
  def to_a : Array(T); items; end
  def size : Nil; nil; end
  def length : Nil; nil; end
  def each(&block : T ->) : Int32?  # last/first matching index in the original order
  ...
  def inspect(io : IO) : Nil; io << "#<Enumerator: " << @items.inspect << ':' << @mode << '>'; end
end
```

Conclusion: a small FIXED wrapper is enough; no external-iteration model is
needed for the value surface this family asks for (next/peek/rewind are added
for faithfulness, reusing the same items array).

## Implementation

- `cr_blockless_enum_idx()` / `cr_local_binds_blockless_enum_idx()`: a zero-arg,
  blockless `index`/`rindex`/`find_index` whose receiver is an Array (any
  element kind) or a Range, with no program-defined method of the name
  (`cr_user_method_ok`). The predicate peels the parenthesised
  `(__enum_src_N = recv; __enum_src_N.index)` sequence the analyzer wraps a
  stored enum in (`cr_tail_stmt`) — without that peel the STORED value keeps the
  Crystal class name.
- The arm at the top of `cr_emit_call_special` emits
  `SpIndexEnum.new(recv, <reverse>, "<ruby name>")`.
- `size`/`length` on such a value (inline call or a local bound to one) answers
  Ruby's `nil` before the union size helper.
- The `.class` render arm answers `Enumerator` (it previously fell through to
  `sp_class_of_exc`, which names the wrapper).
- A `uses_index_enum`-gated prelude class, so no other program's emission moves.

## Result

Manifest delta is exactly `test_array_index_blockless_enum` (re-run: PASS,
byte-identical). Rejected first attempt (recorded so the next reader does not
repeat it): the arm was placed in `cr_emit_poly_call`, which handles poly
receivers only — typed Array receivers reach `cr_emit_call_special`.

Counts at HEAD: **PASS 1,809 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 168 /
REFUSED 7,149** (1 BUILDFAIL→PASS). Gate green.
