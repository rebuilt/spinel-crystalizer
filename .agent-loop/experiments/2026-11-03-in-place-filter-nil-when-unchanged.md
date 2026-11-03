# 2026-11-03 — in-place filters answer nil when nothing was removed (1 DIFF→PASS)

## Item

`test_poly_filter_bang_stmt_block` differed on one line:

```ruby
b = [7, 8.5]
p b.reject! { |x| if x.is_a?(String) then true else ...; false end }.nil?
# CRuby true (nothing removed -> reject! answers nil); emitted false
```

Crystal's `Array#reject!`/`select!` always answer the receiver; Ruby answers nil
when nothing was removed (`delete_if`/`keep_if` always answer the receiver, which
Crystal already matches).

## Experiment first

A helper taking `&block : T -> Bool` with `forall T` does not compile here
(`undefined constant T` for the block restriction), so the emission is INLINE with
temps that evaluate the receiver once:

```crystal
(begin
__spa3 = <recv>
__spn4 = __spa3.size
__spa3.reject! do |x| … end
__spa3.size == __spn4 ? nil : __spa3
end)
```

The gate is the VALUE position (`g->cur_ctx.value`) plus an array-ish/POLY
receiver, so the statement form (`items.reject! do … end`, whose answer is
discarded) keeps the plain spelling.

## Measured

Manifest delta is exactly ONE program, which goes **DIFF→PASS**
(`test_poly_filter_bang_stmt_block`, byte-identical to CRuby). Its inventory row
is owed to the next adoption.

## Residual

`delete_if`/`keep_if` keep the native spelling (their answer is always the
receiver in both languages).
