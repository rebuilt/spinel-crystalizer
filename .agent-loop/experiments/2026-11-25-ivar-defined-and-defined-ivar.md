# 2026-11-25 (iteration 61) — `instance_variable_defined?` and `defined?(@ivar)`

## Item

Three programs carry `method 'instance_variable_defined?' is not in the Crystal
subset` as their SOLE obstacle (fresh `SPINEL_CRYSTAL_WHYS=1` survey at HEAD,
`/tmp/exp/inc60/logs`, the "(N total outside the subset)" counter marks a sole
obstacle at N=1):

    test/ivar_nullable_int_never_set.rb:13   (1 total)
    test/ivar_set_mark_long_class_name.rb:7  (1 total)
    test/issue_3059.rb:14                    (1 total)

Other programs that mention the method have further obstacles and stay refused
(`reflect_ivar_dynamic_name` 4, `ivar_presence_assigned_nil` 64,
`poly_instance_variable_set_any_class` 7, …).

## Hypothesis

Ruby's `instance_variable_defined?(sym)` asks whether the ivar was EVER
ASSIGNED. The emitter already spells "the class may leave this ivar unset" as a
nilable slot seeded to nil (`cr_ivar_decl_nilable`, registered in
`g->nilable_ivars` as `c<class>@<ivar>`), so the slot's own non-nil test is
Ruby's answer — *provided* nil means "unset" and not "assigned nil".

## Experiment 1 — the `defined?(@ivar)` seam the sole-obstacle list hides

`instance_variable_defined?` is not the whole story for
`test/ivar_nullable_int_never_set.rb`: the same program also asks `defined?(@x)`
(twice), and the `NK_DefinedNode` arm answers that **statically** with
`"instance-variable"` for any ivar read. A probe with only the supported
constructs (`/tmp/exp/n61/defprob.rb`, emitted at HEAD, built, run):

```
class C
  def initialize(f)
    if f
      @x = 5
    end
  end
  def has = defined?(@x)
  def show = p [defined?(@x), @x]
end
p C.new(false).has;  C.new(false).show
p C.new(true).has;   C.new(true).show
```

The emitted class is `@x : Int64?` (so `nilable_ivars` does cover the
conditionally-assigned ivar) and `def has() "instance-variable" end`:

```
--- ref.out (CRuby 4.0.9)          +++ got.out (emitted)
-nil                               +"instance-variable"
-[nil, nil]                        +["instance-variable", nil]
 "instance-variable"                "instance-variable"
 ["instance-variable", 5]           ["instance-variable", 5]
```

Conclusion: claiming `instance_variable_defined?` ALONE would turn
`test/ivar_nullable_int_never_set.rb` from REFUSED into a DIFF. The rung must
make `defined?(@ivar)` dynamic in the same shape, which is also a latent
divergence for any baselined program that asks `defined?` over an ivar its
constructor assigns conditionally.

## Experiment 2 — when nil does NOT mean "unset"

Ruby answers `true` / `"instance-variable"` for an ivar that was ASSIGNED nil;
the emitter's slot holds nil in exactly that case too, so the nil test would be
wrong. `cr_value_may_nil_arg` (the emitter's general "this value may be nil"
predicate: literal nil, a nil-branch conditional, a nilable local, a parameter a
call site hands nil, a user method whose tail may answer nil) is asked of every
write to the name — an `InstanceVariableWriteNode`, an
`instance_variable_set(:@name, …)` site, and a `w.name = nil` attr-writer site —
and the shape is REFUSED by name when any can hand it nil. The operator/or/and
forms (`@x ||= nil`) are treated as may-nil without reading their value: the
node's value field is not one the emitter reads anywhere, and a false refusal
is honest where a false claim is a divergence.

## Decisions

* `cr_ivar_defined_state(g, ctx, iv)` resolves the ivar through the enclosing
  class chain (scope's `class_id`, else `g->cur_class`): 1 = declared with the
  nil arm (may be unset), 2 = declared and always assigned, 3 = no class in the
  chain declares it (Ruby has no such ivar), 0 = context cannot answer (a class
  method — Crystal has no metaclass instance storage — or no enclosing class).
* `instance_variable_defined?(:@x)` on `self`: 1 → `(!@x.nil?)`, 2 → `true`,
  3 → `false` (only when no `instance_variable_set` names it: an ivar the boxed
  writer creates is not a declared slot), 1-with-nil-write or 0 → named refusal.
  An EXPLICIT receiver keeps today's refusal: the arm needs the ivar to be a
  slot of the class that emits the method.
* `defined?(@x)`: only case 1 with "nil means unset" changes, to
  `(@x.nil? ? nil : "instance-variable")`. Everything else keeps the static
  string, so no baselined answer that is already Ruby's changes.

## Experiment 3 — re-reading the frontier (the filter was wrong)

Hypothesis: the handoff's "2,141 programs have exactly one obstacle" identifies the
reachable work. Test: rebuild the list from the whole-corpus `SPINEL_CRYSTAL_WHYS=1`
logs (`/tmp/exp/inc60/logs`, 9,159 programs) two ways — one `spinel:` LINE per
program, and the log's own `(N total outside the subset)` annotation.

Result: the `-WHYS` log prints ONE line per obstacle KIND carrying the total, so the
line count is 1 for 6,767 of the 6,768 refusals (a program with 23 obstacles of one
kind prints one line). The annotation `(1 total outside the subset)` is the real
sole-obstacle filter: **922** programs. Its top entries are the poly/unknown ivar
103, String `<<` 35, the class-body statement 32, lambda 27, `proc` 26, the
poly-receiver yielder 23, pattern matching 22, keyword/rest 22, `Hash.new(default)`
17, the non-local multi-assign 15, `freeze`+`frozen?` 15, `Array#insert` 5 and
`Time#localtime` 5. Lists: `/tmp/exp/n61/sole1.tsv`, `/tmp/exp/n61/ivar103.txt`.

Conclusion: nomination follows the annotation-based list, not the line count. The
poly-ivar slot is the largest single reason by 3x. Re-checked after this commit that
all 103 still refuse (the rung touches none of them). Also re-checked here that
iteration 59 already measured the `Hash#key?`-on-a-boxed-hash arm this list reads
like: 0 PASS / 8 DIFF / 2 BUILDFAIL, so it stays parked, not nominated.
