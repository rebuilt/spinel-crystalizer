# Index compound assignment `a[i] op= v` (iteration 309)

## Hypothesis

The fresh sole-obstacle survey lists `IndexOperatorWriteNode` for 13 programs.
The emitter has no case for that node at all (the statement switch falls to the
generic kind refusal), while Crystal's own compound index assignment
(`h[:a] += "!"`, `a[0] += 10`) is exactly Ruby's for a concrete container and a
single index.

## Probe

```
h = {a: "x"}; h[:a] += "!"   -> {"a" => "x!"}   (both languages)
h2 = {a: 1};  h2[:a] += 5    -> {"a" => 6}
a = [1, 2];   a[0] += 10     -> [11, 2]
```

## Change

A statement case emits `<recv>[<index>] <op>= <value>` when the receiver is a
CONCRETE container (hash or typed array), the index list is one argument, the
receiver carries no widened/boxed pin, and the operator is one of `+ - * / %`
(Crystal carries those compound forms). Everything else — a pinned carrier, a
slice, another operator — keeps a named refusal.

## Result

Measured over the 6 programs whose emission changed:

```
REFUSED -> PASS       2  (hash_compound_assign_more, hash_new_default_block_assign)
REFUSED -> BUILDFAIL  3  (the next gap behind the compound store)
REFUSED -> DIFF       1  (str_index_cmp_multibyte)
```

No PASS lost; the ledger and the full gate are green. Expected at HEAD:
**PASS 1,208**, DIFF 58, BUILDFAIL 348, REFUSED 6,323.
