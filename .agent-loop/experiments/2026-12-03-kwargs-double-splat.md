# A `**hash` call site into a method that declares keyword parameters

Iteration 52 of the 2026-12-03 run, phase n237. The item was the first
`## NEXT` probe of iteration 51: `rect(**c)` and `width(text, **{scale: 2})`
(the two sole-obstacle programs `test/issue_2885.rb`,
`test/sum_block_poly_elems_typed_param.rb`), plus the sizing of the 44-program
keyword/rest tail.

## What CRuby does (probed on the corpus oracle, ruby 4.0.9)

    def f(a:, b: 2); def g(a:, b:, c:)
    f(**{a: 1, z: 9})      -> ArgumentError: unknown keyword: :z
    f(**{b: 1})            -> ArgumentError: missing keyword: :a
    f(**{})  g(**{})       -> ArgumentError: missing keyword: :a   /  missing keywords: :a, :b, :c
    f(**{z: 1})            -> ArgumentError: missing keyword: :a   (required BEFORE unknown)
    f(**{"a" => 1})        -> ArgumentError: missing keyword: :a   (a String key binds nothing)
    f(a: 1, **{"b" => 2})  -> ArgumentError: unknown keyword: "b"  (rendered by #inspect)
    f(a: 1, **{3 => 2})    -> unknown keyword: 3      f(a: 1, **{nil => 2}) -> unknown keyword: nil
    f(**{a: 1, b: 2, z: 1, y: 2}) -> unknown keywords: :z, :y  (HASH insertion order)
    f(**nil)               -> ArgumentError: missing keyword: :a   (`**nil` supplies none)
    f(**5)                 -> TypeError: no implicit conversion of Integer into Hash
    class H2; end; f(**H2.new) -> TypeError: no implicit conversion of H2 into Hash
    class H; def to_hash; {a: 7}; end; end; f(**H) -> binds (to_hash is NOT modelled)

So the check order is: (0) convert to a Hash, (1) every required keyword present in
DECLARATION order, (2) every key declared in the hash's own order, a non-Symbol
key rendered by `#inspect`, (3) bind.

## Emission

`.agent-loop` gate: `cr_emit_kw_splat_call` (called from
`cr_emit_kw_call_guard` when the trailing keyword hash is exactly one
`AssocSplatNode`) and, for a LITERAL `**{…}`, the `NK_KeywordHashNode` argument
arm in place.

A literal splat needs no temp: `**{scale: 2}` emits `scale: 2_i64` in the normal
argument list, after the static missing/unknown check (a raise is claimed only
when every value is a pure read, because Ruby evaluates the arguments before it
binds).

A run-time splat binds the source ONCE and spells Ruby's order inline:

    (begin;
      __kwo1 = <hash>;
      __kwo1.nil? ? raise ArgumentError.new("missing keyword: :a")
                  : (begin;
                      __kwv1 = sp_kw_splat_hash(__kwo1);
                      __kwm1 = [] of String;
                      __kwm1 << ":a" unless __kwv1.has_key?(:a);
                      raise ArgumentError.new("missing keyword(s): …") unless __kwm1.empty?;
                      __kwu1 = [] of String;
                      __kwv1.each_key { |__kwk| __kwu1 << __kwk.inspect unless __kwk == :a };
                      raise ArgumentError.new("unknown keyword(s): …") unless __kwu1.empty?;
                      f(x, a: __kwv1[:a]);
                    end);
    end)

Design facts measured on the way:

* the operand is emitted by the normal call path (`cr_emit_call_inner`, re-entered
  with `kw_splat_call` set so the rung does not fire again) — every name rewrite
  and receiver rule still applies; the named arguments come from the argument
  arm, which reads `__kwvN[:k]`;
* `__kwvN[:k]` is a plain `[]` (never `[]?`): every required key was checked
  present, and Crystal's `Hash#[]` answers `V` there;
* the callee must declare only REQUIRED keywords. Ruby OMITS an absent OPTIONAL
  one and runs the def's own default, which no call site can spell — those keep
  the named refusal (`test_kwargs_double_splat_forward` is one);
* `sp_kw_splat_hash` is a gated helper pair (`Hash(K,V)` → itself,
  anything else → `raise TypeError.new("no implicit conversion of <class> into
  Hash")`; `sp_ruby_class_name` supplies Ruby's class name). A *definite*
  Symbol-keyed hash skips it; a String/Integer-keyed hash takes the static
  `missing keywords` raise instead (no Symbol key can be present);
* an operand whose emitted type is statically `Nil` forced the ternary shape:
  `if x.nil?; raise …; end; y = h(x)` left the block with "no type" when the
  operand was statically nil (Crystal 1.19: `can't execute … has no type`).
  The ternary puts the checks in the Hash arm, so the nil arm is the whole
  reachable expression there;
* `TypeError` is not a Crystal class: the helper block sets
  `uses_class_render_type_error` so the gated `class TypeError < Exception`
  appendix is emitted, and the raise lives in a METHOD because top-level code
  is type-checked before the appendix's class definition exists.

## Measured

* the emission delta is EXACTLY three programs:
  `test_issue_2885`, `test_kwargs_double_splat` (both assigned), and
  `test_sum_block_poly_elems_typed_param`;
* a targeted corpus run over those three: **3 PASS / 0 other** — so
  **3 REFUSED→PASS**, byte-identical to CRuby, 0 PASS regressions;
* the error-path probe (`f(**h)` with an unknown key, a missing key, a
  String-keyed hash, two unknown keys, an empty hash, a literal splat with a
  missing key, a nil operand) matches CRuby byte-for-byte;
* still refused by name, each for a measured reason: an optional keyword
  parameter (`test_kwargs_double_splat_forward`), a receiver, a heterogeneously
  keyed hash (`{a: 1, "q" => 1}`), a repeated or computed key, a positional
  argument with a side effect, and a `**` operand whose static kind is a
  definite non-Hash (`f(**5)`).

## Not carried (recorded for the next item)

* `test_kwargs_double_splat_forward` needs the OPTIONAL keyword shape: Ruby
  binds the def's default for an absent key, so the call site would have to
  omit the argument — that becomes possible once the argument arm can emit a
  named argument CONDITIONALLY, which Crystal's named arguments cannot do
  without the def default running at the callee. The cheap spelling is a
  per-key `if` at the call site that passes the DEFAULT EXPRESSION, which needs
  the default's own parameter references to resolve — a separate rung.
* the 9 sole-obstacle "a keyword-argument hash in a positional position"
  programs are unchanged by this rung: the reason is the `NK_KeywordHashNode`
  fall-through (`cr_kw_callee_positional_hash`), which is a different arm.
