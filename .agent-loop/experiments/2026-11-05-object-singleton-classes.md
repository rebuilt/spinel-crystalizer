# Object-singleton classes and boxed `respond_to?` (iteration 750, 2026-11-05)

## Item

The singleton-def family (`test_singleton_deep_paren_receiver`,
`test_singleton_parent_object_poly_dispatch`).

## Measurement

`def (obj).m` gives the analyzer a synthesized `<Host>__sg_N` class; the object
is constructed as `ParenReceiver__sg_2.new()` but no such class was declared
(`undefined constant ParenReceiver__sg_2`), and the singleton def itself was
emitted as a bare top-level `def answer`. Once the class is declared, the
second program builds and dies in `sp_send_any` on a boxed `respond_to?(:show)`
with one argument (the generated `sp_box_send` arms are zero-argument only).

## Change

- Every synthesized `*__sg_*` class with a def is declared after Pass 1.
- A top-level `def (obj).m` is skipped in Pass 1 and emitted in Pass 2 at the
  statement's position inside `class <sg-class>` (Ruby defines it there).
- `respond_to?(:name)` on a boxed value (`cr_node_is_spvalue`/`cr_recv_boxed`,
  literal Symbol) goes through the gated `sp_respond_any(v, name)`: it unboxes
  an `SpBox`, normalises an `__sg_` runtime class name to its host, and answers
  from an emitted per-class table (instance defs, readers, writers and the
  object-singleton methods of that host, through the ancestor chain).

## Result

Manifest delta 3 programs:

- `test_singleton_deep_paren_receiver` BUILDFAIL→**PASS**
- `test_singleton_parent_object_poly_dispatch` BUILDFAIL→**PASS**
- `test_case_when_matcher_any_subject` BUILDFAIL→**DIFF**: Crystal hoists type
  bodies, so `def M.===` is visible to the `case` statement written BEFORE it
  (Ruby defines it at that point). This is the known METHOD-VERSION family
  (`Crystal` cannot express per-position method versions); recorded as a DIFF
  and its inventory row is owed at adoption (the inventory gate rejects a row
  for a program the committed baseline still calls BUILDFAIL).

No PASS regression. Gate green (manifest PASS, inventory PASS at 32 classified
rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,657 / DIFF 32 (1 new: `test_case_when_matcher_any_subject`, row owed) /
EXITDIFF 2 / BUILDFAIL 262 / REFUSED 7,207**.
