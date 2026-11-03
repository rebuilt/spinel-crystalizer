# 2026-11-03 — `Dir#entries` / `Dir#children` rewind first (1 DIFF→PASS)

## Item

`test_dir_handle_objects` differed on exactly one line:

```ruby
d2 = Dir.new(dir)
d2.each_child { |n| cs << n }
p cs.sort          # ["x", "y"]        — agreed
p d2.entries.sort  # CRuby [".", "..", "x", "y"], emitted []
```

## Measured first (CRuby vs Crystal, same script)

```
CRuby:                                   Crystal:
d.read; d.entries  -> [".", "..", "x", "y"]   d.read; d.entries -> [".", "x", "y"]
                                             (the read entry is NOT re-listed)
d2.each { }; d2.children -> ["x", "y"]        d2.each { }; d2.children -> []
```

So Ruby's `Dir#entries` and `Dir#children` REWIND the handle before reading (the
listing is complete even at EOF, and the position is at EOF afterwards), while
Crystal's read from the CURRENT position and answer nothing after an `each`.
Ruby's `Dir#each`/`#read` keep the current position — untouched.

## Landed

An arm for `entries`/`children` on a `TY_DIR` receiver that evaluates the
handle once into a temp and rewinds before reading:

```crystal
(begin; __spdirN = <recv>
__spdirN.rewind
__spdirN.entries
end)
```

Measured: the program is byte-identical to CRuby. Manifest delta is exactly that
one program, which goes **DIFF→PASS** (its inventory row is owed to the next
adoption). The Dir-glob sibling keeps its DIFF (its emission is unchanged).

## Residual

`Dir#each`/`#each_child` after a partial read keep Ruby's current-position
semantics and are unchanged; only the two rewinding enumerators are claimed.
