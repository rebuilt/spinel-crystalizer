# 2026-12-05 — a bare call resolves against the CALLING scope, not `g->cur_class`

Item: `test/call_operand_past_eighth_in_order` (baselined BUILDFAIL). One Crystal
error at HEAD:

```
expected argument 'reu' to 'Setup.new' to be Int64, not (Int64 | Nil)
```

The shape is `Setup = Data.define(:reu)` with
`class Setup; def self.read(v); new(reu: reu(v)); end;
 def self.reu(size); size.zero? ? nil : size; end; end`. The Data keyword
constructor spells its member `reu : Int64` because `cr_member_arg_may_nil`
answers 0, so the slot is never widened.

## Hypotheses

- (H1) the receiverless `new` inside the class's own class method is not
  recognised as a constructor site;
- (H2) `cr_member_reads_accept_nil` declines;
- (H3) `cr_value_may_nil_arg`'s CallNode arm cannot resolve the bare call
  `reu(...)`: `cr_callee_scope(name, rt, bare=1)` matches a scope on
  `class_id == -1 || class_id == g->cur_class`, and `g->cur_class` is only set
  while a class's own METHOD BODIES are emitted (lines 64860, 65240), not while
  the declaration/ctor/`with` emission asks the question through
  `cr_member_arg_may_nil`'s whole-table walk;
- (H4) the per-class+member `member_nil_no` cache is pinned by an earlier ask
  from a different context.

## Discriminating programs (`/tmp/exp/nilkw`)

Same Data; only the CALLEE's definition site changes.

| file | callee | build |
| --- | --- | --- |
| `a_bare.rb` | `def self.reu` in `Setup`, called BARE from `self.read` | FAIL (H3) |
| `b_recv.rb` | same, called as `Setup.reu(size)` | FAIL |
| `c_top.rb` | top-level `def reu_fn`, called BARE from `self.read` | **PASS** |

```sh
bin/spinel --target crystal X.rb -S > X.cr && crystal build --release -o X.bin X.cr
```

`c_top.cr` emits `def initialize(@reu : Int64?)` and `def initialize(*, @reu :
Int64?)` and runs byte-identical to CRuby (`nil`, `true`); `a_bare`/`b_recv`
keep `reu : Int64`. The constructor-site recognition (H1) and the read gate
(H2) therefore work — the ONLY difference is where the bare callee lives. H4
cannot be the cause: with a top-level callee no cache entry can differ.

## Conclusion / design

H3 confirmed. The fix resolves the bare call at the site the analysis can name
— the scope the CALL NODE lives in (`comp_scope_of(g->c, id)`) — instead of
`g->cur_class`: a new `cr_callee_scope_of_class(name, cid, want_cmethod)`
matches a scope declared on that class whose method KIND matches (a class
method answers a bare call from `def self.m`; an instance method one from
`def m`), used as a fallback in `cr_value_may_nil_arg2`'s CallNode arm. The
answer stops depending on the emission context, which also retires H4.

`b_recv.rb` (the explicit `Setup.reu(size)` class-VALUE receiver) stays a
missed gain: `cr_value_may_nil_arg2` would have to route through
`cr_callee_scope_of_node`, whose class-value branch is used by the return-shape
pins too; not this item.

Canaries: the Data/Struct constructor PASSes
(`test_member_keyword_init_literal_args`, `test_keyword_init_struct`,
`test_reader_override_struct_member`, `test_struct_member_size_reader`) plus
n283's `test_cmethod_self_call_nullable_boxed`, since the widening changes
member slot spellings.

## Landed

`cr_callee_scope_of_class` + the CallNode fallback. `a_bare` and the corpus
target build and run byte-identical to live CRuby; `b_recv` unchanged (the
recorded residual). Manifest delta 2 programs
(`test_call_operand_past_eighth_in_order` -> PASS,
`test_call_operand_conditional_in_order` held BUILDFAIL).

## Next item's reproducer (the held BUILDFAIL)

```ruby
Record = Data.define(:a, :b)          # /tmp/exp/nilkw/d_const.rb
class Record
  NAMES = %i[none some].freeze
  def self.read(i) = new(a: NAMES.fetch(i), b: i)
end
p Record.read(1).a
```

Emits `class Record` TWICE (lines 1948 and 2023), each carrying `NAMES`, so
Crystal stops at `already initialized constant Record::NAMES`. The control,
`e_const_struct.rb` (an ordinary `class Rec2; NAMES = ...; end` with a
user-written `initialize`), is emitted ONCE and passes — so the duplication is
specific to a type declared by `Name = Data.define(...)` and reopened by
`class Name`, i.e. where the constant-assignment declaration and the
statement-position body (iteration 525's two-phase detach) both write the body.
Methods duplicated this way are legal Crystal overloads and invisible; only the
constant makes it a build error.
