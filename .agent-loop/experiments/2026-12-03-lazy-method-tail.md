# A method whose whole body is a Lazy value (n227)

## Hypothesis

`def lz; [1, 2, 3].lazy; end` refuses at the `lazy` call because
`cr_lazy_chain_materializes` walks the *consumer* chain upward from the `lazy`
call, and inside a def body that chain ends at the body's StatementsNode, not
at a call. If the method's value is a Lazy, Crystal cannot spell it (a method
return type cannot be the union of a source Array and an Iterator), so the
value is spliced at the *call sites* instead: the def emits the EAGER chain and
every call site must be a forcing chain this pass already spells.

## Probe (before the change)

```
$ cat /tmp/exp/lazy-method/probe.rb            # the two targets spelled eagerly
def lz;  [1, 2, 3]; end
p lz.first            # 1
p lz.first(2)         # [1, 2]
p lz.to_a             # [1, 2, 3]
def lzr; (1..3); end
p lzr.first           # 1
def lzm; [1, 2, 3].map { |i| i * 2 }; end
p lzm.first / p lzm.to_a
def f; ["a 5"].map { |l| q1 = l.split(" "); q1[0] }; end
p f.to_a
def g; [1, 2, 3].map { |n| d = n * 2; d + 1 }; end
p g.to_a, g.first
def h; ["x,y"].map { |s| parts = s.split(","); parts.last }; end
p h.first
$ bin/spinel --target crystal probe.rb -S > probe.cr && crystal build ...
[1, 2] 1 ... (every line matches CRuby)
```

So the eager spelling of the def and of the call sites is byte-identical to
Ruby for every value except `.class`:

```
$ cat /tmp/exp/lazy-method/probe2.rb
def lz; [1, 2, 3]; end
p lz.class
$ ./probe2.bin
Array          # CRuby answers Enumerator::Lazy
```

The emitted form is `p(sp_class_of_exc(lz()))`, i.e. the existing class-render
arm — so `.class` needs one arm, not a new value model.

## Refusals measured at HEAD

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/lazy_crosses_variable_and_method.rb -S
why: method 'lazy' is not in the Crystal subset            (line 15, def lz)
why: method 'lazy' is not available on this receiver ...   (line 18, def lzr)
why: method 'lazy' is not in the Crystal subset            (line 20, def lzm)
unsupported=4
```

`test/lazy_method_block_local.rb` refuses the same way on its three defs.

## What the emitter actually sees (measured with a temporary probe)

The analyzer INLINES these methods at their call sites: the original `lz`
CallNode stays in the table DETACHED (`parent == -1`) and a cloned body takes
its place, e.g. `p lz.first` becomes `first(receiver = <cloned lazy call>)` and
`p lz.class` becomes `class(receiver = <cloned lazy call>)`. Consequences:

1. The `lazy` call inside the def body is the ONLY refusal left for
   `.first`/`.to_a` sites: the clones already sit in ordinary materializing
   chains, which the arm spells.
2. The clone under `.class` still refuses (`cr_lazy_consumer("class") == 0`), so
   the class arm needs a Lazy name rule.
3. A SITE GATE that scans CallNodes by name must ignore detached nodes
   (`parent < 0`); the detached ones are the pre-inline originals.

## Slice

* `cr_lazy_chain_lazy_call` — the `lazy` call at the bottom of a chain whose
  top is the method's body value, every link between them a stage the pass
  spells (block/arity and sequence rules included).
* `cr_lazy_def_lazy` / `cr_lazy_def_of_top` — a zero-argument, receiverless,
  top-level def with ONE statement, one def of the name.
* `cr_lazy_sites_force` — every receiverless zero-argument call of the name is
  a forcing chain (the same `cr_lazy_chain_materializes` walk, with the
  method's fresh answer standing for a fresh source) or a DIRECTLY PRINTED
  `.class`, which the class-render arm answers `Enumerator::Lazy`.
* The `lazy` arm splices the easy receiver for that shape; the class-render
  arm answers `SpClassName.new("Enumerator::Lazy")` for the call.

## Result

* `test/lazy_crosses_variable_and_method` and `test/lazy_method_block_local`
  go REFUSED→PASS, byte-identical to CRuby.
* `sp_first_any` gains Ruby's `Range#first` (`begin`): the spliced lazy chain
  over a Range is typed POLY, so `(1..3).lazy.first` reached the poly helper and
  raised `NoMethodError`. Adding it turns `test_lazy_first_no_stage` and
  `test_issue_2994` REFUSED→PASS too.
* A/B over the exact 30-program manifest delta set (28 CHANGED + 2 NEW-EMIT),
  old binary vs new: **4 REFUSED→PASS, 16 PASS held, 6 BUILDFAIL held, 0
  regressions, 0 new DIFF**. The 752-program `.first`/`.take(`/`.lazy`/
  `.drop_while` family run reads 17 REFUSED→PASS against the 20261203-052425
  baseline, five of them already fixed at HEAD by iteration 41 (n226), so the
  12 not attributable to this step are the stale-baseline rows the driver's
  next run re-baselines.
* Manifest delta is exactly those 30 programs (2,721 → 2,723 emitted).
