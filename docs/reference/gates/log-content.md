# Log content gate

`nacar-gate log-content <root>` enforces the logging rule in RULES.md: messages at
`info` and above carry no user content. Sources are in
`tools/gates/log-content-gate.{hxx,cc}`. The gate runs over the whole repository
in ctest (`gate-log-content-tree`), and its unit tests are in
`tests/unit/tools-log-content-gate-test.cc`.

## What it reports

A call to `nacar::log::info`, `warn` or `error` fails when one of its arguments
streams an identifier named like user content. `trace` and `debug` are not
checked: content that an operator needs to debug goes there, and the level
decides whether it is written.

A call is recognised in each form that reaches the log namespace:

- `nacar::log::info(...)`, or `log::info(...)` after `using namespace nacar;`.
- A using-declaration, `using nacar::log::info;` (a leading `::` is allowed).
- A namespace alias, `namespace L = nacar::log;`, and an alias of that alias.
- `using namespace nacar::log;` or `using namespace L;`, which makes the bare
  names `info`, `warn` and `error` log calls in that file.
- A bare call in a file that opens `namespace nacar::log`.

A member call such as `logger.info(...)`, a call to `info` in another namespace,
a declaration or a definition of `info` are not log calls.

The whole argument list counts, up to the closing parenthesis: calls that span
lines, nested calls, and the format argument. The format string literal itself
is never checked, so `"text {}"` passes. String, character, raw and prefixed
literals are skipped as text, so a parenthesis, a quote or `//` inside a literal
does not change the scan.

## Which identifiers are content

An identifier counts when its whole name is one of the names below. A name
that only contains one, such as `context`, `textual` or `tokens_count`, does not.

| Form | Content? |
|---|---|
| `text`, `user.text`, `ticket->email` (last member of a chain) | yes |
| `text[0]`, `format(text)`, `size(text) + 1` | yes |
| `text.substr(0, 4)` | yes, a substring is content |
| `text()` (a call) | no |
| `text.size()`, `text.empty()`, `text->size()` (member access) | no |

The member rule follows the earlier backend gate this one was adapted from: a
size or an emptiness is not content.
A member other than `substr` passes, so `text.data()` or `text.c_str()` also
pass. That is a known limit; see below.

## Names

The list starts from the content names of the earlier backend gate and keeps the
ones that have a meaning in a UI framework, then adds what a UI application's
user data is called.

| Name | Why it is user content in nacar |
|---|---|
| `text` | Text a user types or reads in a text field. |
| `userText` | Text the user typed. |
| `content` | Generic name for user content. |
| `arguments` | Arguments of an action or event, which carry the values the user entered. |
| `answer` | A user's answer to a form question or a quiz. |
| `input` | The value the user entered into an input control. |
| `query` | A search or filter string the user typed. |
| `body` | The body of a message, note or request the user wrote. |
| `value` | The value of a text field. Generic, so a number named `value` also matches; rename it if it is not user input. |
| `password` | A password the user enters. |
| `secret` | A secret the user enters, such as a PIN or a passphrase. |
| `token` | A session or authentication token, which acts for the user. |
| `email` | An e-mail address the user enters. |
| `phone` | A phone number the user enters. |
| `address` | A postal address the user enters. The name also matches network or memory addresses; rename those. |
| `clipboard` | Content the user copied or pasted. |

Removed from the earlier gate's list, because nacar has no such data:

| Name | Why it was removed |
|---|---|
| `utterance`, `transcript`, `said`, `spoken`, `sentence` | Speech input and its transcripts. nacar has no speech path, and `text` covers typed sentences. |
| `turnText` | One turn of a conversation with a model. |
| `output`, `prompt` | A model's raw output and prompts. A dialog prompt in nacar is app text, not user data. |

## Limits

- It checks names, not data flow. Content stored under another name, such as
  `message`, `name` or `label`, passes. Those stay review items.
- Only the last member of a member chain is looked at, and only `substr` counts
  as content among the members. `text.data()` passes.
- Namespace aliases and using-declarations apply only to the file that declares
  them. A header that declares `namespace L = nacar::log;` and a source file that
  calls `L::info(...)` are not linked, so the call passes. Qualifiers named `log`
  are always checked, whatever file they are in.
- A log function reached through a function pointer or `std::invoke` is not
  tracked. Macros are not expanded.
- A file the scanner cannot read (for example an unterminated literal) is left to
  the banned gate, as in the other gates.
- There is no suppression comment, because the house rule forbids comments in
  code. A legitimate case renames the variable.

## Fixing a report

The report names the call and the content: `src/a.cc:5: log::info streams user
content named userText; content is logged at debug or dropped`. Either log the
value at `debug`, or rename the variable if its name is not user content.
