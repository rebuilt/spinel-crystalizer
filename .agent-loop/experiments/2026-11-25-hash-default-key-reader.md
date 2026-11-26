# 2026-11-25 — `hash.default(arg)` is a READER, not a setter (iteration 76, phase n105)

`## NEXT` (and the driver's handoff) described Item A as "Ruby's `h.default(v)`
SETTER (sets the default, answers the OLD one)". The first probe disproves that,
and the distinction decides the whole implementation, so it is recorded before any
code.

## Probe 1 — what CRuby actually answers

```ruby
h = Hash.new { |hash, k| k.to_s }
p h.default(:foo)          # "foo"   <- the default PROC is called with (hash, key)
p h.default                # nil     <- a proc-default hash has no default VALUE
g = Hash.new(99)
p g.default(:x)            # 99      <- the stored default; the key is ignored
g[:a] = 1
p g.default(:a)            # 99      <- a PRESENT key still answers the default
p({}.default(:z))          # nil     <- no default at all
s = Hash.new("d"); p s.default(1)   # "d"
h2 = Hash.new { |hash, k| hash[k] = [] }
p h2.default(:arr)         # []
p h2                       # {arr: []}   <- the proc RAN and mutated the hash
```

`Hash#default(arg)` therefore **reads**: with a default proc it is invoked with
`(hash, key)` — including its side effects — and its answer is returned; otherwise
the stored default (`Hash.new(d)` / `default=`) answers, and a hash with none
answers nil. Nothing is stored by the call. The setter is `hash.default = v`,
which the backend already translates (`sp_hash_default_set` / the reopen's
`sp_default=`, iterations n102/n103).

## Probe 2 — the failing build, and the hand-patch that fixes it

`test/hash_default_proc_key.rb` fails at HEAD with

```
1871 | p(h.default(:foo))
Error: wrong number of arguments for 'Hash(SpValue, SpValue)#default' (given 1, expected 0)
Overloads are: Hash(K, V)#default()
```

Adding the arity-1 overload to the emitted `class Hash(K, V)` reopen fixes the
build, but the FIRST spelling does not compile:

```crystal
def default(key) : V?
  if b = @block
    b.call(self, key.as(K))   # can't cast Symbol to SpValue
```

Crystal rejects a statically impossible cast, and the failing call site is
`h.default(:foo)` on the **boxed carrier** `Hash(SpValue, SpValue)` — the same
reason an index read boxes its key. Boxing at the CALL SITE instead (the shape the
`dig` arm already uses, `cr_recv_pin_kind(g, recv) == 2` ⇒ `sp_box(key)`) compiles
and is byte-identical to CRuby:

```sh
bin/spinel --target crystal test/hash_default_proc_key.rb -S > a.cr   # BUILDFAIL
# a2.cr: reopen gains `def default(key) ... key.as(K)`      -> can't cast Symbol to SpValue
# a3.cr: reopen gains `def default(key : K)`; site h.default(sp_box(:foo))
crystal build --release -o a3.bin a3.cr && ./a3.bin        # "foo" nil 99 99
diff -u <(ruby test/hash_default_proc_key.rb) got3.out     # byte-identical
```

So the emitter needs both halves: the reopen's `def default(key : K) : V?` (block
first, then `@sp_def_set ? @sp_def : nil` — the reader's own fall-through), and a
call-site arm that boxes the key only for the boxed carrier. `h.default(:x)` on
the concrete `Hash(Symbol, SpValue)` keeps its plain key.

## Corpus exposure

Four programs mention `.default(`: `test_hash_default_proc_key` (BUILDFAIL, this
turn's target) and `test_boxed_hash_face`, `test_hash_conformance_batch7`,
`test_hash_merge_boxed_argument` (all REFUSED on an earlier, unrelated obstacle),
so the manifest delta is bounded by those four and the expected PASS gain is 1.
