# A conditional arm's empty array literal takes the sibling local's element type

Program: `test/poly_each_receiver_gc_root` (BUILDFAIL at HEAD, now PASS).

## What stopped the build

The method

```ruby
def items
  fresh = []
  @items.each { |x| fresh.push(x) }
  fresh.empty? ? [] : fresh
end
```

emitted

```crystal
def items()
  fresh : Array(Sp_Box) = [] of Sp_Box
  ...
  if fresh.empty?()
    Array(SpValue).new
  else
    fresh
  end
end
```

The empty literal in the ternary's taken arm had no context, so it fell to the
boxed `Array(SpValue)`. The method's answer was therefore the Crystal union
`Array(SpValue) | Array(Sp_Box)`, every caller's element degraded to an
`SpValue`, and `b.name` on the yielded element was
`undefined method 'name' for SpValue`.

## Two pieces

1. `cr_emit_block_unbox` spelled the unbox target from the class's registered
   RUBY name (`sp_unbox_as(src, Box)`). A class whose leaf collides with a
   Crystal stdlib generic is declared `Sp_Box`, so the cast named Crystal's own
   `Box(T)` and could never match the container. It now asks
   `cr_emitted_class_name`, the spelling every other type site uses.

2. New `cr_empty_literal_sibling_elem`: an EMPTY array literal that is one arm
   of an `if`/`unless` whose OTHER arm is a local read takes that local's push
   evidence (`cr_pushed_spstr` / `cr_find_pushed_elem`, the same question the
   local's own declaration asks) and spells `Array(T).new`. A widened,
   unresolved or refused scan keeps the boxed fallback.

Hand-patched emitted program first: replacing only the empty literal with
`Array(Sp_Box).new` builds and prints `item-0,item-1,item-2,item-3,item-4`,
byte-identical to CRuby 4.0.9.

## Measurement

Manifest delta is exactly ONE program (the target), and the one-program corpus
run reports PASS. Gate green, no new DIFF, no inventory row.

Counts at HEAD: **PASS 1,878 / DIFF 32 / BUILDFAIL 111 / REFUSED 7,136**.
