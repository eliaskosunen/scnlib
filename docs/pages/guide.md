\page guide Guide
\tableofcontents

\section g-basic Basic usage

`scn::scan` can be used to scan various values from a source.
That source is commonly a range, but other sources are supported, too.

First, we'll talk about ranges.
A range is an object that has a beginning and an end,
the notion of which has been codified in the C++20 standard.
Examples of ranges are string literals, `std::string`, and `std::vector<char>`.
Objects of these types, and more, can be passed to `scn::scan`.
To learn more about the requirements on these ranges, see the API documentation on source ranges.

After the source range, `scn::scan` is passed a format string.
This is similar in nature to `std::scanf`, and has virtually the same syntax as `std::format` and {fmt}.
In the format string, arguments are marked with curly braces `{}`.
Each `{}` means that a single value is to be scanned from the source range.
Because scnlib uses templates, type information is not required in the format string,
like it is with `std::scanf` (e.g., `%%d`).

The types of the values to scan are given as template parameters to `scn::scan`.
`scn::scan` returns an object, which contains the read value.
If only a single value is read, it can be accessed through the member function `value()`,
otherwise all the read values can be accessed through a `std::tuple` with `values()`.

\code{.cpp}
// Scanning an int
auto result = scn::scan<int>("123", "{}");
if (!result) {
    // handle the error, see below
    return;
}
auto i = result->value();
// i == 123

// Scanning a double
auto result = scn::scan<double>("3.14", "{}");
auto& [d] = result->values();
// d == 3.14

// Scanning multiple values
auto result = scn::scan<int, int>("0 1 2", "{} {}");
auto& [a, b] = result->values();
// a == 0
// b == 1
// Note that " 2" was not scanned,
// because only two integers were requested

// Scanning a string means scanning a "word",
//   that is, until the next whitespace character
// this is the same behavior as with iostreams
auto result = scn::scan<std::string>("hello world", "{}");
// result->value() == "hello"
\endcode

Compare the above example to the same implemented with `std::istringstream`:

\code{.cpp}
int i;
std::istringstream{"123"} >> i;

double d;
std::istringstream{"3.14"} >> d;

int a, b;
std::istringstream{"0 1 2"} >> a >> b;

std::string str;
std::istringstream{"hello world"} >> str;
\endcode

Or with `std::sscanf`:

\code{.cpp}
int i;
std::sscanf("123", "%d", &i);

double d;
std::sscanf("3.14", "%lf", &d);

int a, b;
std::sscanf("0 1 2", "%d %d", &a, &b);

// Not really possible with scanf
// (it can't read an arbitrary-length string,
//  as it doesn't allocate)
char buf[16] = {0};
std::sscanf("hello world", "%15s", buf);
// buf == "hello"
\endcode

\section g-errors Error handling and return values

scnlib does not use exceptions.
The library compiles with `-fno-exceptions -fno-rtti` and is perfectly usable without them.

Instead, it uses return values to signal errors:
`scn::scan` returns an `scn::scan_expected`,
which is a type derived from `scn::expected<T, scn::scan_error>`,
where `T` is a specialization of `scn::scan_result`,
which is a type containing the result of a successful scanning operation.
If there was an error,
the `scn::scan_expected::error()` member function can be used
to gather more details about the error.

The actual read values are accessed with either
`scn::scan_expected::operator->()` or the member function `scn::scan_expected::value()`
of the returned `scn::scan_expected`.
This ensures that if an error occurred,
the values are not accidentally accessed.
`scn::scan_expected::value()` is checked:
if the result contains an error, it throws `scn::bad_expected_access`
(or aborts, if exceptions are disabled).
`operator*` and `operator->` are not checked,
so check the result before using them.
The examples in this guide omit the check for brevity, unless noted otherwise.

\code{.cpp}
// "foo" is not an integer
auto result = scn::scan<int>("foo", "{}");
// fails, result->value() would be UB, and result.value() would throw or abort
if (!result) {
    std::cout << result.error().msg() << '\n';
}
\endcode

Unlike with `std::scanf`, partial successes are not supported.
Either the entire scanning operation succeeds, or a failure is returned.

\code{.cpp}
// "foo" is still not an integer
auto result = scn::scan<int, int>("123 foo", "{} {}");
// fails, result == false
\endcode

Oftentimes, the entire source range is not scanned, and the remainder of the range may be useful later.
The unparsed input can be accessed with `scn::scan_result::range()`, which returns a `scn::ranges::subrange`.
An iterator pointing to the first unparsed element can be retrieved with `scn::scan_result::begin()`.

\code{.cpp}
auto result = scn::scan<int>("123 456"sv, "{}");
// result == true
// result->value() == 123
// result->range() == " 456"

auto other_result = scn::scan<int>(result->range(), "{}");
// other_result == true
// other_result->value() == 456
// other_result->range() == ""
\endcode

The return type of `scn::scan_result::range()` is a view into the range `scn::scan` was given.
Its type may not be the same as the source range, but for forward ranges, its iterator and sentinel types are the same.
If the range given to `scn::scan` does not model `scn::ranges::borrowed_range`
(essentially, the returned range would dangle), the returned range is of type `scn::ranges::dangling`.

Because the range type returned by `scn::scan` for a forward range is always a `scn::ranges::subrange` over its input,
it's easy to use `scn::scan` in loops, as long as the input type is a `scn::ranges::subrange` to begin with.
If it's not, consider making it one with `scn::ranges::subrange{your-input-range}`.

\code{.cpp}
auto input = scn::ranges::subrange{...};
while (auto result = scn::scan<...>(input, ...)) {
    // use result
    input = result->range();
}
\endcode

\section g-files Files and standard streams

To read from `stdin`, use `scn::input` or `scn::prompt`.
They work similarly to `scn::scan`, except they do not take a source range as a parameter: `stdin` is implied.

\code{.cpp}
if (auto result = scn::input<int>("{}")) {
    // ...
}
\endcode

`scn::input` reads from the C standard input handle (`stdin`) with a `scn::scan_file` (see below),
so it works the same whether iostreams are enabled or not.
Concurrent calls to it are serialized with a mutex.
If a scan fails after reading characters that it can't put back into `stdin`,
the `scn::scan_file` keeps them, and the next `scn::input` reads them first.
After a failed `scn::input`, call `scn::stdin_file()->sync()`
before reading `stdin` with something else (e.g., `std::getchar` or `std::cin`).
`sync()` returns `false` if some characters still can't be put back.
This is common on Windows, where `ungetc` takes back only one character.
The remaining characters can then be taken out of the `scn::scan_file` with `release_unsynced()`.

Because `scn::input` reads the `FILE` and not `std::cin`,
it can't read what `std::cin` has already buffered after `std::ios::sync_with_stdio(false)`.
Unlike `std::cin`, it also doesn't flush `std::cout` before reading:
use `scn::prompt`, or flush `std::cout` yourself.

`scn::stdin_file()` returns a `scn::locked_stdin_file`, which holds a lock on that mutex.
Dereferencing it gives the `scn::scan_file` used by `scn::input`.
While the `scn::locked_stdin_file` is alive, `scn::input` on other threads waits.
Passing it to `scn::scan` as a source is equivalent to calling `scn::input`.

`scn::prompt` is similar to `scn::input`,
but it also prints the prompt given to it as an argument to `stdout`
(flushing `std::cout` first, if iostreams are enabled).

In addition to `scn::input` and `scn::prompt`,
`scn::scan` can also be directly used with files.
This can be done by passing a `scn::scan_file` as the source argument.
A `scn::scan_file` is conceptually a non-owning reference to a file,
and it wraps a C `FILE*`, in addition to a buffer,
which will be used if synchronization with the underlying `FILE*` fails
(a C `FILE` is only guaranteed to have a putback buffer a single character long).
On POSIX systems, if the file is a regular file or a block device,
characters that can't be put back are restored by seeking back in the file instead.
If the synchronization succeeds, the same `FILE` contained in the `scn::scan_file`
can be used elsewhere transparently.

If `<scn/istream.h>` is included, `scn::scan` can also be used with `std::istream`s,
wrapped in a `scn::scan_istream` (`scn::wscan_istream`, for wide streams).
A `scn::scan_istream` works like a `scn::scan_file`: it keeps the characters that a scan read
from the stream but couldn't put back, and the next scan reads them first.
A scan from a `scn::scan_istream` made from a `std::fstream` (or `std::wfstream`) opened for writing only
fails with `scn::scan_error::invalid_source_state`, except with MSVC, or with libc++ on Windows.
Other streams that can't be read from, like a `std::istream` over the stream buffer of a `std::ofstream`,
look the same as an empty stream, and a scan from them fails with `scn::scan_error::end_of_input`.
The string streams (`std::istringstream`, `std::stringstream`, and the span streams,
if available) never fail to put characters back, so they can be scanned from without wrapping them.
Other `std::istream`s, like `std::cin` or `std::ifstream`, can't be passed to `scn::scan` directly.
See \ref scannable for details.
Plain C `FILE`s can also be used, but the support for them is deprecated,
for the aforementioned reasons about the possibility for a synchronization failure.

When used with files, `scn::scan` doesn't return a range, but the file it was passed,
which can be accessed with `->source()`.
For a string stream, it's the stream itself.
To prevent confusion, there's no member `->range()` when using files.
The result of `scn::input` and `scn::prompt` has no `->range()`,
and its `->source()` returns a new `scn::locked_stdin_file`, which takes the lock.

\code{.cpp}
auto file = scn::scan_file{stdin};
auto result = scn::scan<int>(file, "{}");
// result->source() is file
// result->range() doesn't exist
\endcode

\section g-read-extent How far a scan reads

A scan reads only as much of its source as `std::scanf` would.
For each field, that is the code units the field consumes,
any code units after them that could still make the match longer,
and the code point that ends the match.

On an interactive source, like a terminal, a pipe, or a socket,
reading a character that hasn't arrived yet waits for it.
For example, `scn::input<int>("{}")` returns as soon as the user has typed `123` and Enter:
it needs the newline to find the end of the number, and doesn't wait for anything after it.

\code{.cpp}
// Waits only for "123\n" from stdin
auto result = scn::input<int>("{}");
// The newline is put back, and the next read from stdin gets it first
\endcode

`scn::input`, `scn::scan_file`, and `scn::scan_istream` may take up to what the `FILE`
or the stream buffer has already received, without waiting for more.
When the scan ends, the characters it didn't consume go back to the source,
or are kept for the next scan if they can't be put back (see \ref g-files).
Until then, the scan keeps every character it has read in memory (see \ref faq-untrusted-memory).

An input-only range, like `std::ranges::istream_view` or `scn::ranges::istreambuf_view`,
models `std::ranges::input_range`, but not `std::ranges::forward_range`:
in practice, its elements can be read only once.
It is read one element at a time, only as far as the scan needs.
A successful scan from an input-only range calls `begin()` on it once,
because the returned range needs an iterator.
For `std::ranges::istream_view` and `scn::ranges::istreambuf_view`, `begin()` reads an element,
so a scan with an empty format string reads one.
The range returned by `scn::scan_result::range()` may still have to step past
the last element the scan consumed.
It does that on its first `begin()`, so a later scan from it, or another read from the range,
reads only what that scan or read needs.

Forward ranges are read one element at a time too.
A scan calls `begin()` on a forward range before it parses the format string.
The exception is a range that is sized, bidirectional, and iterable when `const`, but not contiguous
(like `std::deque`, or a `transform_view` over a `std::vector`).
Such a range is read in chunks of up to 16 elements, to cut down on the overhead per element.
Reading ahead doesn't consume those elements, since the returned range
begins right after the last scanned element.
It also can't wait for input, because the elements of a sized range already exist.

Some parts of a format string read further:

 - Whitespace in the format string skips all whitespace that follows, as in `scanf`.
   Thus, it reads until the first non-whitespace character or the end of the input:
   on a terminal, `"{}\n"` waits for a line that isn't empty.
 - A regular expression field (`{:/.../}`) may read further ahead,
   depending on the regex backend, when the source isn't contiguous.
 - A scanner for a user type reads as much as its implementation does.

\section g-format Format string

Parsing of a given value can be customized with the format string.
The format string syntax is based on the one used by {fmt} and `std::format`.

In short, in the format string, `{}` represents a value to be parsed.
The type of the value is determined by the list of types given to `scn::scan`.

Any whitespace character in the format string is an instruction to skip all whitespace.
Some types may do that automatically.
This behavior is identical to `std::scanf`.

\code{.cpp}
// scanning a char doesn't automatically skip whitespace,
// int does
auto result = scn::scan<char, char, int>("x   123", "{}{}{}");
auto& [a, b, i] = result->values();
// a == 'x'
// b == ' '
// i == 123

// Whitespace in format string, skip all whitespace
auto result = scn::scan<char, char>("x        y", "{} {}");
auto& [a, b] = result->values();
// a == 'x'
// b == 'y'
\endcode

Any other character in the format string is expected to be found in the source range, and is then discarded.

\code{.cpp}
auto result = scn::scan<char>("abc", "ab{}");
// result->value() == 'c'
\endcode

Inside the curly braces `{}`, flags that govern the way the value is parsed can be specified.
The flags start with a colon `:` character.
See the API Documentation for full reference on format string flags.

\code{.cpp}
// accept only hex floats
auto result = scn::scan<double>(..., "{:a}");

// interpret the parsed number as hex
auto result = scn::scan<int>(..., "{:x}");
\endcode

To read back a string or a character that `std::format` wrote with `{:?}`, use `?`.
It reads the value in quotes, and replaces escape sequences like `\n`, `\"`, and `\u{e4}`
with the characters they stand for:

\code{.cpp}
auto result = scn::scan<std::string>(R"("a \"b\"\n")", "{:?}");
// result->value() == "a \"b\"\n"

auto ch = scn::scan<char>(R"('\t')", "{:?}");
// ch->value() == '\t'
\endcode

`?` works with `char`, `wchar_t`, `char32_t`, `std::string`, and `std::wstring`.
It doesn't work with string views, because the unescaped value isn't in the source as is.
A custom scanner that uses one of these scanners can turn on `?` by calling `set_debug_format()`
on it, like with `std::formatter`.

\section g-scan_value Scanning a single value

For simple cases, there's `scn::scan_value`.
It can be used to scan a single value from a source range, as if by using the default format string `"{}"`.

\code{.cpp}
auto result = scn::scan_value<int>("123");
// result->value() == 123
// result->range() is empty
\endcode

\section g-unicode Unicode and wide source ranges

scnlib expects all input given to it to be Unicode.
All input with the character/value type of `char` is always assumed to be UTF-8.
Encoding errors are checked for and may cause scanning to fail,
except when reading a string with `c`.
The width and precision of strings count code points, except with `c`, which counts code units.

The ordinary literal encoding must also be UTF-8, so that narrow string literals,
like format strings, are UTF-8.
With MSVC, pass `/utf-8`.
GCC, Clang, and clang-cl use UTF-8 by default.
Including scnlib with any other literal encoding is a compile-time error.
To disable the check, set the CMake option `SCN_DISABLE_LITERAL_ENCODING_CHECK`,
or define the macro of the same name to `1`.
Narrow literals are then still assumed to be UTF-8.

To read a given number of characters into a string, whitespace included, use `U`:
`{:3U}` reads exactly three code points, and `{:.3U}` from one to three.
Like `s`, it validates the encoding, and transcodes the value if the character types differ.
`c` reads code units instead, and copies them verbatim.
Use it when a field is measured in code units, or the input isn't necessarily valid Unicode.

This guide has so far only used narrow (`char`) ranges as input.
scnlib also supports wide (`wchar_t`) ranges to be used as source ranges,
including wide string literals and `std::wstring`s.
Wide strings are expected to be encoded in UTF-16 (with platform endianness), or UTF-32,
depending on the width of `wchar_t` (2-byte `wchar_t` -> UTF-16, 4-byte `wchar_t` -> UTF-32).
Scanning with a wide format string requires including `<scn/xchar.h>`.

Any other character types are currently not supported.

\code{.cpp}
#include <scn/xchar.h>

auto result = scn::scan<std::wstring>(L"foo bar", L"{}");
// result->value() == L"foo"

// narrow strings can be scanned from wide sources, and vice versa
// in these cases, Unicode transcoding (UTF-8 <-> UTF-16/32) is performed
// (except with {:c}, which copies code units, so the character types must match)
auto result2 = scn::scan<std::string>(result->range(), L"{}");
// result2->value() == "bar"
\endcode

\section g-usertypes User types

To scan a value of a user-defined type, specialize `scn::scanner`
with two member functions, `parse` and `scan`.

\code{.cpp}
struct mytype {
    int i;
    double d;
};

template <>
struct scn::scanner<mytype, char> {
    template <typename ParseContext>
    constexpr auto parse(ParseContext& pctx)
        -> typename ParseContext::iterator;

    template <typename Context>
    auto scan(mytype& val, Context& ctx) const
        -> scan_expected<typename Context::iterator>;
};
\endcode

`parse` parses the format string, and extracts scanning options from it.
The easiest ways to implement it are to inherit it from another type, or to just accept no options:

\code{.cpp}
// Inherit (scan() still needs to be defined)
template <>
struct scn::scanner<mytype, char> : scn::scanner<std::string_view, char> {
    template <typename Context>
    auto scan(mytype& val, Context& ctx) const
        -> scan_expected<typename Context::iterator>;
};

// Accept only empty
template <typename ParseContext>
constexpr auto parse(ParseContext& pctx) -> typename ParseContext::iterator {
    return pctx.begin();
}
\endcode

`parse` can report errors by throwing an exception derived from `scn::scan_format_string_error`,
or by calling the `on_error` member function on the `ParseContext`.

`scan` parses the actual value, using the supplied `Context`.
The context has a member function, `begin`, to get an iterator pointing to the next character in the source range,
and `range`, to get the entire source range that's still left to scan.
These values can be then passed to `scn::scan`.
Alternatively, scanning can be delegated to another `scn::scanner`.

\code{.cpp}
template <typename Context>
auto scan(mytype& val, Context& ctx) const -> scan_expected<typename Context::iterator> {
    auto result = scn::scan<int, double>(ctx.range(), "{} {}");
    if (!result) {
        return unexpected(result.error());
    }

    auto [i, d] = result->values();
    val = {i, d};
    return result->begin();

    // or, delegate to other scanners (more advanced):

    return scn::scanner<int>{}.scan(val.i, ctx)
        .and_then([&](auto it) {
            ctx.advance_to(it);
            return scn::scanner<double>{}.scan(val.d, ctx);
        });
}
\endcode

If your type has an `std::istream` compatible `operator>>` overload, that can also be used for scanning.
Include the header `<scn/istream.h>`, and specialize `scn::scanner` by inheriting from `scn::istream_scanner`.

\code{.cpp}
std::istream& operator>>(std::istream&, mytype&);

template <>
struct scn::scanner<mytype, char> : scn::istream_scanner {};
\endcode

\section g-locale Localization

By default, scnlib isn't affected by changes to the global C or C++ locale.
All functions behave as if the global locale were set to `"C"`.

A `std::locale` can be passed as the first argument to `scn::scan`, to scan using that locale.
This is mostly used with floats, to get locale-specific decimal separators.

Because of the way `std::locale` and the facilities around it work,
parsing using a locale is significantly slower compared to not using one.
This is because the library effectively has to fall back on iostreams for parsing.

Just passing a locale isn't enough: you'll need to opt in to locale-specific parsing
by using the `L` flag in the format string.
Not every type supports localized parsing.

\code{.cpp}
auto result = scn::scan<double>(std::locale{"fi_FI.UTF-8"}, "2,73", "{:L}");
// result->value() == 2.73
\endcode

Because localized scanning uses iostreams under the hood,
the results may not be entirely the same as when no locale is used,
even if `std::locale::classic()` was passed.
This is due to limitations of the design of iostreams,
and platform-specific differences in locales and iostreams.
