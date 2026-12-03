# The class-object / `Method` value bucket: sizing and the landed Method slice (2026-12-03, iteration 34)

Assigned item: re-derive the `method 'class'` and `method 'method'`
sole-obstacle sets from `SPINEL_CRYSTAL_WHYS=1` over the corpus list, classify
them, and land only a slice worth >= 3 gains with no PASS regression and no
REFUSED→DIFF.

## Sizing (survey at the n219 HEAD, before any change)

`SPINEL_CRYSTAL_WHYS=1` over all 9,159 corpus programs (one log per program,
`/tmp/exp/alllogs`), then the programs whose distinct why-SET is exactly one
reason:

- **`method 'class'`: 10** sole-obstacle programs (the handoff's 24 counted
  programs outside the corpus list).
- **`method 'method'`: 4** sole-obstacle programs (the handoff's 20; the
  2026-12-02 census's 27 has been mostly closed by n199–n208).

The refreshed sole-obstacle histogram's largest families are now `an instance
variable with a poly/unknown type` (110), the builtin-exception catch texts
(`NoMethodError` 71, `TypeError` 37, `NameError` 11), `<<` on an immutable
String (40), `proc` (28), keyword/rest parameters (25), lambda/proc (25) and
the poly-yield gate (24).

### The 10 `class` programs, by shape

| shape | programs | needs |
| --- | --- | --- |
| real class object: `.new`/class-method call from `self.class` | `bundle_classd_36`, `class_receiver_block_after_struct_widen`, `implicit_reader_shared_string_copy`, `inherited_cmethod_self_class`, `module_builtin_name_class`, `user_dup_clone_freeze_owned` | the parked class-VALUE model (a runtime class tag + per-class dispatch) |
| `.class` only RENDERED (print position, through a rescue modifier) | `issue_2967` | plus `Dir#seek`/`Dir#fileno` (Crystal's `Dir` has neither) |
| `.class` printed from an `instance_eval` block | `main_self_paths` | plus the top-level `self.label = …` setter (Crystal parses a bare `label=(…)` as a LOCAL ASSIGNMENT — probed) and the analyzer's `.itself()` lowering of `instance_eval` on a non-object receiver |
| class value returned from a method, `.name` read | `name_reader_two_types` | plus `Class#name` on a class VALUE held by a variable (passing `Integer` into a method prints Crystal's `Int`) |
| class value returned through a lambda | `proc_returns_class` | the proc VALUE carrying a class value (the lambda's `.class` is not the print's direct argument) |

The render positions were implemented as a probe (print context through
`ParenthesesNode`/`RescueModifierNode`/statement lists, `.class` discarded in
statement position, the method-tail arm widened to builtin scalars): all four
emit, but NONE reaches PASS without one of the extra pieces above, and three
turn REFUSED→BUILDFAIL/DIFF (`issue_2967`, `main_self_paths`,
`name_reader_two_types`). The item's rule forbids that, so the probe was
reverted; the four measured next seams are recorded above and in the phase
entry.

## Landed slice: the `Method` bucket (4 sole-obstacle programs, 3 gains)

At HEAD the bind rewrite (`cr_bound_method_bind`, `cr_bound_method_local_ok`)
folds `<recv>.method(:lit).call(...)` into the direct call and folds
`.name`/`.arity`/`.class` from the literal/target. Four programs stayed refused:

- `test_public_method` — the bind spelled `public_method` (Object#method's
  visibility-checking twin) was not recognised, and a String LITERAL receiver
  was not in the stable-receiver list. Both added: `cr_bound_method_bind`
  accepts `public_method`, and a `StringNode` receiver is stable (the backend's
  String is immutable, so re-evaluating the literal hands back the same value).
- `test_method_name_symbol` — `p id(c.method(:add)).name` passes the Method
  through an identity method. `cr_bound_method_bind_of_read` now follows a
  callee whose whole body is one read of one of its parameters
  (`def id(x); x; end`) and binds the argument at that index. This is an AST
  check, not `scope_ret_param`: that fact only answers for String-returning
  methods (the fresh walk), and a Method is not a String.
- `test_typed_array_adapter_method_ret` — `m = [sa.method(:push)][0]` stores the
  Method in a fresh one-element array literal. `cr_bound_method_bind_val`
  resolves a constant-index read of such a literal to the bind, and the local
  certification then drops the write as before.
- `test_bound_method_gc` stays refused: the Method is RETURNED through two
  methods (`c.own_bm` then `make_bm`), so re-evaluating the bind at each read
  would re-create the receiver — a Method VALUE is required.

## Measurement

- The 218-program `.method`/`public_method` family run through
  `scripts/crystal_corpus.sh`: **REFUSED→PASS** x3 (above) plus
  `test_transform_values_block_argument`, whose emission is UNCHANGED by this
  slice (its baseline row is stale relative to HEAD's emitter), and no
  PASS→anything transition and no new DIFF.
- A 15-program final subset on the reverted tree: 6 PASS (the three gains +
  three canaries), 8 REFUSED (the class targets and the remaining method
  programs), 1 BUILDFAIL (`test_setter_nullable_result`, its baseline verdict).
- Manifest delta is exactly the three gain programs (2,694 → 2,697 emitted).
- `scripts/crystal_agent_gate.sh`: green (agree=177 refuse=18 diverge=0;
  inventory 34 rows, 0 fixable).

Counts at HEAD: **2,540 PASS / DIFF 35 / EXITDIFF 2 / BUILDFAIL 120 / REFUSED
6,462** (2,697 emitted of 9,159).
