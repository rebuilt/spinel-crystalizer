# n140 — `g(&blk)`: forward the method's own named block parameter

Item from `## NEXT`: iteration 139 landed the NAMED block parameter
(`def m(&blk); blk.call; end`); its parked twin is the FORWARD,
`def outer(&block); inner(&block); end`, which n139 refuses by name
("Crystal writes `&blk` INSIDE the call's parens, which no call-site block
path can spell, and a dropped block would be a silent wrong answer").

## Frontier census (HEAD 055228d4c, this turn)

`SPINEL_CRYSTAL_WHYS=1` over the REFUSED list (541 programs define a `&name`
parameter): **38 refuse ONLY on `a block parameter (&x)`** (`/tmp/f114/sole.txt`,
per-program reason table `/tmp/f114/res.tsv`). Classified by hand, the clean
pure-forward targets are

  - `test/block_forward_block_arg.rb` — three shapes (bare self-call, typed
    receiver, top-level), every callee is `&block` + `block.call`;
  - `test/block_forward.rb` — additionally uses the ANONYMOUS `&`, which n139
    refuses separately, so it cannot move in this slice.

`block_forward_nilcheck`, `block_optional_unused`, `array_slice_unused_block`,
`boxed_merge_forwarded_block`, `hash_update_forwarded_proc_boxed`,
`block_param_from_every_block_call`, `poly_dispatch_block_arg`,
`forwarded_block_stored` stay refused: a nilable block, a Proc value, a builtin
target, or a poly receiver — the parked value models.

## Measured facts

1. **Crystal needs the restriction on the FORWARDER too.** (probe, Crystal
   1.19.1) `def forward(&blk); inner(&blk); end` builds only when the forwarder
   declares `&blk : (T...) -> _`; unrestricted it fails with
   `wrong number of block parameters (given 1, expected 0)`. So the forwarder's
   restriction has to be the CALLEE's, which is what n139's rung computes from
   the callee's own `.call` sites — the rung recurses.

2. **What the emitter sees.** A temporary debug print inside `cr_bp_reads`
   (`SPINEL_BP_DEBUG=1`, removed before the commit) on the two shapes:

   ```
   $ SPINEL_BP_DEBUG=1 bin/spinel --target crystal /tmp/exp/fw_a.rb -S
   bp: BlockArgumentNode expr=11 kind=97 name=block
   bp: READ d3
   $ SPINEL_BP_DEBUG=1 bin/spinel --target crystal /tmp/exp/fw_b.rb -S   # receiver form
   bp: BlockArgumentNode expr=22 kind=97 name=block
   bp: READ d3
   ```

   So `inner(&block)` reaches the walk as a `NK_BlockArgumentNode`, reachable as
   the call's `block` ref (once, not inside `arguments`), whose `expression` is
   a `NK_LocalVariableReadNode` (kind 97) of the parameter name. `cr_bp_reads`
   therefore marks `valread` and the def refuses — for BOTH defs of the pair:
   the forwarder through `valread`, and the callee because
   `cr_block_sites_pass` rejects the call site whose `block` is not a
   `NK_BlockNode`. Six refusals for the three pairs of the target program.

3. **The analyzer's forward desugar does not remove this shape.**
   `desugar_value_callable_forwards` (src/analyze_desugar.c:9751) rewrites a
   `&name` forward into its own block/splice forms, but it bails at
   `int recv = nt_ref(nt, id, "receiver"); if (recv < 0) continue;` for a bare
   call, and for the receiver form measurement (2) shows the emitter still
   receives the `BlockArgumentNode`. Either way the emitter's view is the raw
   `&block`, which is what this rung translates.

## Design (smallest rung)

Case B only — the PURE forwarder: a def whose block parameter is forwarded at
one or more sites and used for nothing else (no `.call`, no other read). A def
that both calls and forwards the block keeps the refusal (one restriction cannot
serve both, and the mixed use is not in the corpus).

- `cr_bp_reads` records the enclosing CALL NODE of a `&name` forward in a new
  `fw[]` list instead of setting `valread`; a nested block that re-declares the
  name sets `odd` (the shadowed name is not the parameter).
- `cr_blkparam_rung` gains Case B: the restriction is `cr_blkparam_rung` of the
  callee (resolved with `cr_callee_scope_of_node`), which must itself pass, and
  every site must agree. Recursion is bounded by a depth parameter (a forward
  cycle then refuses).
- `cr_block_sites_pass` accepts a `&name` site when the name is the ENCLOSING
  def's own block parameter and that def is a pure forwarder (`cr_bp_reads` on
  the owner scope, obtained with `comp_scope_of`). That is the soundness hinge:
  if the forwarder is not emittable the program is refused anyway, and a `&pr`
  over an ordinary Proc-holding local is still refused by name.
- Emission: `cr_call_forwards_blkparam()` recognises the site (name equals
  `g->cur_blkparam`, callee is a program def with a block parameter, not a safe
  navigation), skips the builtin special-call arms for it, and the generic call
  tail appends `&name` INSIDE the parens and drops the trailing block.

Measured dead ends / parked: nilable block (`blk.nil?`, `blk&.call`) — Crystal
rejects a default on a restricted block parameter, the Proc value model;
forwarding into a builtin (`each`/`merge`) or into a def with optional
parameters — the restriction is unknowable; the anonymous `&` forward.

## Result

`test/block_forward_block_arg.rb` REFUSED→PASS (see the commit message and the
phase entry); manifest delta and the gate are recorded there.
