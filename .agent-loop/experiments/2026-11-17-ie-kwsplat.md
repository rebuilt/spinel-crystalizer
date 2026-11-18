# Item E slice 3b — the `**h` keyword-splat argument of `instance_eval`/`instance_exec`

Date: 2026-11-17 (driver iteration 26)

## Question

Slice 3c binds a block's keyword parameters from the call's literal `key:`
pairs. Can a single `**h` argument be claimed too — each keyword parameter
reading its entry from the hash by name at run time — and what does that buy?

## H1: some corpus program is REFUSED on that check alone

Instrumented `cr_mark_unsupported` with a distinct message at the keyword-hash
element check (the check that refuses an `NK_AssocSplatNode`), then ran

```sh
for f in $(grep -ln 'instance_eval\|instance_exec' test/*.rb); do
  WHYS=1 bin/spinel --target crystal "$f" -S    # all unsupported == all kwsplat?
done
```

Result: **no** program of the 146-program family has the splat as its only
codegen obstacle. The assigned target
`test/instance_exec_builtin_receiver_method_names` refuses on this check
*twice* and on the builtin-receiver bare-call checks after it; the other
candidate (`test/instance_exec_fresh_receiver_gc`) also refuses on two ivar
READS. So the slice is a **prerequisite**, not a PASS gain on its own.

## H2: the run-time spelling works and Crystal infers the key type

```crystal
h  = {:k => 3_i64}          # what the emitter writes for `h = {k: 3}`
p(((begin; __spie0 = (1..4); __spie0kw = h;
      __spie0k0 = (__spie0kw.has_key?(:"k") ? __spie0kw[:"k"] : 1_i64);
      ->(k : Int64) {[k, __spie0.sum]}.call(__spie0k0); end)))
```

Answers `[3, 10]`, as CRuby does. Note the hash literal is emitted WITHOUT an
annotation, so Crystal infers `Hash(Symbol, Int64)` and a `:"k"` key literal
type-checks. `[]?` is not usable for the fallback (a stored nil must not select
the default); `has_key?` is.

## H3: Ruby's run-time rules for `**h` (probed against ruby 4.0.9)

```ruby
h = {"k" => 2}; Object.new.instance_exec(5, **h) { |a, k: 1| }   # ArgumentError unknown keyword: "k"
{}.instance_exec(**{k: 2}) { |k: 1| k }                          # 2
{}.instance_exec(**{}) { |k: 1| k }                              # 1
{}.instance_exec(**{k: nil}) { |k: 1| k }                        # nil
h = {k: 2, j: 3}; Object.new.instance_exec(**h) { |k: 1| }       # ArgumentError unknown keyword: :j
```

So: a stored nil binds nil (`has_key?` is the right guard), a missing optional
key takes the default, and any key the block has no parameter for (a String key
included) raises ArgumentError — the literal's keys must therefore be a SUBSET
of the block's keyword parameters, and a non-Symbol key keeps the refusal.

## H4: an index store is invisible to the single-write scan

```ruby
h = {k: 2}; h[:k] = 9; K.new.instance_exec(5, **h) { |k: 1| k }   # 9
h[:z] = 4; K.new.instance_exec(5, **h) { |k: 1| k }               # ArgumentError
```

`cr_local_single_write_value` does not see `h[:k] = v` (a store is not a
`LocalVariableWriteNode`), so a local whose only *write* is the literal can
still gain keys. Measured: without a mutation gate the emitter answered for the
second call instead of raising. `cr_local_container_mutated` (any call on a read
of that local named `[]=` or a `cr_container_mutator_name`) closes it — the
program then refuses by name.

## Landed

The arm claims one `NK_AssocSplatNode` keyword element whose value is a
Symbol-keyed Hash literal (or a local whose single write is one, unmutated),
every key naming an optional keyword parameter, every value of one mapped kind
equal to every default's: `__spieNkw = <hash>` after the positional temps, then
`__spieNkI = (__spieNkw.has_key?(:"k") ? __spieNkw[:"k"] : <default>)`.
Still refused: a required keyword parameter, a mixed literal/splat keyword
hash, a non-Symbol key, an empty hash, a hash whose value kind disagrees with
the default, and a mutated hash local.

Measured after landing: `test/instance_exec_builtin_receiver_method_names`
keeps only its builtin-receiver refusals (9 -> all of them bare-call/length
ones), `test/instance_exec_fresh_receiver_gc` drops 4 -> 2 refusals (both ivar
reads), `test/instance_exec_kwsplat_autosplat` unchanged (`**kw` rest). No
corpus status changes: 0 PASS gain, 0 regressions.
