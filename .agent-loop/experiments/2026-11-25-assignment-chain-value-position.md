# 2026-11-25 — the assignment CHAIN in value position (phase n89)

## Item

`test/cached_element_literal_eq.rb` refuses with `LocalVariableWriteNode` and
nothing else, at line 10:

    n1 = n2 = n3 = n4 = 0

Ruby's chain is right-associative, so the inner write IS the outer one's
value — the same expression Crystal writes as `n1 = (n2 = 0)`. The value-position
arm of `NK_LocalVariableWriteNode` (src/codegen_crystal.c:19988) admits a
binding whose parent is an `ArgumentsNode`, or a parenthesised binding whose
wrapper stands as a statement value / a wider assignment's value / a call
argument / a control predicate. What it does not admit is the UNPARENTHESISED
binding whose DIRECT parent is another write node.

## Discriminating experiment

Two variants of the same program, `/tmp/opencode/exp/n89/`.

1. Chain expanded into four statements (`n1 = 0` x4):

       SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal variant.rb -S
       -> [spinel-crystal] classes=0 methods=0 poly_sites=0 unsupported=0

   So the chain is the program's SOLE obstacle — everything else (both gap
   arrays, `a[9] = 2`, the `== 1` element comparisons, the loop) translates.
   n489's warning that "a chain hides the nil-extension gap" is closed: the
   gap model (n528, n887) handles this program's arrays already.

2. Chain written WITH parentheses (`n1 = (n2 = (n3 = (n4 = 0)))`), i.e. the
   shape the existing arm already admits:

       unsupported=0
       emitted line 1870:  n1 = (n2 = (n3 = (n4 = 0_i64)))
       ruby test/...rb      -> [6, 11, 2, 10]
       ./paren.bin          -> [6, 11, 2, 10]
       diff -> IDENTICAL

   So the target emission is exactly what the arm would produce, Crystal
   accepts it, and it is byte-identical to CRuby.

## Conclusion

Nothing about the VALUES is at issue: the nested form evaluates each write once,
in Ruby's order, and Ruby answers the innermost value at every level. No purity
gate is needed (unlike a read-back pattern, the value is not duplicated — it is
written at its own position and read back by the enclosing write, exactly as
Ruby does), so no gate was measured for one.

Two things were decided against:

- `cr_local_reads_under` is NOT paid for by this rung. That walk only runs in
  the parenthesised + `WhileNode`-predicate branch; the new branch is a
  separate `else if` on the direct parent and calls nothing.
- An operator-assign parent (`n1 += (n2 = v)`, `x ||= ...`) and a
  `MultiWriteNode` parent (`a, b = (c = v)`, and its `LocalVariableTargetNode`
  children) stay refused: the first routes the value through the reader, the
  second destructures it.

Admitted parent kinds, in both the local and the instance-variable value arm
(`@a = @b = 0` and `n1 = @x = 0` are the same Ruby shape):
`LocalVariableWriteNode`, `InstanceVariableWriteNode`,
`ClassVariableWriteNode`, `GlobalVariableWriteNode`, `ConstantWriteNode`,
`ConstantPathWriteNode`.
