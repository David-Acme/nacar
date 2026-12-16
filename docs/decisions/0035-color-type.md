# 0035. The `color` type

Status: Proposed, 2026-12-16. The auditor decides at merge.

## Context

Proposal §8 gives `Rect` a `color` property, with values such as `#F5F5F7`
(`color: root.checked ? theme.color.primary : theme.color.fill`). ADR 0022 lists
the types of `.nac` and has no colour. The checker therefore rejects every
`color` property, and the element catalog has no colour to bind.

Two sources decide the literal form:

- CSS Color Module Level 4, hexadecimal notation: `#RGB`, `#RGBA`, `#RRGGBB` and
  `#RRGGBBAA`. A shorthand digit stands for the digit repeated, so `#F00A` is
  `#FF0000AA`, and an omitted alpha is fully opaque. https://www.w3.org/TR/css-color-4/
- Slint, a declarative UI language with the same shape (`.slint` files): hex
  literals `#rgb`, `#rgba`, `#rrggbb` and `#rrggbbaa`, case-insensitive, and any
  other digit count is an error. https://docs.slint.dev/latest/docs/slint/reference/language/expressions/

The proposal names no colour space or alpha model. Its `theme.color` tokens are
values of this type, so the storage must be exact for an 8-bit sRGB source.

## Decision

- The type is `color`. A literal is `#` followed by one of the four CSS forms.
  Letters are case-insensitive. The lexer takes `#` and the run of ASCII letters,
  digits and `_` after it as one colour token. The checker classifies the token.
- Any other form is a checker diagnostic with a stable code:
  `check.color-not-hex` when a character after `#` is not a hexadecimal digit,
  and `check.color-digit-count` when the digit count is not 3, 4, 6 or 8. The
  non-hex test runs first.
- The value is stored as straight, non-premultiplied 8-bit sRGB RGBA, with red in
  the top byte and alpha in the bottom byte, as one 32-bit number. The number is
  `Constant::number` in the bytecode and the slot value at run time.
- Operators: equality (`==`) and inequality (`!=`) only, between two colours.
  Every other operator on a colour is `check.type-mismatch`, as for a boolean in
  an arithmetic operator.
- The bytecode value type is `color`, tag 5. A colour constant must fit in 32
  bits (`vm.bad-constant` otherwise). The interpreter compares colours as numbers.
- The catalog gives `Rect.color` the default `#00000000` and `Text.color` the
  default `#000000FF`, both in the 32-bit form above.

## Consequences

- A colour literal is one token, so the lossless tree and the formatter keep the
  text as written.
- Two colours compare exactly, with no tolerance and no colour space conversion.
- A colour is never a length, so `color` cannot be mixed with a unit.
- The emitter and the verifier both reject a colour that does not fit the 32-bit
  form, so a hand-built blob cannot carry a wider value.

## Open

- Named colours (`red`), functions (`rgb()`, `hsl()`) and conversions between
  colour spaces. None is needed for the literal forms above.
- Premultiplied alpha and any colour space other than sRGB. The proposal does not
  decide them.
- Ordering and arithmetic on colours (interpolation for `animate color`). The
  proposal's example uses `animate color with theme.motion.fast`, which needs a
  decision on the interpolation space before it is built.
- Aliasing two source properties that have different catalog defaults (for
  example `Rect.color <=> Text.color`) is refused with `emit.conflicting-defaults`.
  The owner decides which default wins.

## Sources

- CSS Color Module Level 4, hexadecimal notation: https://www.w3.org/TR/css-color-4/
- Slint language reference, expressions (colour literals): https://docs.slint.dev/latest/docs/slint/reference/language/expressions/
- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §8 (`Rect` with `color`, `animate color`).
- ADR [0022](0022-nac-syntax-and-types.md), decision 3 (the types of `.nac`).
