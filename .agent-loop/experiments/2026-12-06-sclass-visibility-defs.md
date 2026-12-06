# 2026-12-06 — `private def self.x` / `protected` / `public` in a `class << X` body (n295)

Item: the cheapest of the four `class << obj` rungs n292 left. Three programs are
REFUSED with `class << obj` as a named obstacle and hold visibility defs in a
`class <<` body: `test_singleton_class_visibility_def` (the target),
`test_sclass_const_visibility`, `test_singleton_body_declarations`.

## Census (head build, `SPINEL_CRYSTAL_WHYS=1`)

    $ for t in singleton_class_visibility_def sclass_const_visibility singleton_body_declarations; do
        SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/$t.rb -S 2>&1 >/dev/null; done

* `singleton_class_visibility_def` — `class << obj` (5) and NOTHING ELSE.
  The only claimable program.
* `sclass_const_visibility` — also carries the parked exception-class CATCH
  mapping (`NoMethodError`): unclaimable by this rung.
* `singleton_body_declarations` — also carries three `a call on a class value
  ('Shape.count')` obstacles (n743's class-value bucket): unclaimable.

So the whole measurable gain of this rung is the one target program.

## The target bundles five shapes — which ones actually cost anything?

`private def pz = 1` (endless) beside `def ok = pz`; a `protected`/`public` pair;
`private def scale(x, by: 2)` (a keyword argument); the `module M; class << self`
twin; and `private def inner = :yes` under a literal `if`.

Probe A — can a Crystal class method call a PRIVATE class method bare? A
two-class `.cr` by hand (`/tmp/opencode/exp/sclassvis/p1.cr`), `crystal run`:

    class E
      private def self.pz
        1
      end

      def self.ok
        pz
      end

      protected def self.q
        4
      end

      def self.ok2
        q + 1
      end
    end
    pp E.ok, E.ok2

    module M
      private def self.helper(s)
        s.upcase
      end

      def self.shout(s)
        "#{helper(s)}!"
      end
    end
    puts M.shout("hi")

Result: `1`, `5`, `HI!` — Crystal resolves a bare call to a `private def self.x`
and to a `protected def self.x` from another class method, exactly as Ruby does.
**Visibility is therefore a spelling, not a call-site question**, and the marker
can be carried into the emission instead of dropped: an outside call to a private
class method is Ruby's run-time `NoMethodError` and Crystal's build error, so it
can cost an exposure but never a wrong answer. Dropping the marker would have
been the hidden divergence.

Probe B — is the KEYWORD-ARGUMENT shape already supported? It is the analyzer's
`def self.` spelling, not the singleton node, so the only question is n289's
keyword surface:

    class W
      def self.scale(x, by: 2) = x * by
      def self.run(v) = scale(v) + scale(v, by: 10)
    end
    p W.run(3)

The HEAD emitter writes

    class W
    def self.scale(x : Int64, *, by : Int64 = 2_i64)
      x * by
    end
    def self.run(v : Int64)
      sp_nil_recv(scale(v), "+") + sp_nil_arg(scale(v, by: 10_i64), ...)
    end
    end

and `crystal run` answers `36`. **The keyword shape costs nothing.**

Probe C — node shapes (`--dump-ast`):

* `private def pz = 1` is a `CallNode` `name=private, receiver=-1, block=-1`
  whose single argument (through an `ArgumentsNode`) is the `DefNode` with
  `receiver=-1`. Same for `protected`/`public`. So the body statement the gate
  sees is not a DefNode at all — that is exactly why it refuses.
* `if true ... end` is an `IfNode` with `predicate=TrueNode`,
  `statements=StatementsNode`, `subsequent=-1`.

Probe D — `private def h = 1` in a PLAIN class body is refused today with the
generic `method 'private' is not in the Crystal subset`, so this rung is a slice
of a wider modifier-form family; the wider family is not this item and is not
touched here.

## Conclusion / design

Widen the `class << self` arm (`cr_sclass_self_defs`, the gate n292 left in
place) by two accepted body statements — the item needed both, since the target
bundles them:

1. a `private`/`protected`/`public` modifier around a plain def, emitted as
   Crystal's own `private def self.x` / `protected def self.x` (`public` is
   Crystal's default and needs no marker);
2. an `IfNode` whose predicate is a literal `true`/`false`: Ruby runs one branch
   where the type body is defined, so the taken branch's statements are the
   body's and the untaken branch's are not emitted (its defs are simply absent,
   as in Ruby). A non-literal predicate keeps the refusal.

`cr_emit_sclass_const` (the `class << Const` STATEMENT arm) is NOT widened: the
only program that would use it (`test_sclass_const_visibility`) is unclaimable,
and a second arm is a second exposure surface.

## Frontier re-survey with the same binary (`scripts/crystal_obstacle_survey.sh`, -P 12)

9,159 programs, **6,305 refused** by exit status where the emission manifest
counts **6,296** — 9 programs emit output *and* exit non-zero, so the two counts
describe one population; **2,313** programs have exactly one distinct obstacle.
Sole-obstacle leaders: `method 'X' is not in the Crystal subset` 456 (a mask), the
exception-class catch mapping 219 (+25 "no Crystal equivalent"), a poly/unknown
ivar type 188, a lambda/proc literal 83, pattern matching 81, a 64-bit overflow
67, immutable-String `<<` 56, a yielding method with a poly-receiver call 43, a
positional keyword-argument hash 42, "Crystal's Object has no such method" 41, a
class value 37, multi-assign with a non-local target 36, a side-effecting
class-body statement 35, `SplatNode` 31, `class << obj` 13.

The 456 mask split by NAME, from per-program `SPINEL_CRYSTAL_WHYS=1` logs over
6,079 refused programs (a `join` lost 217, so lower bounds): `proc` 33, `Complex`
26, `class` 25, `method` 19, `ffi_func` 17, `define_method` 10, `b` 9, `hash` 7,
`eval` 4, `encoding` 4, `class_eval` 4, then a 1-3 tail. Every name at 10+ is a
parked value model, so the largest UNPARKED rung is `b` — six programs whose only
obstacle is `method 'b'` (`"hdr".b`, `"abc".b`, `"\x01\x02\x03".b * 4`,
`"".b.encoding`), the binary-encoded copy on top of n827's `SpEncoding`.

Method note for the next survey: the script masks every quoted name to `'X'`, so
its buckets cannot be split by name; and building the refused list as
`manifest('-') ⨝ corpus list` needs `sort -t$'\t' -k1,1` on the joined key —
a plain `sort` sorted on the whole line and dropped 217 programs from the join.
