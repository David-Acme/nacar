# Syntax: lexer, parser, line index and lossless tree

This is the first stage of the `.nac` compiler, layer 7 in the deps gate. The module is `nacar::compiler-syntax`, with sources in `src/compiler/syntax/`. Its headers are private: tests include them as `"compiler/syntax/..."`. It depends only on `nacar::base-error` and `nacar::base-text`. The next stage, the checker, is described in [Check](check.md).

The grammar it follows is the subset of [spike S3, section 5](../../spikes/s3-lang.md), extended with the keywords of proposal section 8. ADR 0022 is a draft on the unmerged `adr-design` branch and is context, not law. The lexer does not check that tokens form a valid component. The parser does, and it reports errors without stopping (see Parser).

## Lexing

`lex(source)` takes UTF-8 bytes and returns `Result<LexOutput>`.

- `LexOutput.lexemes` covers the source with no gap and no overlap. Each lexeme has a kind, a byte `begin`, a byte `length` and, for a number with unit, a `unitLength`. The last lexeme is always `eof`, with length zero.
- `LexOutput.diagnostics` lists problems. Each one has a stable `ErrorDefinition` code, a byte `begin` and a `length`.
- Bad input never stops the lexer. Malformed text becomes an `error` lexeme with a diagnostic inside its span, and lexing continues after it. The only failure is a source above the size limit.

### Token kinds

| Group | Kinds | Text |
|---|---|---|
| Identifier | `identifier` | ASCII letters, digits and `_`, not starting with a digit |
| Keyword | `keywordImport`, `keywordExport`, `keywordComponent`, `keywordState`, `keywordProperty`, `keywordIn`, `keywordOut`, `keywordInout`, `keywordPrivate`, `keywordCallback`, `keywordAction`, `keywordModel`, `keywordBy`, `keywordWhen`, `keywordFor`, `keywordAnimate`, `keywordWith`, `keywordIf`, `keywordEnter`, `keywordExit`, `keywordSlot`, `keywordPreview`, `keywordTest`, `keywordTrue`, `keywordFalse` | Exact, case-sensitive match. Any longer identifier is an identifier. |
| Number | `integer`, `decimal`, `numberWithUnit` | `digits`, `digits.digits`, or either followed directly by a unit |
| String | `string` | Double-quoted, see below |
| Colour | `colorLiteral` | `#` followed by identifier characters (letters, digits and `_`). The checker reads the digits; see [check.md](check.md). |
| Operator | `plus` `+`, `minus` `-`, `star` `*`, `slash` `/`, `less` `<`, `lessEqual` `<=`, `lessEqualGreater` `<=>`, `greater` `>`, `greaterEqual` `>=`, `equal` `=`, `equalEqual` `==`, `bangEqual` `!=`, `ampAmp` `&&`, `pipePipe` `\|\|`, `bang` `!`, `question` `?` | Longest match wins |
| Punctuation | `colon` `:`, `dot` `.`, `comma` `,`, `leftParen` `(`, `rightParen` `)`, `leftBrace` `{`, `rightBrace` `}` | One character |
| Trivia | `whitespace`, `newline`, `lineComment`, `blockComment`, `byteOrderMark` | Kept in the tree, never seen by a parser |
| Other | `error`, `eof` | See diagnostics |

Keywords are the section 8 list (`import export component property in out inout private callback when animate with if for enter exit slot preview test true false`) plus `state action model by` from the spike grammar. `root`, `id` and theme names are identifiers.

### Numbers

- A decimal point needs a digit on each side. `1.` is the integer `1` then a dot, and `.5` is a dot then the integer `5`.
- A number directly followed by a letter or underscore takes the whole identifier-shaped suffix as its unit. `12px` has length 4 and `unitLength` 2. `1.5e3` has unit `e3`.
- Units are not validated. The unit set is open (ADR 0022, Open).
- Number and unit are contiguous. `12.px` is the integer `12`, a dot and the identifier `px`.

### Strings

A string starts with `"` and ends at the next `"`. Its escapes are `\"` and `\\`, and nothing else.

- Any other backslash sequence is an invalid escape. The diagnostic points at the backslash, is reported once per string, and the string becomes an `error` lexeme. Scanning continues to the closing quote.
- A string cannot span a line. A line break before the closing quote ends it as unterminated, and the `error` lexeme stops before the break.
- A string must hold valid UTF-8. Invalid bytes make it an `error` lexeme.

### Operators

Operators are matched longest first, so `<=>=` is `<=>` then `=`, `<==` is `<=` then `=`, and `<<` is two `less`. A lone `&` or `|` is not a token, so it is an unexpected character.

### Trivia and line breaks

- Whitespace is a run of spaces and tabs.
- A newline is LF or CRLF. CRLF is one `newline` lexeme of length 2.
- A lone CR is not a line break and not whitespace. It is an unexpected character.
- A line comment starts with `//` and runs up to, not including, the next line break.
- A block comment starts with `/*` and ends at the first `*/`. Block comments do not nest: `/* a /* b */` is one comment and `*/` after it is `star` then `slash`. A block comment cannot close its own opener, so `/*/` is unterminated.
- Comments with invalid UTF-8 keep their kind and get one diagnostic.
- An unterminated block comment runs to the end of the source. It keeps its kind and gets a diagnostic.
- A byte-order mark (`EF BB BF`) at offset 0 is one `byteOrderMark` lexeme of length 3, with no diagnostic. The tree keeps it as trivia of the first token. Anywhere else, including a second mark at offset 0, it is an unexpected character.

Non-nesting was chosen because it needs no depth limit: a nested comment could be built to any depth.

### Limits

| Limit | Value | Behavior past the limit | Error code |
|---|---|---|---|
| Source size | `MAX_SOURCE_BYTES`, 4 MiB | `lex` returns an error; nothing is lexed | `syntax.source-too-large` |
| Token length | `MAX_TOKEN_BYTES`, 64 KiB | The token's bytes are still consumed. A token becomes an `error` lexeme. Trivia keeps its kind. The diagnostic covers the whole span. | `syntax.token-too-long` |

Comment nesting has no limit because comments do not nest.

### Diagnostics

| Code | Meaning | Where |
|---|---|---|
| `syntax.unexpected-character` | A character the grammar does not use, such as `@`, `[`, a lone CR or a valid non-ASCII character outside a string or comment | `error` lexeme |
| `syntax.invalid-utf8` | An invalid UTF-8 byte | `error` lexeme outside strings; a diagnostic in trivia and inside strings |
| `syntax.invalid-escape` | A backslash escape other than `\"` or `\\` | string, `error` lexeme |
| `syntax.unterminated-string` | No closing quote before the line break or end | `error` lexeme |
| `syntax.unterminated-comment` | No `*/` before the end | diagnostic only, trivia keeps its kind |
| `syntax.token-too-long` | A token or trivia run above the token limit | see Limits |
| `syntax.source-too-large` | Source above the size limit | `lex` and `parse` error |
| `syntax.expected-name` | A name is missing, or a keyword is used as one | parser |
| `syntax.expected-token` | A required token such as `:`, `=`, `)` or `{` is missing | parser |
| `syntax.expected-expression` | An expression is missing or cannot start | parser |
| `syntax.unclosed-block` | A body reaches end of file, `import` or a declaration before `}` | parser |
| `syntax.unexpected-token` | A token that cannot start a member or a declaration | parser |
| `syntax.nesting-too-deep` | Nesting above `MAX_NESTING_DEPTH` | parser |

Every `error` lexeme has at least one diagnostic whose `begin` lies inside its span.

## Positions and line index

Every position is a byte offset from the start of the source, as `std::uint32_t`. The lexer refuses sources above `MAX_SOURCE_BYTES`, so every offset it returns fits; `LineIndex` expects a source within the same bound.

`LineIndex` maps an offset to a line and a column. Both are 1-based.

- A line starts at byte 0 and after each LF. CRLF counts as one line break, and a lone CR does not count.
- The column counts code points from the line start. A multi-byte sequence that contains the offset counts once. Each invalid byte counts once.
- An offset equal to the source size is valid. It is on the last line, or on a new empty line if the source ends with LF.
- An offset past the source size is `syntax.offset-out-of-range`.
- A leading byte-order mark is one code point, so it occupies column 1. The first token of a file that starts with one is at column 2 of line 1. This is a judgment call: the mark is trivia, but the column count is over the text as written.
- A lookup costs time proportional to the length of its line up to the offset. Mapping every token of a long single-line file is therefore quadratic; map only the positions you report.

## Lossless tree

The tree follows the technique of rust-analyzer's syntax guide ([Syntax in rust-analyzer](https://raw.githubusercontent.com/rust-lang/rust-analyzer/master/docs/book/src/contributing/syntax.md), 2020 snapshot). Green nodes store the data and are immutable. Red cursors add a parent and an absolute offset when they are walked.

- Green tokens hold kind, text, unit length and the trivia before them. Trivia is attached to the token that follows it, not kept in separate tree nodes. The guide describes a different choice, which attaches trivia in a tree sink. Here the flat token list must reproduce the source without a parser, so the token carries its trivia.
- Green nodes hold kind, children and the cached text length of the subtree.
- Both are interned by content in a `GreenStore`. Identical subtrees share one green node, and the red layer gives each copy its own offset.
- A red `SyntaxNode` or `SyntaxToken` holds its parent. The root keeps the store alive, so cursors can outlive the tree object.
- `SyntaxNode::text()` concatenates every token's trivia and text. For a tree built from the lexer, that is the source byte for byte.

### Builder

`TreeBuilder` is the surface the parser calls:

- `startNode(kind)` opens a node.
- `token(TokenParams{kind, text, leadingTrivia, unitLength})` adds a token to the open node.
- `finishNode()` closes the open node.
- `checkpoint()` returns the number of children the open node has, or 0 with no open node. A parser takes one before it parses an operand.
- `startNodeAt(position, kind)` opens a node and moves the open node's children from `position` onward into it. The parser uses this to make left-associative binary chains: `a - b - c` wraps `a - b` before the second `-`. A position past the children, or no open node, fails at `finish`.
- `finish()` returns `Result<SyntaxTree>`. It fails with `syntax.unbalanced-builder` if a node is open, a token sits outside any node, a node was closed without opening, or there is not exactly one root.

`buildTokenList(source, lexemes)` builds a flat token-list root from lexer output. It fails with `syntax.offset-out-of-range` if a lexeme points outside the source, and with `syntax.lexeme-mismatch` if the tree text does not equal the source.

`NodeKind::tokenList` is the flat root of `buildTokenList`. The parser builds the kinds listed under Parser.

## Parser

`parse(source)` lexes the source and parses the lexemes by recursive descent. It returns `Result<ParseOutput>`: a `SyntaxTree` whose root is a `file` node, and a list of diagnostics. It fails only when the source is above `MAX_SOURCE_BYTES`, as `lex` does. Syntax errors never fail it.

- The root's text is the source byte for byte for every input. Bytes a recovery step skips stay in an `error` node.
- Each diagnostic has a stable code, a byte `begin` and `length`, and a `LineColumn` from `LineIndex`. The list is sorted by `begin`.
- Lexer and parser diagnostics share one list. At most `MAX_PARSE_DIAGNOSTICS` (100) are returned.

### Grammar

The grammar is the one in [spike S3, section 5](../../spikes/s3-lang.md), with the changes below. The parser builds one node kind per construct:

- `file`: the root. Its children are the declarations, imports and error regions.
- `importDecl`: `import a.b { X, Y }`.
- `componentDecl`, `stateDecl`: `[export] component N { ... }` and `state N { ... }`. The members are children.
- `propertyDecl`: `[in | out | inout | private] property name: type [= expression]`. Its child is the initializer, if any.
- `idAssignment`: `id: name`. `propertyAssignment`: `name: expression`, including `onX:` bindings. `twoWayBinding`: `name <=> path`. `componentInstance`: `Name { members }`.
- `callbackDecl`, `actionDecl`: `callback` or `action`, a name and parameters. Each parameter is a `parameter` node, `name: type`.
- `modelDecl`: `model name: Type by name`. `animateMember`: `animate name with expression`. `whenBlock`: `when expression { members }`. `forBlock`: `for name in name { members }`.
- Expressions: `literal` (number, string, `true`, `false`), `nameExpr`, `memberExpr` (a dotted path), `callExpr` (a path callee, then its arguments; a trailing comma is allowed), `unaryExpr` (`!` or `-`), `binaryExpr` (one per operator), `parenExpr` and `conditionalExpr` (condition, then, else).
- `error`: a region the parser could not read. It can be empty, when a required token is missing.

Precedence, lowest first: `?:` (right associative), `||`, `&&`, `== !=`, `< <= > >=`, `+ -`, `* /`, unary `! -`, then the primaries. Binary operators at one level are left associative, so `a - b - c` is `binaryExpr(binaryExpr(a, b), c)`.

### Differences from S3 section 5

- The keywords `if enter exit slot preview test` (section 8) are reserved too. Any keyword used as a name is an error at parse time. S3 left a reserved word in a binding name to the checker, so `true: 1` is now an unexpected token at the parser, at its position.
- Units are not checked by the parser or the lexer. The unit set is open (ADR 0022, Open).
- `onX:` is a plain `propertyAssignment`. S3 has no `on` construct either.
- `id: name` has its own node kind, `idAssignment`.
- Section 5 does not define error recovery. The rules below are new.

### Recovery

Each error reports one diagnostic at the token where the problem is seen, and the parser keeps going.

- A missing required token (`:`, `=`, `)`, `{`, a name) reports `syntax.expected-token` or `syntax.expected-name` and inserts an empty `error` node. No token is consumed.
- A member that cannot start a member becomes an `error` node. It covers the tokens up to the next member boundary: `}`, end of file, a declaration or member keyword, or a name at the start of a line followed by `:`, `<=>` or `{`.
- An expression that cannot start reports `syntax.expected-expression`. Its `error` node covers the tokens up to the next expression boundary: a member boundary, `)`, `,` or `{`.
- A body that reaches end of file, `import`, or a declaration keyword before `}` reports `syntax.unclosed-block` at that token, and the body ends there.
- No parser diagnostic is reported on a token that the lexer already flagged as an `error` lexeme, and none is repeated at the token where the last parser diagnostic was reported.

### Nesting limit

`MAX_NESTING_DEPTH` is 96. Each body (component, state, `when`, `for`, component instance), each expression, each unary operator and each binary operator takes one level while it is parsed. A binary chain of n operators takes n levels, so a long chain is refused after about 96 operators.

Past the limit the parser reports `syntax.nesting-too-deep` once and skips the region: a body up to its balanced `}`, or an expression up to its balanced `)` or an expression boundary. A property initializer with n parentheses reaches depth n + 2, because its body and initializer count, so 94 nested parentheses are accepted and 95 are refused. Component bodies nest to 96 levels; the 97th is refused.

The parser is recursive, and every recursive cycle passes through a function that checks this limit on entry. Recursion is why `misc-no-recursion` is off in this folder (`src/compiler/syntax/.clang-tidy`, ADR 0001).

### Parser limits

| Limit | Value | Behavior past the limit | Error code |
|---|---|---|---|
| Nesting depth | `MAX_NESTING_DEPTH`, 96 | The region is skipped; one diagnostic | `syntax.nesting-too-deep` |
| Diagnostics | `MAX_PARSE_DIAGNOSTICS`, 100 | Later diagnostics are dropped; the tree is still complete | none |

## Errors

The catalog is `nacar::syntax_errors` in `src/compiler/syntax/syntax-errors.hxx`. Codes are `syntax.<kebab-name>` and never change once published.

| Code | Returned by |
|---|---|
| `syntax.source-too-large` | `lex`, `parse` |
| `syntax.offset-out-of-range` | `LineIndex::lineColumnOf`, `buildTokenList` |
| `syntax.unbalanced-builder` | `TreeBuilder::finish` |
| `syntax.lexeme-mismatch` | `buildTokenList` |
| Token and character codes | Diagnostics only |

## Not decided

- Non-ASCII identifiers are not allowed. The spike grammar (section 5, `letter`) allows ASCII letters only, and ADR 0022 does not mention non-ASCII names. Nothing in the proposal decides it, so the owner decides whether to extend this.
- The unit set and the literal `0` as the one unitless exception (ADR 0022, Open).
- Escapes beyond `\"` and `\\`, such as `\n`. The spike has only those two.
- Thread safety: a `GreenStore` is not safe to share between threads while it is being built.
