# Blockers

Items the loop cannot proceed on without a decision, a dependency, or a new
Crystal version. An item is parked here only with a concrete reason and the
cheapest experiment that would unblock it. Parked items do not stop the loop:
the agent takes the next frontier item.

| date | item | reason | unblock experiment | status |
|------|------|--------|--------------------|--------|
| 2026-10-25 | `test_poly_recv_hash_dup` (M2, reclassified `fixable` → `structural`) | The row is not a dispatch typo. Once the MatchData false positive is removed (`Router.match` is a user method), the program still fails to build: `first_value(h)` receives a poly-typed Hash whose Crystal literal type is the heterogeneous union `Hash(Symbol, Hash(String,String) \| Symbol)`, and the backend has **no poly boundary boxing** (`CR_POLY_BOXED` is 0, so a poly parameter is emitted with no annotation and call arguments are not boxed). A prototype that routed every poly Symbol/String-key read through `sp_poly_hash_index` plus an `SpValue`/`SpBox` overload made the target build and print `7`, but regressed **4 baselined PASSes** (`test_issue_2903`, `test_poly_recv_aref_box_arm`, `test_poly_recv_aref_str_key`, `test_struct_member_in_block`) because the helper returns boxed `SpValue` and widens concrete accumulator/arithmetic flows. Reported honestly rather than landed. | Prototype the P22 boundary boxing for one top-level def with a poly parameter (`first_value` in `test_poly_recv_hash_dup`): annotate `h : SpValue`, box the call argument, and add an `SpValue`/`SpBox` overload of `sp_poly_hash_index`; measure the 18-program poly-read subset before considering `CR_POLY_BOXED` on. | parked (needs the poly-container rung) |
