# 2026-12-06 — n303: `@x ||= value` on a boxed (POLY) ivar slot (item 90)

**Hypothesis.** The boxed ivar slot (`SpValue?`, the analyzer's `TY_POLY`) can carry
Ruby's `@x ||= v` exactly, because two facts hold there that do NOT hold on a
concrete slot: (a) a store of `nil` is representable (the store path already uses
`sp_store_any`), and (b) Ruby's truthiness of the boxed value is expressible with
the existing gated `sp_truthy_opt` (a boxed `nil`/`false` reads truthy in Crystal,
so `@x ? … : …` would be wrong). Crystal's `||=` on a nilable ivar is the same
test-or-store, so only the truthiness and the re-boxing need to change.

**Experiment 1 — hand-patched emitted file (before touching the emitter).**
`bin/spinel test/issue_3210.rb` refuses; the refusal is this construct, so the
emitted file was hand-edited to the proposed spelling, keeping `v` unevaluated in
the false branch (Ruby's laziness):

    (sp_truthy_opt(@h) ? @h : (@h = sp_box({"foo" => 1})))

`crystal build` succeeded and the binary printed `before: nil` /
`after: {"foo"=>1}` — CRuby's answer. Crystal facts confirmed: an ivar assigned a
Hash literal then `||=`'d is `Hash(String, Int32) | Nil`, and Crystal never
narrows it after the `||=` (so a compound write on a CONCRETE slot still cannot
be emitted without re-spelling the declaration).

**Emitter change.** `NK_InstanceVariableOrWriteNode` in `cr_emit_expr_raw`: the
shared concrete/boxed refusal is split in two — a value that must keep an SpStr
handle (a fresh buffer or a mutable-String local), and the slot carrier. Only
`oslot == TY_POLY` is claimed; `TY_UNKNOWN` and the container carriers
(`TY_POLY_ARRAY`, `TY_HASH_*`) keep the refusal, because nil is not representable
in them and Crystal's initial value (an empty array/hash, or `uninitialized`) is
not Ruby's `nil` — measured with a four-slot probe: the POLY slots reproduce
Ruby's answer, `@arr ||= [1]` on the `Array(SpValue)` carrier does not.

**Result.** Manifest delta: exactly one program (`test_issue_3210`, REFUSED →
PASS, byte-identical to CRuby; `git diff` is the one arm, 24 insertions). The
subset of every `||=`-mentioning program in `test/` (282 files) with this binary
reads PASS 7 / BUILDFAIL 2 / REFUSED 273. Six of the seven PASSes and both
BUILDFAILs are programs the COMMITTED manifest already records as emitting (they
come from the n302 rung and their emission hash is unchanged — the corpus
baseline still calls them REFUSED, which is the debt the driver's next delta run
pays); this rung contributes `test_issue_3210` alone. `test_issue_3219` keeps its
refusal at the next obstacle (`to_sym`), `test_share_self_call_past_plan_handle`
at this arm's SpStr-value refusal. No baselined PASS moved; no new DIFF.

**Residual (pre-existing, not this rung).** Truthiness of a boxed slot that holds
a boxed *nil* is over-approximated: after `c.set(nil)` a `!!@k` prints `true`
where Ruby prints `false`. Proved independent of this arm with a probe that
contains no `||=` at all (`exp3/probe3.rb`): HEAD emits `@k = sp_box(v)` for the
store, so the `SpValue?` slot is non-nil and both `!!@k` and `@k.nil?` answer the
wrong way. The store, not the test, is the cause; `cr_local_is_boxed_spvalue`'s
comment records the same trade-off for locals and it is why the boxed-slot
`[]`-family was refused at n272. It is not reachable from this change: every
`||=` program in the corpus is accounted for above with no DIFF. The cheap
refinement, if a program ever needs it, is to store a literal `nil` argument as
the slot's own `nil` rather than `sp_box(nil)`; the general fix is the boxed-slot
model (nil as a carrier state), not this arm.
