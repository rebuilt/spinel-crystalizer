# 2026-12-02 — the analyzer's `__bam_N` builtin-Method wrapper at the call site

## Question

`recv.method(:op)` on a BUILTIN is retargeted by `desugar_builtin_method_obj`
(src/analyze.c) at a synthesized top-level wrapper

    def __bam_N(__bam_r, ...) = __bam_r.<sym>(...)      (receiver bound)
    def __bam_N(__bam_r, ...) = Integer(__bam_r, ...)   (Kernel function)

and the Method's literal is rewritten to the wrapper's name, so n198's bind
rewrite turns `a.method(:[]).call(0)` into `a.__bam_N(0)` — which the emitter
refuses by name. Which programs does that refusal hold back, and what does the
analyzer leave in the wrapper for the emitter to reproduce?

## Read of the analyzer

* The wrapper's def node carries `bam_sym` (the Ruby method), `bam_poly` (the
  receiver travels BOXED in a one-element array), `bam_lambda`/`bam_cmp`/
  `bam_num` (Method#arity facts) and an `attr_write` mark on an accessor's
  body call.
* The body is exactly one CallNode. Its receiver is the `__bam_r` read when the
  wrapper BINDS a receiver; a Kernel wrapper's body call has no receiver.
* `bam_call_argc` fixes the forwarded count only when every site agrees; when
  they disagree the wrapper takes a rest and `splat_dispatch_on_length` puts
  Ruby's run-time arity dispatch (and its ArgumentError text) in the BODY. A
  direct call-site spelling cannot carry that body.
* A binop wrapper (`__bam_r <op> __bam_a`) always takes ONE operand
  (`nfwd = 1`), and the C backend raises Ruby's ArgumentError for any other
  count at the call site (`bam_binop_wrapper` + `bop_ops`).

## Measured at HEAD (SPINEL_CRYSTAL_WHYS=1)

| program | seam |
| --- | --- |
| `builtin_array_method_capture` | `__bam_10` ×3 (`mget[i]`, one-arg `[]`) |
| `method_call_shared_string_index_arity` | `__bam_12` ×3 (sites 1/2/3 args → variadic) |
| `bound_builtin_method_forwards_args` | `__bam_N` ×4 + `method 'method'` (sites disagree) |
| `method_object_poly_builtin_receiver` | `__bam_N` ×6 (poly receivers) |
| `bound_operator_method_arg_count` | `__bam_N` ×6 (splat sites, arity dispatch) |
| `class_method_open_class_call` | `__int_to_pair__0` (a different helper) |

## Decision

Land the call-site rewrite for the shape whose count the wrapper FIXES: no rest
parameter, no `bam_poly`, no attribute write, and a receiver position that
matches (`binds_recv` ⇔ the call has a receiver). Rewrite the callee name to
the wrapper body's own call name (so the `slice`→`[]` alias is honoured) and
leave the site's receiver and arguments untouched — every receiver gate, index
and store spelling, and special arm then applies exactly as for a written-out
call. A binop wrapper's operand count is Ruby's ArgumentError rule, emitted
statically from the wrapper's required count.

Decline (keeping the named refusal) the variadic wrapper (its arity dispatch
lives in the body), the boxed-receiver wrapper (self inside a one-element
array), and the accessor write.

## Result

See the commit; the manifest delta names exactly the programs that move.
