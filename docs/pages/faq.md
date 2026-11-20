\page faq FAQ
\tableofcontents

\section faq-1 Why doesn't scn::scan(input, "{},{}") work like I expected it to work?

The format string given to `scn::scan` is not a pattern, or a regular expression.
Instead, not unlike `std::scanf`, the format string is evaluated left-to-right,
and each replacement field (`{}`) is scanned based on the rules given
by the type to be scanned, and the options inside the replacement field.

For example, `scn::scan<std::string, std::string>(input, "{},{}")` means:
 1. scan a `string` with default options (empty replacement field `{}`),
    which means to scan until whitespace
 2. scan a literal <code>','</code> character, and discard it
 3. scan another `string`, again with default options

Compare this with a call to `scanf`, with the same behavior
(discounting buffer overflow prevention):
`std::sscanf(input, "%%s,%%s", output1, output2)`.

To reiterate,
the way values are scanned is only influenced by the type of the value to be scanned,
and the options given in the replacement field (inside the `{}`).
The context around the replacement field in the format string is not considered.
It's a deliberate design choice that the format strings are not regular expressions,
and can't be used to formulate a regular grammar.

To scan until a <code>','</code>, one can do:
`scn::scan<std::string, std::string>(input, "{:[^,]},{}")`.
The `[^,]` in the formatting options for the first argument modifies the scanning behavior to
accept all characters except <code>','</code>. Thus, it won't read until whitespace,
but until a comma, after which the comma is consumed with the literal <code>','</code> in the format string.

\section faq-standard-mode Can the library and my code be compiled in different C++ standard modes?

Not when scanning `<chrono>` types.
Depending on the standard mode, `scn::month`, `scn::weekday`, and the other calendar types
are either the C++20 `std::chrono` types, or scnlib's own types.
These are passed to the compiled part of the library,
so the library and the code using it must be compiled in the same C++ standard mode
(`CMAKE_CXX_STANDARD`).
For example, a C++17 build of the library used from C++20 code isn't supported.

\section faq-fixed-width How do I scan fixed-width fields?

A replacement field with a width reads exactly that many characters:
`scn::scan<int, int, int>("20260131", "{:4}{:2}{:2}")` gives 2026, 1, and 31.
If a value is shorter than its field, the scan fails with
`scn::scan_error::length_too_short`.
For a field of varying length, give both a width and a precision:
`{:2.4}` reads from 2 to 4 characters.

Whitespace skipped before a value doesn't count toward the width, like in `scanf`.
Because of that, fields padded with leading spaces can't be read this way:
`{:5}` on `"   42"` fails, since the value is only two characters long.
Instead, read the field into a `std::string_view` with `{:5U}`,
which reads exactly five code points, whitespace included.
Then scan the value from the `std::string_view`:

\code{.cpp}
auto field = scn::scan<std::string_view>("   42  7", "{:5U}");
// field->value() == "   42"
auto value = scn::scan<int>(field->value(), "{}");
// value->value() == 42
\endcode

If the widths are in code units, or the input isn't necessarily valid Unicode, use `{:5c}` instead.
It reads exactly five code units, and doesn't check the encoding.

A `std::string_view` can only be read from a contiguous source.
For other sources, like `scn::scan_file` or `scn::scan_istream`, read the field into a `std::string` instead.

\section faq-regex Is it safe to use regular expressions with untrusted input?

Not with the `std::regex` or Boost.Regex backends, which are backtracking engines:
a crafted pattern and input can take exponential time.
If either the pattern or the input is untrusted, use the `re2` backend
(`SCN_REGEX_BACKEND=re2`), which guarantees linear-time matching.

\section faq-untrusted-memory How much memory does a scan of untrusted input take?

A scan from stdin, a `scn::scan_file`, or a `scn::scan_istream` keeps every character it reads
until it ends, so that a failed scan can give them all back to the source.
Whitespace skipped before a field counts too:
`scn::input<int>("{}")` on a pipe that sends nothing but spaces keeps all of them in memory,
until a character that isn't whitespace or the end of the input arrives.
A string field without a precision is also unbounded, e.g., `{}` holds a whole word.

To bound the memory with input from an untrusted peer,
read a limited amount with a character set and a precision, and scan the values from that.
A character set doesn't skip whitespace, so nothing is read before the field:

\code{.cpp}
auto line = scn::input<std::string>("{:.4096[^\n]}");
// Then scan the values from line->value().
// The newline is still in stdin: read it with scn::input<char>("{}") before the next line.
// If that gives another character, the line was longer than the limit.
\endcode

\section faq-input-retry Why does my scn::input retry loop never end?

A failed `scn::input` doesn't consume any input, so the next call reads the same input again.
For example, `while (!scn::input<int>("{}")) {}` loops forever on `abc`.
Discard the rest of the line before retrying, e.g., with
`scn::input<std::string>(" {:[^\n]}")`.
The leading space skips the newline left over from an earlier line:
a character set doesn't skip whitespace, so `"{:[^\n]}"` would fail on it.

Also, like with `scanf("%%d\n")`, whitespace at the end of a format string (like in `"{}\n"`)
makes the scan read until a non-whitespace character or the end of the input.
When reading from a terminal, the scan waits for more input.
See \ref g-read-extent for how far a scan reads in general.

\section faq-input-nested Can I call scn::input inside a custom scanner?

No.
`scn::input`, `scn::prompt`, and the other functions that scan from stdin
share a single buffer while they run.
Calling one of them from a scanner used by another one fails
with `scn::scan_error::invalid_source_state`,
and doesn't affect the scan that is already running.
Read all the values you need in a single call instead.

The same goes for any other `FILE` or stream:
a scan from a `FILE*`, a `scn::scan_file`, a `scn::scan_istream`, or a string stream fails
with `scn::scan_error::invalid_source_state` if it's made inside a scan from the same `FILE`
or stream buffer on the same thread
(except with `SCN_USE_EXCEPTIONS=OFF`, see \ref configuration).
To read more values from the source inside a custom scanner, scan from `ctx.range()`.
A nested scan from `std::cin` inside a scan from `stdin`, or the other way around, isn't detected,
even though both can read from the same `FILE`, and can duplicate or lose input.

\section faq-ranges Can I scan containers, tuples, and pairs with scn/ranges.h?

`<scn/ranges.h>` is experimental, and its behavior may change.
It lets `scn::scan` read sequences (like `std::vector<int>`), sets, maps, pairs, and tuples
in the `[1, 2, 3]` and `(1, 2)` notation of `std::format`.
It has the following limitations:
 - String and character elements are quoted and escaped, like `std::format` writes them:
   a `std::vector<std::string>` is read from `["a", "b, c"]`, and a `std::map<char, int>` from `{'a': 1}`.
   Unquoted input, like `[a, b]`, is an error.
 - Format specifiers for the elements of a sequence or a set come after a second colon, like in `std::format`:
   `{::x}` reads a `std::vector<int>` from `[a, ff]`.
   With any element specifiers, even empty ones (`{::}`), string and character elements are read unquoted.
   With `{::s}`, a string ends at whitespace, so each separator needs a space before it (`[a , b ]`).
   With `{::c}`, a character element would read the space after a separator, so there can't be one (`[a,b]`).
 - Maps, pairs, and tuples take no format specifiers, and always read string and character elements quoted.
 - Other elements that read past the separator or the closing bracket don't work.
 - The range format specifiers of `std::format`, which come before the second colon
   (like `n`, `s`, or a width), are not supported, and are an error.
 - A range type with its own `scn::scanner` partial specialization
   (like `template <typename T> struct scn::scanner<my_range<T>, char>`)
   becomes ambiguous when `<scn/ranges.h>` is included.
   To resolve the ambiguity, specialize `scn::range_format_kind` for it,
   inheriting from `std::integral_constant<scn::range_format, scn::range_format::disabled>`.
