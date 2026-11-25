# 2026-11-24 (iteration 56, phase n86): a splat into a class constructor, and Time#zone's name

## Item

`test/boxed_reader_named_like_time_method.rb` refuses at line 11,
`tracks = [nil, Track.new(*[3])]` — `SplatNode` is the sole obstacle. n82 built the
splice (`cr_call_args_spliced`) for a CALLEE SCOPE or a variadic builtin; a
constructor has no scope of its own, and `cr_splat_variadic_call` does not list
`new`. n82 measured the ungated route (1 PASS, 11 REFUSED→BUILDFAIL) and n85 left
the row in `## NEXT`.

## Hypotheses, and the cheapest program that discriminates each

**H1 — the list the splice binds to is the class's own (or inherited)
`initialize`.** Reuse `cr_ctor_scope_chain` (already used by the `keyword_init`
Struct rung) instead of teaching `cr_callee_scope_of_node` about `new`.

```
/tmp/exp/splatnew/p1.rb   class T; def initialize(a, b); @a=a; @b=b; end; end
                          p T.new(*[1, 2])            # plain ctor
/tmp/exp/splatnew/p4.rb   class B; def initialize(a); @a=a; end; end
                          class D < B; end
                          p D.new(*[7]).instance_variable_get(:@a)   # inherited
```

Result: both emit and are **byte-identical to CRuby**. The gate keeps everything it
already had (no rest/kwrest/keyword/forwarding parameter, no block beside the
splat), so `p2.rb` (`def initialize(a, *rest)`) keeps its named refusal.

**H2 — a Struct's synthesized constructor must stay refused.** A `Struct.new(:a)`
takes its members through a generated list whose Crystal spelling (above all
`keyword_init: true`, iteration 30) this splice does not produce, and its arity
would match exactly, silently binding wrong. `cr_ctor_scope_of_new` therefore
returns NULL when `scope_is_struct_synth` holds: `p3.rb` (`S = Struct.new(:a);
p S.new(*[1])`) still refuses, by name.

**H3 — the program's second seam is Ruby's `Time#zone`.** The same file's last
line, `[Time.at(0).utc, Track.new(6)].each { |t| p t.zone }`, emitted Crystal's
raw call and the subset run turned REFUSED into a **DIFF** on one line:

```
- "UTC"
+ Time::Location::Zone(UTC +00:00 (0s) STD)
```

Ruby answers the zone's NAME; Crystal answers the whole `Time::Location::Zone`.
Measured on this host (`TZ=America/Los_Angeles`, Crystal 1.19.1):

| receiver | CRuby `#zone` | Crystal `#zone` | `z.name` | `t.location.name` |
|---|---|---|---|---|
| `Time.utc(2020,1,1)` | `"UTC"` | `Zone(UTC +00:00 (0s) STD)` | `UTC` | `UTC` |
| `Time.at(0).utc` | `"UTC"` | `Zone(UTC +00:00 (0s) STD)` | `UTC` | `UTC` |
| `Time.local(2020,6,1,12)` | `"PDT"` | `Zone(PDT -07:00 ...)` | `PDT` | `America/Los_Angeles` |
| `Time.local(2020,1,1,12)` | `"PST"` | `Zone(PST -08:00 ...)` | `PST` | `America/Los_Angeles` |
| a fixed `+05:30` location | `nil` | `Zone(+05:30 +05:30 (0s))` | `+05:30` | `+05:30` |

so the rule is `z.name == t.location.name && z.name != "UTC" ? nil : z.name`,
verified in Crystal against CRuby on every row above (all five match). The fixed
offset is unreachable from the corpus anyway: `Time#getlocal(offset)` is refused
("Ruby's getlocal(offset) has no Crystal form").

## The measured trap: the receiver is a UNION, not a Time

The receiver above is a block parameter over a MIXED literal (`Time | Track`),
where `Track` has its own `zone`. `cr_expr_may_time` cannot see it (a block
parameter has no `LocalVariableWriteNode` for the walk to climb — the emitter
synthesises `t = __cr_elemN`), and the poly clause of a normal arm declines
because a program class owns the name: that is the parked member-list dispatch.

What the probe shows is that the arm does not need the member list *here*, as long
as the helper's generic arm DELEGATES instead of raising:

```crystal
def sp_time_zone(x)
  x.is_a?(Time) ? sp_time_zone(x) : x.zone
end
```

Any member that has no `zone` fails to compile in that spelling exactly as it fails
in the raw call the emitter emits today, so the generic arm is behaviour-preserving
for non-Time members and corrects the Time one. Measured: the target builds and is
**byte-identical to CRuby** (`diff -u` clean), and the three program-object call
sites in the same file (`track.zone`, `t.zone` on a `Tz`, the Struct member) still
print their own `Int64`.

## Gate and blast radius

* manifest delta: **exactly one row** — `test_boxed_reader_named_like_time_method`
  went from un-emitted to `7a2bc9a8…`. Nothing else in 9,159 programs emits a
  `zone` call, so the arm's blast radius is that program alone.
* targeted subset (every `.zone` / `new(*` / `Zone` / `getlocal` / `Time.at`
  program, 216 programs, plus the four splat probes): **one transition**, the
  target REFUSED→PASS, 31 PASS / 1 BUILDFAIL / 184 REFUSED, 0 regressions.
* `crystal_agent_gate.sh`: green (agree=132 refuse=17 diverge=0, manifest ok for
  9,159, inventory 32 rows). `crystal_status.sh --check`: PASS.

## Conclusion (landed)

Both pieces land: `cr_ctor_scope_of_new` (the constructor as the splice's callee,
struct-synthesized ctors refused) and the gated `sp_time_zone` with its delegating
generic arm. HEAD reads **2,256 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 /
REFUSED 6,777**.

## Recorded, not landed

* The delegating generic arm is a template for the parked member-list dispatch, but
  it only works when *every* member answers the name (or fails identically). It is
  not a substitute for the member list in the `sp_strx_any` family (iteration 670's
  regressions stand): there the helper's own arms *swallow* the value.
* A `Time`-typed receiver is the only statically-provable one; a union receiver
  whose other member LACKS the name still needs the parked model.
