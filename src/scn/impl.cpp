// Copyright 2017 Elias Kosunen
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// This file is a part of scnlib:
//     https://github.com/eliaskosunen/scnlib

#include <scn/chrono.h>
#include <scn/impl.h>
#include <scn/istream.h>

#include <cerrno>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <mutex>

#if !SCN_DISABLE_LOCALE
#include <locale>
#include <sstream>
#endif

#if !SCN_DISABLE_IOSTREAM
#include <iostream>
#include <locale>
#endif

// On libstdc++, `catch (...)` also catches the exception that thread
// cancellation throws, and swallowing it makes glibc abort. The `catch (...)`
// blocks below that don't rethrow let `abi::__forced_unwind` through first.
#if SCN_STDLIB_GLIBCXX
#include <cxxabi.h>
#endif

namespace scn {
SCN_BEGIN_NAMESPACE

/////////////////////////////////////////////////////////////////
// Whitespace finders
/////////////////////////////////////////////////////////////////

namespace impl {
namespace {
template <typename R>
bool has_nonascii_char_64(R source)
{
    static_assert(sizeof(*source.data()) == 1);
    SCN_EXPECT(source.size() <= 8);
    // Fixed-size loads only: GCC copies a variable number of bytes one by one,
    // and the wider load reading them back stalls
    const auto* data = source.data();
    const auto size = source.size();
    if (size == 8) {
        std::uint64_t word{};
        std::memcpy(&word, data, 8);
        return has_byte_greater(word, 127) != 0;
    }
    if (size >= 4) {
        // Two overlapping loads cover all 4 to 7 bytes
        std::uint32_t first{}, last{};
        std::memcpy(&first, data, 4);
        std::memcpy(&last, data + size - 4, 4);
        return has_byte_greater(std::uint64_t{first | last}, 127) != 0;
    }
    for (std::size_t i = 0; i < size; ++i) {
        if (static_cast<unsigned char>(data[i]) > 127) {
            return true;
        }
    }
    return false;
}

template <typename CuCb, typename CpCb>
std::string_view::iterator find_classic_impl(std::string_view source,
                                             CuCb cu_cb,
                                             CpCb cp_cb)
{
    auto it = source.begin();

    while (it != source.end()) {
        auto sv =
            detail::make_string_view_from_iterators<char>(it, source.end())
                .substr(0, 8);

        if (!has_nonascii_char_64(sv)) {
            auto tmp_it = std::find_if(sv.begin(), sv.end(), cu_cb);
            it = detail::make_string_view_iterator(source, tmp_it);
            if (tmp_it != sv.end()) {
                break;
            }
            continue;
        }

        for (std::size_t i = 0; i < sv.size(); ++i) {
            auto tmp =
                detail::make_string_view_from_iterators<char>(it, source.end());
            auto res = get_next_code_point(tmp);
            if (cp_cb(res.value)) {
                return it;
            }
            i += static_cast<std::size_t>(
                ranges::distance(tmp.data(), detail::to_address(res.iterator)));
            it = detail::make_string_view_iterator(source, res.iterator);
            SCN_ASSERT(it <= source.end());
        }
    }

    return detail::make_string_view_iterator(source, it);
}

bool is_decimal_digit(char ch) noexcept
{
    static constexpr std::array<bool, 256> lookup = {
        {false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, true,  true,
         true,  true,  true,  true,  true,  true,  true,  true,  false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false, false, false, false, false,
         false, false, false, false, false, false}};

    return lookup[static_cast<std::size_t>(static_cast<unsigned char>(ch))];
}

std::string_view::iterator find_nondecimal_digit_simple_impl(
    std::string_view source)
{
    return std::find_if(source.begin(), source.end(),
                        [](char ch) noexcept { return !is_decimal_digit(ch); });
}
}  // namespace

SCN_PUBLIC std::string_view::iterator find_classic_space_narrow_fast(
    std::string_view source)
{
    return find_classic_impl(
        source, [](char ch) { return is_ascii_space(ch); },
        [](char32_t cp) { return detail::is_cp_space(cp); });
}

SCN_PUBLIC std::string_view::iterator find_classic_nonspace_narrow_fast(
    std::string_view source)
{
    return find_classic_impl(
        source, [](char ch) { return !is_ascii_space(ch); },
        [](char32_t cp) { return !detail::is_cp_space(cp); });
}

SCN_PUBLIC std::string_view::iterator find_nondecimal_digit_narrow_fast(
    std::string_view source)
{
    return find_nondecimal_digit_simple_impl(source);
}
}  // namespace impl

/////////////////////////////////////////////////////////////////
// Scanner implementations
/////////////////////////////////////////////////////////////////

namespace detail {
template <typename T, typename Context>
scan_expected<typename Context::iterator>
scanner_scan_for_builtin_type(T& val, Context& ctx, const format_specs& specs)
{
    if constexpr (!detail::is_type_disabled<T>) {
        return impl::arg_reader<Context>{ctx.range(), specs, ctx.locale()}(val);
    }
    else {
        SCN_UNREACHABLE;
    }
}

template <typename Range>
scan_expected<ranges::iterator_t<Range>> internal_skip_classic_whitespace(
    Range r,
    bool allow_exhaustion)
{
    return impl::skip_classic_whitespace(r, allow_exhaustion)
        .transform_error(impl::make_eof_scan_error);
}

#define SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(T, Context)     \
    template SCN_PUBLIC scan_expected<Context::iterator> \
    scanner_scan_for_builtin_type(T&, Context&, const format_specs&);

#if SCN_HAS_INT128
#define SCN_DEFINE_SCANNER_SCAN_FOR_INT128(Context)   \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(int128, Context) \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(uint128, Context)
#else
#define SCN_DEFINE_SCANNER_SCAN_FOR_INT128(Context) /* int128 */
#endif

#if SCN_HAS_STD_F16
#define SCN_DEFINE_SCANNER_SCAN_FOR_F16(Context) \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::float16_t, Context)
#else
#define SCN_DEFINE_SCANNER_SCAN_FOR_F16(Context) /* std::float16_t */
#endif

#if SCN_HAS_STD_F32
#define SCN_DEFINE_SCANNER_SCAN_FOR_F32(Context) \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::float32_t, Context)
#else
#define SCN_DEFINE_SCANNER_SCAN_FOR_F32(Context) /* std::float32_t */
#endif

#if SCN_HAS_STD_F64
#define SCN_DEFINE_SCANNER_SCAN_FOR_F64(Context) \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::float64_t, Context)
#else
#define SCN_DEFINE_SCANNER_SCAN_FOR_F64(Context) /* std::float64_t */
#endif

#if SCN_HAS_STD_F128
#define SCN_DEFINE_SCANNER_SCAN_FOR_F128(Context) \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::float128_t, Context)
#else
#define SCN_DEFINE_SCANNER_SCAN_FOR_F128(Context) /* std::float128_t */
#endif

#if SCN_HAS_STD_BF16
#define SCN_DEFINE_SCANNER_SCAN_FOR_BF16(Context) \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::bfloat16_t, Context)
#else
#define SCN_DEFINE_SCANNER_SCAN_FOR_BF16(Context) /* std::bfloat16_t */
#endif

#define SCN_DEFINE_SCANNER_SCAN_FOR_CTX(Context)                               \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(Context::char_type, Context)              \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(char32_t, Context)                        \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(bool, Context)                            \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(void*, Context)                           \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(signed char, Context)                     \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(short, Context)                           \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(int, Context)                             \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(long, Context)                            \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(long long, Context)                       \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(unsigned char, Context)                   \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(unsigned short, Context)                  \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(unsigned int, Context)                    \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(unsigned long, Context)                   \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(unsigned long long, Context)              \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(float, Context)                           \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(double, Context)                          \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(long double, Context)                     \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::string, Context)                     \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::wstring, Context)                    \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::string_view, Context)                \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(std::wstring_view, Context)               \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(regex_matches, Context)                   \
    SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(wregex_matches, Context)                  \
    SCN_DEFINE_SCANNER_SCAN_FOR_INT128(Context)                                \
    SCN_DEFINE_SCANNER_SCAN_FOR_F16(Context)                                   \
    SCN_DEFINE_SCANNER_SCAN_FOR_F32(Context)                                   \
    SCN_DEFINE_SCANNER_SCAN_FOR_F64(Context)                                   \
    SCN_DEFINE_SCANNER_SCAN_FOR_F128(Context)                                  \
    SCN_DEFINE_SCANNER_SCAN_FOR_BF16(Context)                                  \
    template SCN_PUBLIC scan_expected<ranges::iterator_t<Context::range_type>> \
    internal_skip_classic_whitespace(Context::range_type, bool);

SCN_DEFINE_SCANNER_SCAN_FOR_CTX(scan_context)
SCN_DEFINE_SCANNER_SCAN_FOR_CTX(wscan_context)
// Only with an integer presentation type
SCN_DEFINE_SCANNER_SCAN_FOR_TYPE(wchar_t, scan_context)

/////////////////////////////////////////////////////////////////
// File support
/////////////////////////////////////////////////////////////////

namespace {

// The `FILE`s and stream buffers that the scans running on this thread read
// from, innermost first. A custom scanner can scan the same `FILE` or stream
// directly, instead of `ctx.range()`. That nested scan would get a second
// buffer over the source, without the characters the first buffer has already
// taken, so input would be lost or duplicated. A scan looks up its source here
// first, and fails if another scan is using it.
//
// The nodes of the list are the guards themselves, on the stack. That way, the
// list never allocates, and its thread-local head is trivially destructible,
// which makes a scan from a static destructor safe. A scan from a source
// without an identity (a range) pushes a node too, so that the destructor can
// pop unconditionally: GCC 16 gives a false -Wdangling-pointer warning when the
// pop depends on a condition.
#if SCN_HAS_EXCEPTIONS
class source_use_guard;

thread_local const source_use_guard* innermost_source_use = nullptr;

class source_use_guard {
public:
    explicit source_use_guard(const void* identity)
        : m_identity(identity), m_outer(innermost_source_use)
    {
        innermost_source_use = this;
    }
    ~source_use_guard()
    {
        innermost_source_use = m_outer;
    }
    source_use_guard(const source_use_guard&) = delete;
    source_use_guard& operator=(const source_use_guard&) = delete;
    source_use_guard(source_use_guard&&) = delete;
    source_use_guard& operator=(source_use_guard&&) = delete;

    static bool is_in_use(const void* identity)
    {
        SCN_EXPECT(identity != nullptr);
        for (auto* guard = innermost_source_use; guard != nullptr;
             guard = guard->m_outer) {
            if (guard->m_identity == identity) {
                return true;
            }
        }
        return false;
    }

private:
    const void* m_identity;
    const source_use_guard* m_outer;
};
#else   // SCN_HAS_EXCEPTIONS
// Without exception support, an exception thrown by user code passes through
// this library without running the destructors in it, which would leave the
// list pointing to a dead guard. So, nested scans aren't detected, except those
// of `stdin_file()`, which don't use this class.
class source_use_guard {
public:
    explicit source_use_guard(const void*) {}

    static bool is_in_use(const void*)
    {
        return false;
    }
};
#endif  // SCN_HAS_EXCEPTIONS

constexpr const char* nested_source_scan_message =
    "Can't scan from a FILE or stream inside another scan from it";

}  // namespace

using stdio_file_buffer_interface =
    impl::file_buffer_interface<char, impl::stdio_file_interface>;

SCN_PUBLIC scan_cfile_buffer::scan_cfile_buffer(std::FILE* file)
    : base(base::non_contiguous_tag{}), m_file(file)
{
    this->m_source_identity = m_file;
    if (m_file == nullptr) {
        this->m_source_error = detail::unexpected_scan_error(
            scan_error::invalid_source_state,
            "Failed to read FILE, null FILE pointer");
        return;
    }
    auto f = impl::stdio_file_interface{m_file};
    stdio_file_buffer_interface::construct(f);
}

SCN_PUBLIC scan_cfile_buffer::~scan_cfile_buffer()
{
    if (m_file == nullptr) {
        return;
    }
    auto f = impl::stdio_file_interface{m_file};
    stdio_file_buffer_interface::destruct(f);
}

SCN_PUBLIC bool scan_cfile_buffer::do_fill()
{
    auto f = impl::stdio_file_interface{m_file};
    return stdio_file_buffer_interface::fill(
        f, m_current_view, m_putback_buffer, m_source_error, m_latest);
}

SCN_PUBLIC bool scan_cfile_buffer::do_sync(std::ptrdiff_t position)
{
    auto f = impl::stdio_file_interface{m_file};
    return stdio_file_buffer_interface::sync(f, position, m_current_view,
                                             m_putback_buffer) == position;
}

SCN_CLANG_PUSH
SCN_CLANG_IGNORE("-Wexit-time-destructors")

// Function-local, because `std::recursive_mutex` can't be constant-initialized
static std::recursive_mutex& stdin_mutex()
{
    static std::recursive_mutex mutex{};
    return mutex;
}

static scan_file& get_stdin_file()
{
    static scan_file file{stdin};
    return file;
}

static auto& get_stdin_buffer()
{
    static std::optional<scan_file_buffer> buf{};
    return buf;
}

// Set while a buffer over the stdin scan_file exists on this thread.
// Per thread, because the stdin mutex keeps other threads out of a scan.
static bool& stdin_file_in_use()
{
    static thread_local bool in_use{false};
    return in_use;
}

SCN_CLANG_POP

static bool is_stdin_file_in_use(const scan_file& file)
{
    return &file == &get_stdin_file() && stdin_file_in_use();
}

// A second buffer over the stdin scan_file would share the unsynced
// characters of the one already in use
SCN_PUBLIC scan_file_buffer::scan_file_buffer(scan_file& file)
    : base(is_stdin_file_in_use(file) ? nullptr
                                      : scan_file_access::get_handle(file)),
      m_unsynced(scan_file_access::get_unsynced(file))
{
    if (&file == &get_stdin_file()) {
        if (is_stdin_file_in_use(file)) {
            this->m_source_error = detail::unexpected_scan_error(
                scan_error::invalid_source_state, nested_stdin_scan_message);
            return;
        }
        stdin_file_in_use() = true;
        m_owns_stdin_use = true;
    }

    if (m_file != nullptr && source_use_guard::is_in_use(m_file)) {
        // A scan from the same `FILE` is already running on this thread, and
        // its buffer has taken the unsynced characters of the file.
        // This buffer would read past them, so the nested scan fails instead.
        this->m_source_error = detail::unexpected_scan_error(
            scan_error::invalid_source_state, nested_source_scan_message);
        return;
    }

    if (!this->m_source_error) {
        return;
    }
    if (m_unsynced.empty()) {
        return;
    }
    // If the file isn't open for reading, a scan would read the unsynced
    // characters, and fail only when it reads from the file. The sync after
    // that failure would put the unsynced characters back into the file, so
    // the mode is checked here, before the scan starts. Looking up the mode is
    // a system call, so it's done only when there are unsynced characters.
    if (impl::stdio_file_interface{m_file}.is_never_readable()) {
        this->m_source_error = detail::unexpected_scan_error(
            scan_error::invalid_source_state, impl::file_not_readable_message);
        return;
    }
    // The unsynced characters have already been consumed from the file
    this->m_putback_buffer = SCN_MOVE(m_unsynced);
    m_unsynced.clear();
}

SCN_PUBLIC scan_file_buffer::~scan_file_buffer()
{
    if (m_owns_stdin_use) {
        stdin_file_in_use() = false;
    }
}

SCN_PUBLIC bool scan_file_buffer::do_fill()
{
    return scan_cfile_buffer::do_fill();
}

SCN_PUBLIC bool scan_file_buffer::do_sync(std::ptrdiff_t position)
{
    auto f = impl::stdio_file_interface{m_file};
    const auto i = stdio_file_buffer_interface::sync(
        f, position, m_current_view, m_putback_buffer);
    if (i == position) {
        return true;
    }
    const bool position_known = i != impl::sync_position_unknown;
    detail::set_unsynced_after_sync(
        m_unsynced, position, position_known ? i : this->chars_available(),
        m_current_view, m_putback_buffer);
    return position_known;
}

SCN_PUBLIC scan_expected<void> prompt_print(const char* msg)
{
    if (stdin_file_in_use() || source_use_guard::is_in_use(stdin)) {
        return unexpected_scan_error(scan_error::invalid_source_state,
                                     nested_stdin_scan_message);
    }
#if !SCN_DISABLE_IOSTREAM
    std::cout.flush();
#endif
    std::fputs(msg, stdout);
    std::fflush(stdout);
    return {};
}

SCN_PUBLIC bool stdin_acquire() SCN_THREADSAFETY_NO_ANALYSIS
{
    // The in-use flags are checked before taking the mutex, which is safe
    // because they're per thread. Otherwise, a scan nested in a scan of `stdin`
    // as a `FILE*` could deadlock here: the outer scan holds the lock on
    // `stdin`, but not the mutex, and another thread may hold the mutex while
    // it waits for that lock.
    if (stdin_file_in_use() || source_use_guard::is_in_use(stdin)) {
        // Only the scan that is already running may use its buffer
        return false;
    }
    stdin_mutex().lock();
    get_stdin_buffer().emplace(get_stdin_file());
    return true;
}

SCN_PUBLIC void stdin_release() SCN_THREADSAFETY_NO_ANALYSIS
{
    // The buffer holds the lock on the FILE
    get_stdin_buffer().reset();
    // Characters that can't be given back stay unsynced, and are read by the
    // next scan
    static_cast<void>(get_stdin_file().sync());
    stdin_mutex().unlock();
}

SCN_PUBLIC scan_buffer& make_scan_buffer(stdin_tag_t,
                                         make_scan_buffer_tag) noexcept
{
    // The buffer exists only while stdin is locked by `stdin_acquire`
    SCN_EXPECT(get_stdin_buffer());
    return *get_stdin_buffer();
}

}  // namespace detail

SCN_PUBLIC locked_stdin_file stdin_file() SCN_THREADSAFETY_NO_ANALYSIS
{
    // Another scan of `stdin` on this thread holds the lock on `stdin`
    // but not the mutex. Another thread may hold the mutex while it waits for
    // that lock, so taking the mutex here could deadlock. The handle is empty
    // instead, and a scan from it fails like a nested scan.
    // Inside `scn::input` on this thread, the mutex is already held, and taking
    // it again doesn't block.
    if (!detail::stdin_file_in_use() &&
        detail::source_use_guard::is_in_use(stdin)) {
        return locked_stdin_file{nullptr};
    }
    detail::stdin_mutex().lock();
    return locked_stdin_file{&detail::get_stdin_file()};
}

SCN_PUBLIC locked_stdin_file::~locked_stdin_file() SCN_THREADSAFETY_NO_ANALYSIS
{
    if (m_file != nullptr) {
        detail::stdin_mutex().unlock();
    }
}

SCN_PUBLIC locked_stdin_file& locked_stdin_file::operator=(
    locked_stdin_file&& other) noexcept SCN_THREADSAFETY_NO_ANALYSIS
{
    if (this == &other) {
        return *this;
    }
    if (m_file != nullptr) {
        detail::stdin_mutex().unlock();
    }
    m_file = std::exchange(other.m_file, nullptr);
    return *this;
}

SCN_PUBLIC bool scan_file::sync()
{
    if (m_unsynced.empty()) {
        return true;
    }
    // The buffer holds the lock on the FILE until the end of this function,
    // and moves the unsynced characters into its putback buffer
    detail::scan_file_buffer buffer{*this};
    if (!buffer.get_source_error()) {
        return false;
    }
    return buffer.sync(0) && m_unsynced.empty();
}

/////////////////////////////////////////////////////////////////
// locale implementations
/////////////////////////////////////////////////////////////////

#if !SCN_DISABLE_LOCALE

namespace detail {
template <typename Locale>
locale_ref::locale_ref(const Locale& loc) : m_locale(&loc)
{
    static_assert(std::is_same_v<Locale, std::locale>);
}

template <typename Locale>
Locale locale_ref::get() const
{
    static_assert(std::is_same_v<Locale, std::locale>);
    return m_locale ? *static_cast<const std::locale*>(m_locale)
                    : std::locale{};
}

template SCN_PUBLIC locale_ref::locale_ref(const std::locale&);
template SCN_PUBLIC auto locale_ref::get() const -> std::locale;
}  // namespace detail

#endif

namespace detail {
SCN_PUBLIC scan_error handle_error(scan_error e)
{
    SCN_UNLIKELY_ATTR
    return e;
}
}  // namespace detail

/////////////////////////////////////////////////////////////////
// Floating-point reader implementation
/////////////////////////////////////////////////////////////////

#if SCN_IS_FLOAT_SCANNABLE || SCN_IS_DOUBLE_SCANNABLE || \
    SCN_IS_LONG_DOUBLE_SCANNABLE ||                      \
    (SCN_HAS_STD_F16 && !SCN_DISABLE_TYPE_FLOAT16) ||    \
    (SCN_HAS_STD_F32 && !SCN_DISABLE_TYPE_FLOAT32) ||    \
    (SCN_HAS_STD_F64 && !SCN_DISABLE_TYPE_FLOAT64) ||    \
    (SCN_HAS_STD_F128 && !SCN_DISABLE_TYPE_FLOAT128) ||  \
    (SCN_HAS_STD_BF16 && !SCN_DISABLE_TYPE_BFLOAT16)

namespace impl::float_conversion {

namespace {

// Detect +0.0, -0.0, +inf, and -inf, despite stuff like -ffast-math.
// For a type without a custom conversion (`float_traits_impl_none`), the bit
// layout is unknown, so these use regular floating-point operations.

// With SCN_FORCE_STRTOD_FALLBACK, the custom and std::from_chars conversions
// below are compiled but never used
#if SCN_FORCE_STRTOD_FALLBACK
SCN_CLANG_PUSH
SCN_CLANG_IGNORE("-Wunused-template")
SCN_CLANG_IGNORE("-Wunneeded-member-function")
#endif

SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wfloat-equal")

template <typename T>
SCN_MAYBE_UNUSED inline constexpr bool has_value_repr =
    !std::is_base_of_v<float_traits_impl_none<>, float_traits<T>>;

template <typename T>
SCN_NODISCARD bool is_float_any_zero(T value)
{
    return value == static_cast<T>(0.0) || value == static_cast<T>(-0.0);
}

template <typename T>
SCN_MAYBE_UNUSED SCN_NODISCARD bool is_float_positive_zero(T value)
{
#if defined(__NO_SIGNED_ZEROS__) && __NO_SIGNED_ZEROS__
    if constexpr (has_value_repr<T>) {
        using repr = typename float_traits<T>::value_repr;

        repr expected{};

        repr received{};
        std::memcpy(&received, &value, sizeof(repr));
        received.clear_padding();

        return std::memcmp(&received, &expected, sizeof(repr)) == 0;
    }
    else {
        return is_float_any_zero(value) && !std::signbit(value);
    }
#else
    return value == static_cast<T>(0.0);
#endif
}

template <typename T>
SCN_MAYBE_UNUSED SCN_NODISCARD bool is_float_negative_zero(T value)
{
#if defined(__NO_SIGNED_ZEROS__) && __NO_SIGNED_ZEROS__
    if constexpr (has_value_repr<T>) {
        using repr = typename float_traits<T>::value_repr;

        repr expected{};
        expected.sign = 1;

        repr received{};
        std::memcpy(&received, &value, sizeof(repr));
        received.clear_padding();

        return std::memcmp(&received, &expected, sizeof(repr)) == 0;
    }
    else {
        return is_float_any_zero(value) && std::signbit(value);
    }
#else
    return value == static_cast<T>(-0.0);
#endif
}

template <typename T>
SCN_NODISCARD bool is_float_positive_infinity(T value)
{
    if constexpr (std::numeric_limits<T>::has_infinity) {
#if defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__
        if constexpr (has_value_repr<T>) {
            using repr = typename float_traits<T>::value_repr;

            repr expected{};
            expected.apply_exponent(float_traits<T>::max_biased_exponent);
            expected.apply_significand(0u);

            repr received{};
            std::memcpy(&received, &value, sizeof(repr));
            received.clear_padding();

            return std::memcmp(&received, &expected, sizeof(repr)) == 0;
        }
        else {
            return value == std::numeric_limits<T>::infinity();
        }
#else
        return value == std::numeric_limits<T>::infinity();
#endif
    }
    else {
        return false;
    }
}

template <typename T>
SCN_MAYBE_UNUSED SCN_NODISCARD bool is_float_negative_infinity(T value)
{
    if constexpr (std::numeric_limits<T>::has_infinity) {
#if defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__
        if constexpr (has_value_repr<T>) {
            using repr = typename float_traits<T>::value_repr;

            repr expected{};
            expected.apply_exponent(float_traits<T>::max_biased_exponent);
            expected.apply_significand(0);
            expected.sign = 1;

            repr received{};
            std::memcpy(&received, &value, sizeof(repr));
            received.clear_padding();

            return std::memcmp(&received, &expected, sizeof(repr)) == 0;
        }
        else {
            return value == -std::numeric_limits<T>::infinity();
        }
#else
        return value == -std::numeric_limits<T>::infinity();
#endif
    }
    else {
        return false;
    }
}

SCN_GCC_COMPAT_POP  // -Wfloat-equal

}  // namespace

////////////////////////////////////////////////////////////////////
// strtod-based implementation
// Fallback for a float, double, or long double with a binary format
// that `convert_custom` doesn't support (non-IEEE formats).
// Uses `strtof`, `strtod`, and `strtold` (and `wcsto*`),
// which depend on the global C locale (see `convert_strtod_traits`).
////////////////////////////////////////////////////////////////////

#if !SCN_DISABLE_STRTOD

namespace {

template <typename T>
struct convert_strtod {
    static_assert(std::is_same_v<T, float> || std::is_same_v<T, double> ||
                  std::is_same_v<T, long double>);

    convert_strtod(kind_type kind) : m_kind(kind) {}

    template <typename CharT>
    scan_expected<void> operator()(std::basic_string_view<CharT> source,
                                   T& value)
    {
        float_rounding_guard guard{};
        SCN_TRY(c_source, make_c_source(source));

        CharT* end{};
        errno = 0;
        value = call_strtod(c_source.c_str(), &end);
        const auto saved_errno = errno;

        const bool read_all = end == c_source.c_str() + c_source.size();
        SCN_TRY_DISCARD(check_error(read_all, saved_errno, value));

        return {};
    }

private:
    // The decimal point of the global C locale (LC_NUMERIC), as used by strtod.
    // It may be more than one char.
    template <typename CharT>
    static scan_expected<std::basic_string<CharT>> get_c_decimal_point()
    {
        const char* narrow = std::localeconv()->decimal_point;
        if (narrow == nullptr || *narrow == '\0') {
            return std::basic_string<CharT>(1, CharT{'.'});
        }

        if constexpr (std::is_same_v<CharT, char>) {
            return std::string{narrow};
        }
        else {
            std::wstring wide{};
            std::mbstate_t state{};
            const char* it = narrow;
            const char* const end = narrow + std::strlen(narrow);
            while (it != end) {
                wchar_t ch{};
                const auto n = std::mbrtowc(
                    &ch, it, static_cast<std::size_t>(end - it), &state);
                if (n == 0 || n == static_cast<std::size_t>(-1) ||
                    n == static_cast<std::size_t>(-2)) {
                    return detail::unexpected_scan_error(
                        scan_error::invalid_scanned_value,
                        "Can't widen the decimal point of the C locale");
                }
                wide.push_back(ch);
                it += n;
            }
            return wide;
        }
    }

    // `source` has '.' as the decimal point,
    // but strtod expects the decimal point of the C locale.
    // strtod also only reads a hexfloat with a "0x" prefix.
    template <typename CharT>
    scan_expected<std::basic_string<CharT>> make_c_source(
        std::basic_string_view<CharT> source) const
    {
        SCN_TRY(decimal_point, get_c_decimal_point<CharT>());

        std::basic_string<CharT> result{};
        if (m_kind == kind_type::hex_without_prefix) {
            result.push_back(CharT{'0'});
            result.push_back(CharT{'x'});
        }
        for (const CharT ch : source) {
            if (ch == CharT{'.'}) {
                result.append(decimal_point);
            }
            else {
                result.push_back(ch);
            }
        }
        return result;
    }

    SCN_NODISCARD static T call_strtod(const char* str, char** str_end)
    {
        if constexpr (std::is_same_v<T, float>) {
            return std::strtof(str, str_end);
        }
        else if constexpr (std::is_same_v<T, double>) {
            return std::strtod(str, str_end);
        }
        else {
            return std::strtold(str, str_end);
        }
    }

    SCN_NODISCARD static T call_strtod(const wchar_t* str, wchar_t** str_end)
    {
        if constexpr (std::is_same_v<T, float>) {
            return std::wcstof(str, str_end);
        }
        else if constexpr (std::is_same_v<T, double>) {
            return std::wcstod(str, str_end);
        }
        else {
            return std::wcstold(str, str_end);
        }
    }

    // HUGE_VAL of T, returned by strtod on overflow
    SCN_NODISCARD static T huge_value()
    {
        if constexpr (std::is_same_v<T, float>) {
            return HUGE_VALF;
        }
        else if constexpr (std::is_same_v<T, double>) {
            return HUGE_VAL;
        }
        else {
            return HUGE_VALL;
        }
    }

    SCN_NODISCARD scan_expected<void> check_error(bool read_all,
                                                  int c_errno,
                                                  T value) const
    {
        // The source is already known to be a valid float, so strtod must
        // read all of it
        if (!read_all) {
            SCN_UNLIKELY_ATTR
            return detail::unexpected_scan_error(
                scan_error::invalid_scanned_value,
                "Invalid floating-point value");
        }

        if (c_errno == ERANGE && is_float_positive_zero(value)) {
            SCN_UNLIKELY_ATTR
            return detail::unexpected_scan_error(
                scan_error::value_positive_underflow,
                "Floating-point value too small");
        }
        if (c_errno == ERANGE && is_float_negative_zero(value)) {
            SCN_UNLIKELY_ATTR
            return detail::unexpected_scan_error(
                scan_error::value_negative_underflow,
                "Floating-point value too small");
        }

        if constexpr (std::numeric_limits<T>::has_infinity) {
            // Infinities are handled separately up the call stack,
            // so getting an infinity here always means overflow.
            // errno isn't checked, because not all C standard library
            // implementations set it.
            if (is_float_positive_infinity(value)) {
                SCN_UNLIKELY_ATTR
                return detail::unexpected_scan_error(
                    scan_error::value_positive_overflow,
                    "Floating-point value too large");
            }
            if (is_float_negative_infinity(value)) {
                SCN_UNLIKELY_ATTR
                return detail::unexpected_scan_error(
                    scan_error::value_negative_overflow,
                    "Floating-point value too large");
            }
        }
        else {
            // Without infinities (e.g., IBM hex float or VAX G_FLOAT),
            // HUGE_VAL is the largest finite value, so only errno tells an
            // overflow apart. The result is compared with HUGE_VAL, because
            // some C standard libraries also set ERANGE for a nonzero result
            // that's too small to be normal.
            SCN_GCC_COMPAT_PUSH
            SCN_GCC_COMPAT_IGNORE("-Wfloat-equal")
            if (c_errno == ERANGE && value == huge_value()) {
                SCN_UNLIKELY_ATTR
                return detail::unexpected_scan_error(
                    scan_error::value_positive_overflow,
                    "Floating-point value too large");
            }
            if (c_errno == ERANGE && value == -huge_value()) {
                SCN_UNLIKELY_ATTR
                return detail::unexpected_scan_error(
                    scan_error::value_negative_overflow,
                    "Floating-point value too large");
            }
            SCN_GCC_COMPAT_POP
        }

        return {};
    }

    kind_type m_kind{};
};

}  // namespace

template <typename CharT, typename T>
auto convert_strtod_traits::convert(std::basic_string_view<CharT> source,
                                    T& value,
                                    kind_type kind,
                                    bool& can_fallback) -> scan_expected<void>
{
    if constexpr (enabled<CharT, T>) {
        can_fallback = false;
        return convert_strtod<T>{kind}(source, value);
    }
    else {
        SCN_UNUSED(source);
        SCN_UNUSED(kind);
        SCN_UNREACHABLE;
    }
}

// Only a float, double, or long double can be enabled
// (see `convert_strtod_traits`)
#define SCN_DEFINE_STRTOD_CONVERT(T)                                    \
    template SCN_PUBLIC auto convert_strtod_traits::convert(            \
        std::string_view, T&, kind_type, bool&) -> scan_expected<void>; \
    template SCN_PUBLIC auto convert_strtod_traits::convert(            \
        std::wstring_view, T&, kind_type, bool&) -> scan_expected<void>;

#if SCN_IS_FLOAT_SCANNABLE
SCN_DEFINE_STRTOD_CONVERT(float)
#endif

#if SCN_IS_DOUBLE_SCANNABLE
SCN_DEFINE_STRTOD_CONVERT(double)
#endif

#if SCN_IS_LONG_DOUBLE_SCANNABLE
SCN_DEFINE_STRTOD_CONVERT(long double)
#endif

#undef SCN_DEFINE_STRTOD_CONVERT

#endif  // !SCN_DISABLE_STRTOD

////////////////////////////////////////////////////////////////////
// Custom implementation using Simple Decimal Conversion
// Fallback for all CharT and IEEE FloatT
////////////////////////////////////////////////////////////////////

namespace {

template <typename CharT>
float_parts<CharT> parse_float_parts(
    std::basic_string_view<CharT> source,
    const typename source_reader<CharT>::state_type& state)
{
    float_parts<CharT> parts{};

    parts.before_radix_point = source.substr(0, state.whole_part_digits_count);
    auto idx = state.whole_part_digits_count;

    if (state.has_radix_point) {
        ++idx;  // skip '.'
        parts.after_radix_point =
            source.substr(idx, state.fractional_part_digits_count);
        idx += state.fractional_part_digits_count;
    }

    if (state.exponent_digits_count > 0) {
        ++idx;  // skip 'e'/'p'
        if (state.has_exponent_sign) {
            parts.exponent_positive = source[idx] == CharT{'+'};
            ++idx;
        }
        parts.exponent = source.substr(idx, state.exponent_digits_count);
        idx += state.exponent_digits_count;
    }

    SCN_ENSURE(idx == source.size());
    parts.end = source.end();
    return parts;
}

struct convert_custom_dec {
    convert_custom_dec(kind_type kind)
    {
        SCN_EXPECT(kind == kind_type::fixed || kind == kind_type::scientific);
    }

    template <typename CharT, typename T>
    scan_expected<void> operator()(const float_parts<CharT>& parts, T& value)
    {
        float_rounding_guard guard{};

        high_precision_decimal hpd{};
        high_precision_decimal::populate(hpd, parts);
        if (auto res = simple_decimal_conversion(value, hpd); !res) {
            return unexpected(res.error());
        }
        return {};
    }
};

struct convert_custom_hex {
    convert_custom_hex(kind_type kind)
    {
        SCN_EXPECT(kind == kind_type::hex_with_prefix ||
                   kind == kind_type::hex_without_prefix);
    }

    template <typename CharT, typename T>
    scan_expected<void> operator()(const float_parts<CharT>& parts, T& value)
    {
        using significand_int_type =
            typename float_traits<T>::significand_int_type;
        // The significand, including the leading 1, and one more hex digit
        // must fit in `significand_int_type`, so that a full `significand`
        // (see below) still has a rounding bit
        static_assert(float_traits<T>::fraction_bits + 1 + 4 <=
                      sizeof(significand_int_type) * 8);

        // Parse all hex digits (before and after the radix point) into
        // `significand`, with the invariant
        //   actual_value ≈ significand * 2^exp2
        // `sticky` is set if a nonzero bit was dropped below `significand`.
        //
        // When `significand` is full (top 4 bits nonzero), further digits only
        // update `sticky`, and are counted in `dropped_significand_digits`.
        // To keep the invariant, `exp2` is raised by 4 for each of them.

        static constexpr auto total_bits =
            static_cast<int>(sizeof(significand_int_type) * 8);
        significand_int_type significand{0u};
        std::int64_t dropped_significand_digits{};
        bool sticky = false;

        auto add_digit = [&](std::uint8_t d) {
            if ((significand >> static_cast<unsigned>(total_bits - 4)) !=
                significand_int_type{0u}) {
                // `significand` is full, so this digit is dropped
                sticky |= (d != 0);
                ++dropped_significand_digits;
            }
            else {
                significand =
                    static_cast<significand_int_type>(significand << 4u);
                significand |= significand_int_type{d};
            }
        };
        for (CharT c : parts.before_radix_point) {
            add_digit(char_to_int(c));
        }
        for (CharT c : parts.after_radix_point) {
            add_digit(char_to_int(c));
        }

        if (significand == significand_int_type{0u}) {
            value = static_cast<T>(0.0);
            return {};
        }

        const std::int64_t exp2 = adjusted_exponent(
            parts,
            4 * (dropped_significand_digits -
                 static_cast<std::int64_t>(parts.after_radix_point.size())));

        // Normalize value to 1.fraction * 2^exponent (for normal values).
        // N is the bit width of the value in `significand`, so its MSB is at
        // bit N-1:
        //   value = significand * 2^exp2
        //         = (1 + frac/2^(N - 1)) * 2^(N - 1 + exp2)
        const auto N = total_bits -
                       static_cast<unsigned>(count_leading_zeroes(significand));

        static constexpr int exp_bias = float_traits<T>::exponent_bias;
        static constexpr int fraction_bits = float_traits<T>::fraction_bits;
        static constexpr int max_biased_exp =
            float_traits<T>::max_biased_exponent;

        auto biased_exp = static_cast<std::int64_t>(N) - 1 + exp2 + exp_bias;

        if (biased_exp >= max_biased_exp) {
            return detail::unexpected_scan_error(
                scan_error::value_positive_overflow,
                "Floating-point value too large");
        }

        // Shifts `val` right by `n` bits to fit the fraction into the value,
        // rounding to nearest even. The bits shifted out are OR-ed into
        // `sticky`.
        auto right_shift_round = [&](significand_int_type val, unsigned n) {
            SCN_EXPECT(n >= 1 && n < total_bits);
            const auto round_bit =
                static_cast<bool>((val >> (n - 1)) & significand_int_type{1u});
            if (n >= 2) {
                const auto sticky_mask = (significand_int_type{1u} << (n - 1)) -
                                         significand_int_type{1u};
                sticky |= ((val & sticky_mask) != 0u);
            }
            auto result = val >> n;
            if (round_bit && (sticky || (result & significand_int_type{1u}))) {
                result += significand_int_type{1u};
            }
            return static_cast<significand_int_type>(result);
        };

        if (biased_exp > 0) {
            // Normal: strip the implicit leading 1, then shift the remaining
            // N-1 fraction bits to fill the `fraction_bits` field.
            significand = static_cast<significand_int_type>(
                significand ^ (significand_int_type{1u} << (N - 1)));

            const int shift = static_cast<int>(N) - 1 - fraction_bits;
            if (shift > 0) {
                significand = right_shift_round(significand,
                                                static_cast<unsigned>(shift));
                // Rounding carried out of the fraction field into the exponent
                if (significand == (significand_int_type{1u}
                                    << static_cast<unsigned>(fraction_bits))) {
                    significand = significand_int_type{0u};
                    if (++biased_exp >= max_biased_exp) {
                        return detail::unexpected_scan_error(
                            scan_error::value_positive_overflow,
                            "Floating-point value too large");
                    }
                }
            }
            else {
                significand = static_cast<significand_int_type>(
                    significand << static_cast<unsigned>(-shift));
            }
        }
        else {
            // Subnormal (biased_exp <= 0): shift the full significand
            // (including the leading 1) to fill the `fraction_bits` field:
            //   stored = significand * 2^(biased_exp + fraction_bits - N)
            const auto e_shift =
                biased_exp + fraction_bits - static_cast<std::int64_t>(N);
            biased_exp = 0;  // subnormals are stored with biased_exp = 0

            if (e_shift < 0) {
                if (-e_shift > total_bits) {
                    // Less than half of the smallest subnormal
                    return detail::unexpected_scan_error(
                        scan_error::value_positive_underflow,
                        "Floating-point value too small");
                }
                auto shift = static_cast<unsigned>(-e_shift);
                if (shift == static_cast<unsigned>(total_bits)) {
                    // `right_shift_round` can't shift by all the bits:
                    // shift by one first, keeping the dropped bit in `sticky`
                    sticky |= static_cast<bool>(significand &
                                                significand_int_type{1u});
                    significand >>= 1u;
                    --shift;
                }
                significand = right_shift_round(significand, shift);
                // Rounding carried up to the minimum normal
                if (significand == (significand_int_type{1u}
                                    << static_cast<unsigned>(fraction_bits))) {
                    significand = significand_int_type{0u};
                    biased_exp = 1;
                }
            }
            else {
                significand = static_cast<significand_int_type>(
                    significand << static_cast<unsigned>(e_shift));
            }

            if (significand == significand_int_type{0u} && biased_exp == 0) {
                return detail::unexpected_scan_error(
                    scan_error::value_positive_underflow,
                    "Floating-point value too small");
            }
        }

        SCN_ASSERT(biased_exp >= 0);
        return compute_float_value(value, static_cast<int>(biased_exp),
                                   significand);
    }
};

}  // namespace

template <typename CharT, typename T>
scan_expected<void> convert_custom_traits::convert(
    std::basic_string_view<CharT> source,
    T& value,
    kind_type kind,
    const typename source_reader<CharT>::state_type& state,
    bool& can_fallback)
{
    if constexpr (enabled<CharT, T>) {
        can_fallback = false;

        if (kind == kind_type::hex_with_prefix) {
            auto parts = parse_float_parts(source.substr(2), state);
            return convert_custom_hex{kind}(parts, value);
        }

        auto parts = parse_float_parts(source, state);
        if (kind == kind_type::hex_without_prefix) {
            return convert_custom_hex{kind}(parts, value);
        }
        return convert_custom_dec{kind}(parts, value);
    }
    else {
        SCN_UNREACHABLE;
    }
}

#define SCN_DEFINE_CUSTOM_CONVERT(T)                                           \
    template SCN_PUBLIC auto convert_custom_traits::convert(                   \
        std::string_view, T&, kind_type,                                       \
        const source_reader<char>::state_type&, bool&) -> scan_expected<void>; \
    template SCN_PUBLIC auto convert_custom_traits::convert(                   \
        std::wstring_view, T&, kind_type,                                      \
        const source_reader<wchar_t>::state_type&, bool&)                      \
        -> scan_expected<void>;

#if SCN_IS_FLOAT_SCANNABLE
SCN_DEFINE_CUSTOM_CONVERT(float)
#endif

#if SCN_IS_DOUBLE_SCANNABLE
SCN_DEFINE_CUSTOM_CONVERT(double)
#endif

#if SCN_IS_LONG_DOUBLE_SCANNABLE
SCN_DEFINE_CUSTOM_CONVERT(long double)
#endif

#if SCN_HAS_STD_F16 && !SCN_DISABLE_TYPE_FLOAT16
SCN_DEFINE_CUSTOM_CONVERT(std::float16_t)
#endif

#if SCN_HAS_STD_F32 && !SCN_DISABLE_TYPE_FLOAT32
SCN_DEFINE_CUSTOM_CONVERT(std::float32_t)
#endif

#if SCN_HAS_STD_F64 && !SCN_DISABLE_TYPE_FLOAT64
SCN_DEFINE_CUSTOM_CONVERT(std::float64_t)
#endif

#if SCN_HAS_STD_F128 && !SCN_DISABLE_TYPE_FLOAT128
SCN_DEFINE_CUSTOM_CONVERT(std::float128_t)
#endif

#if SCN_HAS_STD_BF16 && !SCN_DISABLE_TYPE_BFLOAT16
SCN_DEFINE_CUSTOM_CONVERT(std::bfloat16_t)
#endif

#undef SCN_DEFINE_CUSTOM_CONVERT

////////////////////////////////////////////////////////////////////
// std::from_chars-based implementation
// Only for CharT=char, if available
////////////////////////////////////////////////////////////////////

#if SCN_HAS_FLOAT_CHARCONV && !SCN_DISABLE_FROM_CHARS

namespace {
// Whether the significand in `source` (which ends at the exponent) has a
// nonzero digit, i.e., whether the value isn't exactly zero
SCN_MAYBE_UNUSED bool has_nonzero_significand_digit(std::string_view source,
                                                    bool is_hex)
{
    for (const char ch : source) {
        if (is_hex ? (ch == 'p' || ch == 'P') : (ch == 'e' || ch == 'E')) {
            break;
        }
        if (ch != '0' && char_to_int(ch) < (is_hex ? 16 : 10)) {
            return true;
        }
    }
    return false;
}

// Ends a hexfloat in `source` before its exponent, if the sign of the exponent
// isn't followed by a digit. libstdc++ (GCC 12 and later) reads "1p+-1" as
// 0x1p-1 for float and double, instead of stopping after "1".
std::string_view trim_hex_exponent_without_digits(std::string_view source)
{
    // The exponent is the first character that can't be part of a hexfloat
    // significand. The search also skips signs, so it can run past the end of
    // the number into the text after it. Trimming there changes nothing,
    // since `from_chars` doesn't read that far.
    const auto exponent =
        source.find_first_not_of("+-.0123456789abcdefABCDEFxX");
    if (exponent == std::string_view::npos || exponent + 2 >= source.size()) {
        return source;
    }
    const bool is_sign_without_digits =
        (source[exponent] == 'p' || source[exponent] == 'P') &&
        (source[exponent + 1] == '+' || source[exponent + 1] == '-') &&
        char_to_int(source[exponent + 2]) >= 10;
    if (is_sign_without_digits) {
        return source.substr(0, exponent);
    }
    return source;
}

struct convert_from_chars {
    convert_from_chars(kind_type kind, unsigned options)
        : m_kind(kind), m_options(options)
    {
    }

    template <typename T>
    auto operator()(std::string_view source, T& value, bool& can_fallback)
        -> scan_expected<std::string_view::iterator>
    {
        std::chars_format flags{};
        std::size_t offset{0};
        if (m_kind == kind_type::hex_with_prefix) {
            offset = 2;
            flags = std::chars_format::hex;
        }
        else if (m_kind == kind_type::hex_without_prefix) {
            flags = std::chars_format::hex;
        }
        else {
            if (m_options & allow_fixed) {
                flags |= std::chars_format::fixed;
            }
            if (m_options & allow_scientific) {
                flags |= std::chars_format::scientific;
            }
        }

        auto input = source;
        if (flags == std::chars_format::hex) {
            input = trim_hex_exponent_without_digits(source);
        }
        const auto result = std::from_chars(
            input.data() + offset, input.data() + input.size(), value, flags);

        if (SCN_UNLIKELY(result.ec == std::errc::invalid_argument)) {
            can_fallback = false;
            return detail::unexpected_scan_error(
                scan_error::invalid_scanned_value,
                "Invalid floating-point value");
        }
        if (SCN_UNLIKELY(result.ec == std::errc::result_out_of_range)) {
            // std::from_chars can't distinguish between different kinds of
            // over-/underflow, and leaves `value` unmodified.
            // Fall back to find out which it was.

            can_fallback = true;
            return detail::unexpected_scan_error(
                scan_error::invalid_scanned_value,
                "Floating-point value out of range");
        }
        if (SCN_UNLIKELY(is_float_positive_infinity(value))) {
            // An infinity from input that isn't infinity is most likely an
            // overflow that the implementation didn't report with
            // `result_out_of_range`. Fall back to make sure.

            can_fallback = true;
            return detail::unexpected_scan_error(
                scan_error::value_positive_overflow,
                "Floating-point value too large");
        }
        if (SCN_UNLIKELY(is_float_any_zero(value)) &&
            has_nonzero_significand_digit(
                detail::make_string_view_from_pointers(source.data() + offset,
                                                       result.ptr),
                flags == std::chars_format::hex)) {
            // A zero from nonzero input is an underflow, which musl's strtold
            // doesn't report for hexfloats (and std::from_chars doesn't
            // either). Fall back to make sure.

            can_fallback = true;
            return detail::unexpected_scan_error(
                scan_error::value_positive_underflow,
                "Floating-point value too small");
        }
        if constexpr (std::is_base_of_v<float_traits_impl_doubledouble<T>,
                                        float_traits<T>>) {
            if (SCN_UNLIKELY(!is_float_any_zero(value) &&
                             std::fabs(value) <
                                 std::numeric_limits<T>::min())) {
                // glibc's strtold, which libstdc++ uses for a double-double
                // long double, rounds an exact half of the smallest
                // subnormal to 2^-970, instead of to zero.
                // Fall back to the custom parser for the subnormal range.

                can_fallback = true;
                return detail::unexpected_scan_error(
                    scan_error::value_positive_underflow,
                    "Floating-point value too small");
            }
        }

        return detail::make_string_view_iterator_from_pointer(source,
                                                              result.ptr);
    }

private:
    kind_type m_kind{};
    unsigned m_options{};
};

}  // namespace

#if SCN_FORCE_STRTOD_FALLBACK
SCN_CLANG_POP  // -Wunused-template, -Wunneeded-member-function
#endif

template <typename T>
scan_expected<std::string_view::iterator> convert_from_chars_traits::convert(
    std::string_view source,
    T& value,
    kind_type kind,
    unsigned options,
    bool& can_fallback)
{
    if constexpr (enabled<char, T>) {
        return convert_from_chars{kind, options}(source, value, can_fallback);
    }
    else {
        SCN_UNREACHABLE;
    }
}

#define SCN_DEFINE_FROM_CHARS_CONVERT(T)                         \
    template SCN_PUBLIC auto convert_from_chars_traits::convert( \
        std::string_view, T&, kind_type, unsigned, bool&)        \
        -> scan_expected<std::string_view::iterator>;

#if SCN_IS_FLOAT_SCANNABLE
SCN_DEFINE_FROM_CHARS_CONVERT(float)
#endif

#if SCN_IS_DOUBLE_SCANNABLE
SCN_DEFINE_FROM_CHARS_CONVERT(double)
#endif

#if SCN_IS_LONG_DOUBLE_SCANNABLE
SCN_DEFINE_FROM_CHARS_CONVERT(long double)
#endif

#if SCN_HAS_STD_F16 && !SCN_DISABLE_TYPE_FLOAT16
SCN_DEFINE_FROM_CHARS_CONVERT(std::float16_t)
#endif

#if SCN_HAS_STD_F32 && !SCN_DISABLE_TYPE_FLOAT32
SCN_DEFINE_FROM_CHARS_CONVERT(std::float32_t)
#endif

#if SCN_HAS_STD_F64 && !SCN_DISABLE_TYPE_FLOAT64
SCN_DEFINE_FROM_CHARS_CONVERT(std::float64_t)
#endif

#if SCN_HAS_STD_F128 && !SCN_DISABLE_TYPE_FLOAT128
SCN_DEFINE_FROM_CHARS_CONVERT(std::float128_t)
#endif

#if SCN_HAS_STD_BF16 && !SCN_DISABLE_TYPE_BFLOAT16
SCN_DEFINE_FROM_CHARS_CONVERT(std::bfloat16_t)
#endif

#undef SCN_DEFINE_FROM_CHARS_CONVERT

#endif  // SCN_HAS_FLOAT_CHARCONV && !SCN_DISABLE_FROM_CHARS

////////////////////////////////////////////////////////////////////
// fast_float-based implementation
// Only for FloatT=(float OR double OR extended-float)
////////////////////////////////////////////////////////////////////

#if SCN_HAS_FAST_FLOAT

namespace {
struct convert_fast_float {
    convert_fast_float(kind_type kind, unsigned options) : m_options(options)
    {
        SCN_EXPECT(kind == kind_type::decimal || kind == kind_type::fixed ||
                   kind == kind_type::scientific);
    }

    template <typename CharT, typename T>
    auto operator()(std::basic_string_view<CharT> source,
                    T& value,
                    bool& can_fallback)
        -> scan_expected<typename std::basic_string_view<CharT>::iterator>
    {
        auto flags =
            static_cast<std::uint64_t>(fast_float::chars_format::no_infnan);
        if (m_options & allow_fixed) {
            flags |=
                static_cast<std::uint64_t>(fast_float::chars_format::fixed);
        }
        if (m_options & allow_scientific) {
            flags |= static_cast<std::uint64_t>(
                fast_float::chars_format::scientific);
        }

        const auto view = cast_source(source);
        const auto result = fast_float::from_chars(
            view.data(), view.data() + view.size(), value,
            static_cast<fast_float::chars_format>(flags));

        if (SCN_UNLIKELY(result.ec == std::errc::invalid_argument)) {
            return detail::unexpected_scan_error(
                scan_error::invalid_scanned_value,
                "Invalid floating-point value");
        }
        if (SCN_UNLIKELY(is_float_positive_infinity(value))) {
            // Got infinity from input that wasn't infinity: an overflow
            can_fallback = false;
            return detail::unexpected_scan_error(
                scan_error::value_positive_overflow,
                "Floating-point value too large");
        }
        if (SCN_UNLIKELY(result.ec == std::errc::result_out_of_range)) {
            if (SCN_UNLIKELY(is_float_any_zero(value))) {
                can_fallback = false;
                return detail::unexpected_scan_error(
                    scan_error::value_positive_underflow,
                    "Floating-point value too small");
            }
            can_fallback = true;
            return detail::unexpected_scan_error(
                scan_error::invalid_scanned_value,
                "Floating-point value out of range");
        }

        return detail::make_string_view_iterator_from_pointer(
            source, reinterpret_cast<const CharT*>(result.ptr));
    }

private:
    template <typename CharT>
    static auto cast_source(std::basic_string_view<CharT> source)
    {
        if constexpr (sizeof(CharT) == 1) {
            return source;
        }
        else if constexpr (sizeof(CharT) == 2) {
            return std::u16string_view{
                reinterpret_cast<const char16_t*>(source.data()),
                source.size()};
        }
        else {
            return std::u32string_view{
                reinterpret_cast<const char32_t*>(source.data()),
                source.size()};
        }
    }

    unsigned m_options{};
};

}  // namespace

template <typename CharT, typename T>
scan_expected<typename std::basic_string_view<CharT>::iterator>
convert_fast_float_traits::convert(std::basic_string_view<CharT> source,
                                   T& value,
                                   kind_type kind,
                                   unsigned options,
                                   bool& can_fallback)
{
    if constexpr (enabled<CharT, T>) {
        return convert_fast_float{kind, options}(source, value, can_fallback);
    }
    else {
        SCN_UNUSED(source);
        SCN_UNUSED(value);
        SCN_UNUSED(kind);
        SCN_UNUSED(options);
        SCN_UNUSED(can_fallback);
        SCN_UNREACHABLE;
    }
}

#define SCN_DEFINE_FAST_FLOAT_CONVERT(T)                         \
    template SCN_PUBLIC auto convert_fast_float_traits::convert( \
        std::string_view, T&, kind_type, unsigned, bool&)        \
        -> scan_expected<std::string_view::iterator>;            \
    template SCN_PUBLIC auto convert_fast_float_traits::convert( \
        std::wstring_view, T&, kind_type, unsigned, bool&)       \
        -> scan_expected<std::wstring_view::iterator>;

#if SCN_IS_FLOAT_SCANNABLE
SCN_DEFINE_FAST_FLOAT_CONVERT(float)
#endif

#if SCN_IS_DOUBLE_SCANNABLE
SCN_DEFINE_FAST_FLOAT_CONVERT(double)
#endif

#if SCN_IS_LONG_DOUBLE_SCANNABLE
SCN_DEFINE_FAST_FLOAT_CONVERT(long double)
#endif

#if SCN_HAS_STD_F16 && !SCN_DISABLE_TYPE_FLOAT16
SCN_DEFINE_FAST_FLOAT_CONVERT(std::float16_t)
#endif

#if SCN_HAS_STD_F32 && !SCN_DISABLE_TYPE_FLOAT32
SCN_DEFINE_FAST_FLOAT_CONVERT(std::float32_t)
#endif

#if SCN_HAS_STD_F64 && !SCN_DISABLE_TYPE_FLOAT64
SCN_DEFINE_FAST_FLOAT_CONVERT(std::float64_t)
#endif

#if SCN_HAS_STD_F128 && !SCN_DISABLE_TYPE_FLOAT128
SCN_DEFINE_FAST_FLOAT_CONVERT(std::float128_t)
#endif

#if SCN_HAS_STD_BF16 && !SCN_DISABLE_TYPE_BFLOAT16
SCN_DEFINE_FAST_FLOAT_CONVERT(std::bfloat16_t)
#endif

#undef SCN_DEFINE_FAST_FLOAT_CONVERT

#endif  // SCN_HAS_FAST_FLOAT

}  // namespace impl::float_conversion

#endif  // any floating-point type enabled

/////////////////////////////////////////////////////////////////
// Integer reader implementation
/////////////////////////////////////////////////////////////////

// With every integer type disabled, this section is compiled but never used, so
// Clang's warnings about unused code are turned off for it
#if SCN_DISABLE_TYPE_SCHAR && SCN_DISABLE_TYPE_SHORT &&      \
    SCN_DISABLE_TYPE_INT && SCN_DISABLE_TYPE_LONG &&         \
    SCN_DISABLE_TYPE_LONG_LONG && SCN_DISABLE_TYPE_INT128 && \
    SCN_DISABLE_TYPE_UCHAR && SCN_DISABLE_TYPE_USHORT &&     \
    SCN_DISABLE_TYPE_UINT && SCN_DISABLE_TYPE_ULONG &&       \
    SCN_DISABLE_TYPE_ULONG_LONG && SCN_DISABLE_TYPE_UINT128
#define SCN_IMPL_NO_INTEGER_TYPES 1
SCN_CLANG_PUSH
SCN_CLANG_IGNORE("-Wunused-template")
SCN_CLANG_IGNORE("-Wunneeded-member-function")
SCN_CLANG_IGNORE("-Wunneeded-internal-declaration")
SCN_CLANG_IGNORE("-Wunused-macros")
#endif  // SCN_DISABLE_TYPE_SCHAR && ...

namespace impl {

namespace {
std::uint64_t get_eight_digits_word(const char* input)
{
    std::uint64_t val{};
    std::memcpy(&val, input, sizeof(std::uint64_t));
    if constexpr (SCN_IS_BIG_ENDIAN) {
        val = byteswap(val);
    }
    return val;
}

constexpr std::uint32_t parse_eight_decimal_digits_unrolled_fast(
    std::uint64_t word)
{
    constexpr std::uint64_t mask = 0x000000FF000000FF;
    constexpr std::uint64_t mul1 =
        0x000F424000000064;  // 100 + (1000000ULL << 32)
    constexpr std::uint64_t mul2 = 0x0000271000000001;  // 1 + (10000ULL << 32)
    word -= 0x3030303030303030;
    word = (word * 10) + (word >> 8);  // val = (val * 2561) >> 8;
    word = (((word & mask) * mul1) + (((word >> 16) & mask) * mul2)) >> 32;
    return static_cast<std::uint32_t>(word);
}

constexpr bool is_word_made_of_eight_decimal_digits_fast(std::uint64_t word)
{
    return !((((word + 0x4646464646464646) | (word - 0x3030303030303030)) &
              0x8080808080808080));
}

void loop_parse_if_eight_decimal_digits(const char*& p,
                                        const char* const end,
                                        std::uint64_t& val)
{
    while (
        std::distance(p, end) >= 8 &&
        is_word_made_of_eight_decimal_digits_fast(get_eight_digits_word(p))) {
        val = val * 100'000'000 + parse_eight_decimal_digits_unrolled_fast(
                                      get_eight_digits_word(p));
        p += 8;
    }
}

const char* parse_decimal_integer_fast_impl(const char* begin,
                                            const char* const end,
                                            std::uint64_t& val)
{
    loop_parse_if_eight_decimal_digits(begin, end, val);

    while (begin != end) {
        const auto digit = char_to_int(*begin);
        if (digit >= 10) {
            break;
        }
        val = 10ull * val + static_cast<std::uint64_t>(digit);
        ++begin;
    }

    return begin;
}

constexpr std::size_t maxdigits_u64_table[] = {
    0,  0,  64, 41, 32, 28, 25, 23, 22, 21, 20, 19, 18, 18, 17, 17, 16, 16, 16,
    16, 15, 15, 15, 15, 14, 14, 14, 14, 14, 14, 14, 13, 13, 13, 13, 13, 13};

SCN_FORCE_INLINE constexpr std::size_t maxdigits_u64(int base)
{
    SCN_EXPECT(base >= 2 && base <= 36);
    return maxdigits_u64_table[static_cast<std::size_t>(base)];
}

// `digits` must not have leading zeroes, and must have exactly
// `maxdigits_u64(base)` digits.
template <typename CharT>
constexpr bool does_max_length_integer_overflow_u64(const CharT* digits,
                                                    int base)
{
    // `max_digits - 1` digits always fit in a uint64_t
    const auto max_digits = maxdigits_u64(base);
    const auto unsigned_base = static_cast<std::uint64_t>(base);
    std::uint64_t high{};
    for (std::size_t i = 0; i + 1 < max_digits; ++i) {
        high = unsigned_base * high +
               static_cast<std::uint64_t>(char_to_int(digits[i]));
    }
    const auto last =
        static_cast<std::uint64_t>(char_to_int(digits[max_digits - 1]));
    return high >
           (std::numeric_limits<std::uint64_t>::max() - last) / unsigned_base;
}

// `val` is the value of the `digits_count` digits starting at `digits`,
// computed in a uint64_t that may have wrapped around.
// `digits` must not have leading zeroes.
template <typename T, typename CharT>
constexpr bool check_integer_overflow(std::uint64_t val,
                                      const CharT* digits,
                                      std::size_t digits_count,
                                      int base,
                                      bool is_negative)
{
    static_assert(sizeof(T) <= sizeof(std::uint64_t));

    const auto max_digits = maxdigits_u64(base);
    if (digits_count > max_digits) {
        return true;
    }
    if (SCN_UNLIKELY(digits_count == max_digits) &&
        does_max_length_integer_overflow_u64(digits, base)) {
        return true;
    }

    // `val` is now known to be exact
    if constexpr (std::is_signed_v<T> || sizeof(T) < sizeof(std::uint64_t)) {
        if (val > static_cast<std::uint64_t>(std::numeric_limits<T>::max()) +
                      static_cast<std::uint64_t>(is_negative)) {
            SCN_UNLIKELY_ATTR
            return true;
        }
    }
    else {
        SCN_UNUSED(is_negative);
    }

    return false;
}

template <typename T, typename Acc>
constexpr T store_result(Acc acc, bool is_negative)
{
    if constexpr (std::is_signed_v<T>) {
        if (is_negative) {
            SCN_MSVC_PUSH
            SCN_MSVC_IGNORE(4146)
            return static_cast<T>(
                -std::numeric_limits<T>::max() -
                static_cast<T>(acc - std::numeric_limits<T>::max()));
            SCN_MSVC_POP
        }
    }
    else {
        SCN_UNUSED(is_negative);
    }

    return static_cast<T>(acc);
}

template <typename T>
auto parse_decimal_integer_fast(std::string_view input,
                                T& val,
                                bool is_negative) -> scan_expected<const char*>
{
    static_assert(sizeof(T) <= sizeof(std::uint64_t));

    std::uint64_t u64val{};
    auto ptr = parse_decimal_integer_fast_impl(
        input.data(), input.data() + input.size(), u64val);

    auto digits_count = static_cast<std::size_t>(ptr - input.data());
    if (SCN_UNLIKELY(check_integer_overflow<T>(
            u64val, input.data(), digits_count, 10, is_negative))) {
        return detail::unexpected_scan_error(
            is_negative ? scan_error::value_negative_overflow
                        : scan_error::value_positive_overflow,
            "Integer overflow");
    }

    val = store_result<T>(u64val, is_negative);
    return ptr;
}

template <typename CharT, typename T>
auto parse_regular_integer(std::basic_string_view<CharT> input,
                           T& val,
                           int base,
                           bool is_negative) -> scan_expected<const CharT*>
{
    std::uint64_t u64val{};
    const CharT* begin = input.data();
    const CharT* const end = input.data() + input.size();

    while (begin != end) {
        const auto digit = char_to_int(*begin);
        if (digit >= base) {
            break;
        }
        u64val = static_cast<std::uint64_t>(base) * u64val +
                 static_cast<std::uint64_t>(digit);
        ++begin;
    }

    auto digits_count = static_cast<std::size_t>(begin - input.data());
    if (SCN_UNLIKELY(check_integer_overflow<T>(
            u64val, input.data(), digits_count, base, is_negative))) {
        return detail::unexpected_scan_error(
            is_negative ? scan_error::value_negative_overflow
                        : scan_error::value_positive_overflow,
            "Integer overflow");
    }

    val = store_result<T>(u64val, is_negative);
    return begin;
}

#if SCN_HAS_INT128
// int128 is parsed with a different algorithm,
// going over the input char-by-char and checking for overflow on each step.
// It's slower, but simpler,
// and we don't have to build separate lookup tables for it.
template <typename CharT, typename T>
auto parse_int128(std::basic_string_view<CharT> input,
                  T& val,
                  int base,
                  bool is_negative) -> scan_expected<const CharT*>
{
    constexpr uint128 uint_max = std::numeric_limits<uint128>::max();
    [[maybe_unused]] constexpr uint128 int_max = uint_max >> uint128{1u};
    [[maybe_unused]] constexpr uint128 abs_int_min = int_max + uint128{1u};

    SCN_GCC_COMPAT_PUSH
    SCN_GCC_COMPAT_IGNORE("-Wsign-conversion")
    auto const [limit_val, max_digit] = [&]() -> std::pair<uint128, uint128> {
        if constexpr (std::is_same_v<T, int128>) {
            if (is_negative) {
                return {abs_int_min / base, abs_int_min % static_cast<T>(base)};
            }
            return {int_max / base, int_max % static_cast<T>(base)};
        }
        else {
            return {uint_max / base, uint_max % static_cast<T>(base)};
        }
    }();

    const CharT* begin = input.data();
    const CharT* const end = input.data() + input.size();
    uint128 acc{};

    while (begin != end) {
        const auto digit = char_to_int(*begin);
        if (SCN_UNLIKELY(digit >= base)) {
            break;
        }
        if (acc < limit_val || (acc == limit_val && digit <= max_digit)) {
            SCN_LIKELY_ATTR
            acc = acc * static_cast<T>(base) + static_cast<T>(digit);
        }
        else {
            return detail::unexpected_scan_error(
                is_negative ? scan_error::value_negative_overflow
                            : scan_error::value_positive_overflow,
                "Integer overflow");
        }
        ++begin;
    }
    SCN_GCC_COMPAT_POP

    val = store_result<T>(acc, is_negative);
    return begin;
}

#if !SCN_DISABLE_TYPE_INT128
template <typename CharT>
auto parse_regular_integer(std::basic_string_view<CharT> input,
                           int128& val,
                           int base,
                           bool is_negative) -> scan_expected<const CharT*>
{
    return parse_int128(input, val, base, is_negative);
}
#endif

#if !SCN_DISABLE_TYPE_UINT128
template <typename CharT>
auto parse_regular_integer(std::basic_string_view<CharT> input,
                           uint128& val,
                           int base,
                           bool is_negative) -> scan_expected<const CharT*>
{
    SCN_EXPECT(!is_negative);
    return parse_int128(input, val, base, is_negative);
}
#endif
#endif  // SCN_HAS_INT128

}  // namespace

template <typename CharT, typename T>
auto parse_integer_value(std::basic_string_view<CharT> source,
                         T& value,
                         sign_type sign,
                         int base)
    -> scan_expected<typename std::basic_string_view<CharT>::iterator>
{
    SCN_EXPECT(!source.empty());
    SCN_EXPECT(std::is_signed_v<T> || sign == sign_type::plus_sign);
    SCN_EXPECT(sign != sign_type::default_sign);
    SCN_EXPECT(base > 0);

    if (char_to_int(source[0]) >= base) {
        SCN_UNLIKELY_ATTR
        return detail::unexpected_scan_error(scan_error::invalid_scanned_value,
                                             "Invalid integer value");
    }

    // Skip leading zeroes
    auto start = source.data();
    const auto end = source.data() + source.size();
    {
        for (; start != end; ++start) {
            if (*start != CharT{'0'}) {
                break;
            }
        }
        if (SCN_UNLIKELY(start == end || char_to_int(*start) >= base)) {
            value = T{0};
            return ranges::next(source.begin(),
                                ranges::distance(source.data(), start));
        }
    }

    if constexpr (std::is_same_v<CharT, char> &&
                  sizeof(T) <= sizeof(std::uint64_t)) {
        if (base == 10) {
            SCN_TRY(ptr, parse_decimal_integer_fast(
                             detail::make_string_view_from_pointers(start, end),
                             value, sign == sign_type::minus_sign));
            return ranges::next(source.begin(),
                                ranges::distance(source.data(), ptr));
        }
    }

    SCN_TRY(ptr, parse_regular_integer(
                     detail::make_string_view_from_pointers(start, end), value,
                     base, sign == sign_type::minus_sign));
    return ranges::next(source.begin(), ranges::distance(source.data(), ptr));
}

template <typename T>
void parse_integer_value_exhaustive_valid(std::string_view source, T& value)
{
    SCN_EXPECT(!source.empty());

    bool negative_sign = false;
    if constexpr (std::is_signed_v<T>) {
        if (source.front() == '-') {
            source = source.substr(1);
            negative_sign = true;
        }
    }
    SCN_ASSERT(!source.empty());
    SCN_ASSERT(char_to_int(source.front()) < 10);

    const char* p = source.data();
    const char* const end = source.data() + source.size();

    std::uint64_t u64val{};
    while (std::distance(p, end) >= 8) {
        SCN_ASSERT(is_word_made_of_eight_decimal_digits_fast(
            get_eight_digits_word(p)));
        u64val =
            u64val * 100'000'000 +
            parse_eight_decimal_digits_unrolled_fast(get_eight_digits_word(p));
        p += 8;
    }

    while (p != end) {
        const auto digit = char_to_int(*p);
        SCN_ASSERT(digit < 10);
        u64val = 10ull * u64val + static_cast<std::uint64_t>(digit);
        ++p;
    }
    SCN_ASSERT(p == end);

    {
        // Unlike parse_integer_value, leading zeroes aren't skipped above
        const auto significant_digits = source.substr(
            std::min(source.find_first_not_of('0'), source.size()));
        SCN_UNUSED(significant_digits);
        SCN_ASSERT(check_integer_overflow<T>(u64val, significant_digits.data(),
                                             significant_digits.size(), 10,
                                             negative_sign) == false);
    }

    value = store_result<T>(u64val, negative_sign);
}

#define SCN_DEFINE_INTEGER_READER_TEMPLATE(CharT, IntT)                    \
    template SCN_PUBLIC auto parse_integer_value(                          \
        std::basic_string_view<CharT> source, IntT& value, sign_type sign, \
        int base)                                                          \
        -> scan_expected<typename std::basic_string_view<CharT>::iterator>;

#if !SCN_DISABLE_TYPE_SCHAR
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, signed char)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, signed char)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              signed char&);
#endif
#if !SCN_DISABLE_TYPE_SHORT
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, short)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, short)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              short&);
#endif
#if !SCN_DISABLE_TYPE_INT
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, int)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, int)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              int&);
#endif
#if !SCN_DISABLE_TYPE_LONG
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, long)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, long)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              long&);
#endif
#if !SCN_DISABLE_TYPE_LONG_LONG
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, long long)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, long long)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              long long&);
#endif
#if !SCN_DISABLE_TYPE_UCHAR
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, unsigned char)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, unsigned char)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              unsigned char&);
#endif
#if !SCN_DISABLE_TYPE_USHORT
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, unsigned short)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, unsigned short)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              unsigned short&);
#endif
#if !SCN_DISABLE_TYPE_UINT
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, unsigned int)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, unsigned int)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              unsigned int&);
#endif
#if !SCN_DISABLE_TYPE_ULONG
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, unsigned long)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, unsigned long)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(std::string_view,
                                                              unsigned long&);
#endif
#if !SCN_DISABLE_TYPE_ULONG_LONG
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, unsigned long long)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, unsigned long long)
template SCN_PUBLIC void parse_integer_value_exhaustive_valid(
    std::string_view,
    unsigned long long&);
#endif

#if SCN_HAS_INT128

#if !SCN_DISABLE_TYPE_INT128
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, int128)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, int128)
// no parse_integer_value_exhaustive_valid
#endif

#if !SCN_DISABLE_TYPE_UINT128
SCN_DEFINE_INTEGER_READER_TEMPLATE(char, uint128)
SCN_DEFINE_INTEGER_READER_TEMPLATE(wchar_t, uint128)
// no parse_integer_value_exhaustive_valid
#endif

#endif  // SCN_HAS_INT128

#undef SCN_DEFINE_INTEGER_READER_TEMPLATE
}  // namespace impl

#ifdef SCN_IMPL_NO_INTEGER_TYPES
SCN_CLANG_POP
#undef SCN_IMPL_NO_INTEGER_TYPES
#endif

/////////////////////////////////////////////////////////////////
// vscan implementation
/////////////////////////////////////////////////////////////////

namespace {
template <typename CharT>
constexpr bool is_simple_single_argument_format_string(
    std::basic_string_view<CharT> format)
{
    if (format.size() != 2) {
        return false;
    }
    return format[0] == CharT{'{'} && format[1] == CharT{'}'};
}

// Whether `format` may be "{:...}".
// parse_single_argument_specs checks the rest.
template <typename CharT>
constexpr bool is_single_argument_with_specs_format_string(
    std::basic_string_view<CharT> format)
{
    return format.size() >= 4 && format[0] == CharT{'{'} &&
           format[1] == CharT{':'} && format.back() == CharT{'}'};
}

template <typename CharT>
scan_expected<std::ptrdiff_t> scan_simple_single_argument(
    std::basic_string_view<CharT> source,
    basic_scan_args<detail::default_context<CharT>> args,
    basic_scan_arg<detail::default_context<CharT>>& arg,
    detail::locale_ref loc = {})
{
    if (SCN_UNLIKELY(!arg)) {
        return detail::unexpected_scan_error(scan_error::invalid_format_string,
                                             "Argument #0 not found");
    }

    auto reader =
        impl::default_arg_reader<impl::basic_contiguous_scan_context<CharT>>{
            ranges::subrange<const CharT*>{source.data(),
                                           source.data() + source.size()},
            SCN_MOVE(args), loc};
    SCN_TRY(it, arg.visit(SCN_MOVE(reader)));
    return ranges::distance(source.data(), it);
}

template <typename CharT>
scan_expected<std::ptrdiff_t> scan_simple_single_argument(
    typename detail::basic_scan_buffer<
        detail::type_identity_t<CharT>>::range_type source,
    basic_scan_args<detail::default_context<CharT>> args,
    basic_scan_arg<detail::default_context<CharT>>& arg,
    detail::locale_ref loc = {})
{
    if (SCN_UNLIKELY(!arg)) {
        return detail::unexpected_scan_error(scan_error::invalid_format_string,
                                             "Argument #0 not found");
    }

    SCN_EXPECT(source.begin().stores_parent());
    auto reader = impl::default_arg_reader<detail::default_context<CharT>>{
        source, SCN_MOVE(args), loc};
    SCN_TRY(it, arg.visit(SCN_MOVE(reader)));
    return it.position() - source.begin().position();
}

// Parses the specs of `format` into `specs`. `format` must have passed
// is_single_argument_with_specs_format_string.
// Returns false if `format` has more than one replacement field, if parsing
// fails, or if the argument is missing or custom. The caller then falls back
// to format_handler, which reports any error.
template <typename CharT, typename Context>
bool parse_single_argument_specs(std::basic_string_view<CharT> format,
                                 const basic_scan_arg<Context>& arg,
                                 detail::format_specs& specs)
{
    if (!arg || detail::get_arg_type(arg) == detail::arg_type::custom_type) {
        return false;
    }

    auto handler = detail::specs_checker<detail::specs_setter>{
        detail::specs_setter{specs}, detail::get_arg_type(arg)};
    const auto end = detail::parse_format_specs(
        format.data() + 2, format.data() + format.size(), handler);
    return handler.get_error() && end == format.data() + format.size() - 1;
}

template <typename CharT>
scan_expected<std::ptrdiff_t> scan_single_argument_with_specs(
    std::basic_string_view<CharT> source,
    basic_scan_arg<detail::default_context<CharT>>& arg,
    const detail::format_specs& specs,
    detail::locale_ref loc)
{
    auto reader = impl::arg_reader<impl::basic_contiguous_scan_context<CharT>>{
        ranges::subrange<const CharT*>{source.data(),
                                       source.data() + source.size()},
        specs, loc};
    SCN_TRY(it, arg.visit(SCN_MOVE(reader)));
    return ranges::distance(source.data(), it);
}

template <typename CharT>
scan_expected<std::ptrdiff_t> scan_single_argument_with_specs(
    typename detail::basic_scan_buffer<
        detail::type_identity_t<CharT>>::range_type source,
    basic_scan_arg<detail::default_context<CharT>>& arg,
    const detail::format_specs& specs,
    detail::locale_ref loc)
{
    SCN_EXPECT(source.begin().stores_parent());
    auto reader =
        impl::arg_reader<detail::default_context<CharT>>{source, specs, loc};
    SCN_TRY(it, arg.visit(SCN_MOVE(reader)));
    return it.position() - source.begin().position();
}

template <typename Context, typename ID, typename Handler>
auto get_arg(Context& ctx, ID id, Handler& handler)
{
    auto arg = ctx.arg(id);
    if (SCN_UNLIKELY(!arg)) {
        handler.on_error("Argument ID out of range");
    }
    return arg;
}

struct auto_id {};

template <typename Context>
class specs_handler : public detail::specs_setter {
public:
    using char_type = typename Context::char_type;

    constexpr specs_handler(detail::format_specs& specs,
                            basic_scan_parse_context<char_type>& parse_ctx,
                            Context& ctx)
        : detail::specs_setter(specs), m_parse_ctx(parse_ctx), m_ctx(ctx)
    {
    }

private:
    constexpr auto get_arg(auto_id)
    {
        return get_arg(m_ctx, m_parse_ctx.next_arg_id(), *this);
    }

    constexpr auto get_arg(std::size_t arg_id)
    {
        m_parse_ctx.check_arg_id(arg_id);
        return get_arg(m_ctx, arg_id, *this);
    }

    basic_scan_parse_context<char_type>& m_parse_ctx;
    Context& m_ctx;
};

struct format_handler_base {
    format_handler_base(std::size_t argcount) : args_count(argcount)
    {
        if (SCN_UNLIKELY(args_count >= 64)) {
            visited_args_upper.resize((args_count - 64 + 7) / 8);
        }
    }

    void check_args_exhausted()
    {
        {
            const auto args_count_lower64 = args_count >= 64 ? 64 : args_count;
            const std::uint64_t mask =
                args_count_lower64 == 64
                    ? std::numeric_limits<std::uint64_t>::max()
                    : (1ull << args_count_lower64) - 1;

            if (visited_args_lower64 != mask) {
                return on_error({scan_error::invalid_format_string,
                                 "Argument list not exhausted"});
            }
        }

        if (args_count < 64) {
            return;
        }

        auto remaining_args_count = args_count - 64;
        for (auto visited : visited_args_upper) {
            const auto bits = std::min(remaining_args_count, std::size_t{8});
            const auto mask = static_cast<std::uint8_t>((1u << bits) - 1u);
            if (visited != mask) {
                return on_error({scan_error::invalid_format_string,
                                 "Argument list not exhausted"});
            }
            remaining_args_count -= bits;
        }
    }

    void on_error(const char* msg)
    {
        SCN_UNLIKELY_ATTR
        on_error({scan_error::invalid_format_string, msg});
    }
    void on_error(scan_error err)
    {
        // Keep the first error: later ones tend to be less specific
        // consequences of it
        if (error) {
            error = unexpected(err);
        }
    }

    SCN_NODISCARD scan_expected<void> get_error() const
    {
        return error;
    }

    SCN_NODISCARD bool has_arg_been_visited(std::size_t id)
    {
        if (SCN_UNLIKELY(id >= args_count)) {
            on_error({scan_error::invalid_format_string,
                      "Argument ID out of range"});
            return false;
        }

        if (SCN_LIKELY(id < 64)) {
            return (visited_args_lower64 >> id) & 1ull;
        }

        id -= 64;
        return (visited_args_upper[id / 8] >> (id % 8)) & 1ull;
    }

    void set_arg_as_visited(std::size_t id)
    {
        if (SCN_UNLIKELY(id >= args_count)) {
            on_error({scan_error::invalid_format_string,
                      "Argument ID out of range"});
            return;
        }

        if (SCN_UNLIKELY(has_arg_been_visited(id))) {
            on_error({scan_error::invalid_format_string,
                      "Argument with this ID has already been scanned"});
        }

        if (SCN_LIKELY(id < 64u)) {
            visited_args_lower64 |= (1ull << id);
            return;
        }

        id -= 64u;
        visited_args_upper[id / 8u] |=
            static_cast<std::uint8_t>(1u << (id % 8u));
    }

    std::size_t args_count;
    scan_expected<void> error{};
    std::uint64_t visited_args_lower64{0};
    std::vector<std::uint8_t> visited_args_upper{};
};

template <typename CharT>
struct simple_context_wrapper {
    using context_type = detail::default_context<CharT>;

    simple_context_wrapper(
        typename detail::basic_scan_buffer<CharT>::range_type& source,
        basic_scan_args<detail::default_context<CharT>> args,
        detail::locale_ref loc)
        : ctx(source, SCN_MOVE(args), loc)
    {
    }

    detail::default_context<CharT>& get()
    {
        return ctx;
    }
    detail::default_context<CharT>& get_custom()
    {
        return ctx;
    }

    detail::default_context<CharT> ctx;
};

template <typename CharT>
struct contiguous_context_wrapper {
    using context_type = impl::basic_contiguous_scan_context<CharT>;

    contiguous_context_wrapper(
        ranges::subrange<const CharT*> source,
        basic_scan_args<detail::default_context<CharT>> args,
        detail::locale_ref loc)
        : contiguous_ctx(source, args, loc)
    {
    }

    context_type& get()
    {
        return contiguous_ctx;
    }
    detail::default_context<CharT>& get_custom()
    {
        using iterator = typename detail::basic_scan_buffer<CharT>::iterator;
        auto begin =
            iterator{detail::make_string_view_from_pointers<CharT>(
                         contiguous_ctx.original_begin(), contiguous_ctx.end()),
                     std::distance(contiguous_ctx.original_begin(),
                                   contiguous_ctx.begin())};
        if (!custom_ctx) {
            custom_ctx.emplace(begin, ranges::default_sentinel,
                               contiguous_ctx.args(), contiguous_ctx.locale());
        }
        else {
            custom_ctx->advance_to(begin);
        }
        return *custom_ctx;
    }

    context_type contiguous_ctx;
    std::optional<detail::default_context<CharT>> custom_ctx{std::nullopt};
};

template <bool Contiguous, typename CharT>
using context_wrapper_t = std::conditional_t<Contiguous,
                                             contiguous_context_wrapper<CharT>,
                                             simple_context_wrapper<CharT>>;

template <bool Contiguous, typename CharT>
struct format_handler : format_handler_base {
    using context_wrapper_type = context_wrapper_t<Contiguous, CharT>;
    using context_type = typename context_wrapper_type::context_type;
    using char_type = typename context_type::char_type;
    using format_type = std::basic_string_view<char_type>;

    using parse_context_type = typename context_type::parse_context_type;
    using args_type = basic_scan_args<detail::default_context<char_type>>;
    using arg_type = basic_scan_arg<detail::default_context<char_type>>;

    template <typename Source>
    format_handler(Source&& source,
                   format_type format,
                   args_type args,
                   detail::locale_ref loc,
                   std::size_t argcount)
        : format_handler_base{argcount},
          parse_ctx{source_tag<Source&&>, format},
          ctx{SCN_FWD(source), SCN_MOVE(args), SCN_MOVE(loc)}
    {
    }

    void on_literal_text(const char_type* begin, const char_type* end)
    {
        // The format string parser keeps calling this after an error.
        // Matching more literal text can't change the result of the scan, but
        // skipping whitespace would read from the source, and wait for input if
        // the source is interactive.
        if (!get_error()) {
            return;
        }

        while (begin != end) {
            auto [after_cp_it, cp, is_space] = impl::is_first_char_space(
                detail::make_string_view_from_pointers(begin, end));
            if (cp == detail::invalid_code_point) {
                SCN_UNLIKELY_ATTR
                return on_error({scan_error::invalid_format_string,
                                 "Invalid encoding in format string"});
            }
            if (is_space) {
                // Skip all whitespace in input (possibly none, even at EOF)
                get_ctx().advance_to(
                    impl::read_while_classic_space(get_ctx().range()));
                // And, skip all whitespace in the format string
                begin = detail::to_address(impl::read_while_classic_space(
                    detail::make_string_view_from_pointers(
                        detail::to_address(after_cp_it),
                        detail::to_address(end))));
                continue;
            }

            // The context is advanced only after every code unit of the code
            // point has matched, so that a mismatch leaves the source at the
            // start of the code point
            const auto cp_end = detail::to_address(after_cp_it);
            auto it = get_ctx().begin();
            for (; begin != cp_end; ++begin, ++it) {
                if (impl::is_range_eof(it, get_ctx().end())) {
                    SCN_UNLIKELY_ATTR
                    return on_error(
                        {scan_error::end_of_input, "Unexpected end of source"});
                }
                if (*it != *begin) {
                    SCN_UNLIKELY_ATTR
                    return on_error({scan_error::invalid_literal,
                                     "Unexpected literal character in source"});
                }
            }
            get_ctx().advance_to(it);
        }
    }

    std::size_t on_arg_id()
    {
        const auto id = parse_ctx.next_arg_id();
        forward_parse_context_error();
        return id;
    }
    std::size_t on_arg_id(std::size_t id)
    {
        parse_ctx.check_arg_id(id);
        forward_parse_context_error();
        return id;
    }

    void forward_parse_context_error()
    {
        if (auto e = parse_ctx.get_error(); SCN_UNLIKELY(!e)) {
            on_error(e.error());
        }
    }

    template <typename Visitor>
    void on_visit_scan_arg(Visitor&& visitor, arg_type arg)
    {
        if (!get_error() || !arg) {
            SCN_UNLIKELY_ATTR
            return;
        }

        auto r = arg.visit(SCN_FWD(visitor));
        if (SCN_UNLIKELY(!r)) {
            on_error(r.error());
        }
        else {
            get_ctx().advance_to(*r);
        }
    }

    void on_replacement_field(std::size_t arg_id, const char_type*)
    {
        auto arg = get_arg(get_ctx(), arg_id, *this);
        set_arg_as_visited(arg_id);

        on_visit_scan_arg(
            impl::default_arg_reader<context_type>{
                get_ctx().range(), get_ctx().args(), get_ctx().locale()},
            arg);
    }

    const char_type* on_format_specs(std::size_t arg_id,
                                     const char_type* begin,
                                     const char_type* end)
    {
        auto arg = get_arg(get_ctx(), arg_id, *this);
        set_arg_as_visited(arg_id);

        if (detail::get_arg_type(arg) == detail::arg_type::custom_type) {
            parse_ctx.advance_to(begin);
            on_visit_scan_arg(
                impl::custom_reader<detail::default_context<char_type>>{
                    parse_ctx, get_custom_ctx()},
                arg);
            return parse_ctx.begin();
        }

        auto specs = detail::format_specs{};
        detail::specs_checker<specs_handler<context_type>> handler{
            specs_handler<context_type>{specs, parse_ctx, get_ctx()},
            detail::get_arg_type(arg)};

        begin = detail::parse_format_specs(begin, end, handler);
        if (auto e = handler.get_error(); SCN_UNLIKELY(!e)) {
            on_error(e.error());
            return parse_ctx.begin();
        }
        if (begin == end || *begin != char_type{'}'}) {
            SCN_UNLIKELY_ATTR
            on_error({scan_error::invalid_format_string,
                      "Missing '}' in format string"});
            return parse_ctx.begin();
        }
        parse_ctx.advance_to(begin);

        on_visit_scan_arg(
            impl::arg_reader<context_type>{get_ctx().range(), specs,
                                           get_ctx().locale()},
            arg);
        return parse_ctx.begin();
    }

    context_type& get_ctx()
    {
        return ctx.get();
    }
    auto& get_custom_ctx()
    {
        return ctx.get_custom();
    }

    parse_context_type parse_ctx;
    context_wrapper_type ctx;
};

template <typename CharT, typename Handler>
scan_expected<std::ptrdiff_t> vscan_parse_format_string(
    std::basic_string_view<CharT> format,
    Handler& handler)
{
    const auto beg = handler.get_ctx().begin();
    detail::parse_format_string<false>(format, handler);
    if (auto err = handler.get_error(); SCN_UNLIKELY(!err)) {
        return unexpected(err.error());
    }
    return ranges::distance(beg, handler.get_ctx().begin());
}

template <typename CharT>
scan_expected<std::ptrdiff_t> vscan_internal(
    std::basic_string_view<CharT> source,
    std::basic_string_view<CharT> format,
    const basic_scan_args<detail::default_context<CharT>>& args,
    detail::locale_ref loc = {})
{
    const auto argcount = args.size();
    if (is_simple_single_argument_format_string(format) && argcount == 1) {
        auto arg = args.get(0);
        return scan_simple_single_argument(source, args, arg, loc);
    }
    if (is_single_argument_with_specs_format_string(format) && argcount == 1) {
        auto arg = args.get(0);
        if (auto specs = detail::format_specs{};
            parse_single_argument_specs(format, arg, specs)) {
            return scan_single_argument_with_specs(source, arg, specs, loc);
        }
    }

    auto handler = format_handler<true, CharT>{
        ranges::subrange<const CharT*>{source.data(),
                                       source.data() + source.size()},
        format, args, SCN_MOVE(loc), argcount};
    return vscan_parse_format_string(format, handler);
}

// Calls `scan`, which returns the number of code units it consumed from
// `source`, and then syncs the buffer of `source` with its underlying source.
// After a successful scan, the buffer is synced to where the scan ended,
// and after a failed one, back to where it began. A scan nested in another scan
// from the same buffer (e.g., a custom scanner that scans `ctx.range()`)
// doesn't sync, because the outer scan still reads from the buffer.
// A nested scan from another buffer over the same `FILE` or stream
// fails with `invalid_source_state`.
template <typename CharT, typename Scan>
scan_expected<std::ptrdiff_t> scan_and_sync_buffer(
    typename detail::basic_scan_buffer<
        detail::type_identity_t<CharT>>::range_type source,
    Scan&& scan)
{
    auto& buffer = *source.begin().parent();
    if (auto e = buffer.get_source_error(); SCN_UNLIKELY(!e)) {
        return unexpected(e.error());
    }

    if (buffer.is_scanning()) {
        auto chars_scanned = SCN_FWD(scan)();
        if (auto e = buffer.get_source_error(); SCN_UNLIKELY(!e)) {
            return unexpected(e.error());
        }
        return chars_scanned;
    }

    if (const auto* identity = buffer.source_identity();
        identity != nullptr && detail::source_use_guard::is_in_use(identity)) {
        return detail::unexpected_scan_error(
            scan_error::invalid_source_state,
            detail::nested_source_scan_message);
    }
    const detail::source_use_guard use_guard{buffer.source_identity()};

    struct scanning_guard {
        explicit scanning_guard(detail::basic_scan_buffer<CharT>& b) : buffer(b)
        {
            buffer.set_scanning(true);
        }
        ~scanning_guard()
        {
            buffer.set_scanning(false);
        }
        scanning_guard(const scanning_guard&) = delete;
        scanning_guard& operator=(const scanning_guard&) = delete;
        scanning_guard(scanning_guard&&) = delete;
        scanning_guard& operator=(scanning_guard&&) = delete;

        detail::basic_scan_buffer<CharT>& buffer;
    };

    const auto begin_position = source.begin().position();
    const auto run_scan = [&]() -> scan_expected<std::ptrdiff_t> {
        const scanning_guard guard{buffer};
        return SCN_FWD(scan)();
    };
#if SCN_HAS_EXCEPTIONS
    // An exception can come from user code (a custom scanner, or the iterator
    // of a source range). The buffer is synced back to where the scan began,
    // so that the source gets back what the scan read, and then the exception
    // is rethrown. An exception from that sync is dropped, so that the original
    // one is the one rethrown.
    const scan_expected<std::ptrdiff_t> chars_scanned = [&]() {
        try {
            return run_scan();
        }
        catch (...) {
            try {
                static_cast<void>(buffer.sync(begin_position));
            }
#if SCN_STDLIB_GLIBCXX
            catch (abi::__forced_unwind&) {
                throw;
            }
#endif
            catch (...) {
            }
            throw;
        }
    }();
#else   // SCN_HAS_EXCEPTIONS
    const scan_expected<std::ptrdiff_t> chars_scanned = run_scan();
#endif  // SCN_HAS_EXCEPTIONS

    // A read error fails the scan, even if the values were scanned
    // successfully from what was read before it
    const bool failed = !chars_scanned || !buffer.get_source_error();

    auto sync_position = begin_position;
    if (!failed) {
        sync_position += *chars_scanned;
    }
    if (SCN_UNLIKELY(!buffer.sync(sync_position))) {
        return detail::unexpected_scan_error(
            scan_error::invalid_source_state,
            "Failed to sync with underlying source");
    }

    if (auto e = buffer.get_source_error(); SCN_UNLIKELY(!e)) {
        return unexpected(e.error());
    }

    return chars_scanned;
}

template <typename CharT>
scan_expected<std::ptrdiff_t> vscan_internal(
    typename detail::basic_scan_buffer<
        detail::type_identity_t<CharT>>::range_type source,
    std::basic_string_view<CharT> format,
    const basic_scan_args<detail::default_context<CharT>>& args,
    detail::locale_ref loc = {})
{
    if (!source.begin().stores_parent()) {
        return vscan_internal(source.begin().contiguous_segment(), format, args,
                              loc);
    }

    return scan_and_sync_buffer<CharT>(source, [&]() {
        const auto argcount = args.size();
        if (is_simple_single_argument_format_string(format) && argcount == 1) {
            auto arg = args.get(0);
            return scan_simple_single_argument(source, args, arg, loc);
        }
        if (is_single_argument_with_specs_format_string(format) &&
            argcount == 1) {
            auto arg = args.get(0);
            if (auto specs = detail::format_specs{};
                parse_single_argument_specs(format, arg, specs)) {
                return scan_single_argument_with_specs<CharT>(source, arg,
                                                              specs, loc);
            }
        }

        auto handler =
            format_handler<false, CharT>{source, format, args, loc, argcount};
        return vscan_parse_format_string(format, handler);
    });
}

template <typename CharT>
scan_expected<std::ptrdiff_t> vscan_value_internal(
    std::basic_string_view<CharT> source,
    basic_scan_arg<detail::default_context<CharT>>& arg)
{
    return scan_simple_single_argument(source, {}, arg);
}

template <typename CharT>
scan_expected<std::ptrdiff_t> vscan_value_internal(
    typename detail::basic_scan_buffer<
        detail::type_identity_t<CharT>>::range_type source,
    basic_scan_arg<detail::default_context<CharT>>& arg)
{
    if (!source.begin().stores_parent()) {
        return vscan_value_internal(source.begin().contiguous_segment(), arg);
    }

    return scan_and_sync_buffer<CharT>(
        source, [&]() { return scan_simple_single_argument(source, {}, arg); });
}
}  // namespace

namespace detail {
template <typename T>
auto scan_int_impl(std::string_view source, T& value, int base)
    -> scan_expected<std::string_view::iterator>
{
    if (SCN_UNLIKELY(base != 0 && (base < 2 || base > 36))) {
        return detail::unexpected_scan_error(scan_error::invalid_format_string,
                                             "Invalid base for scan_int");
    }

    SCN_TRY(beg, impl::skip_classic_whitespace(source).transform_error(
                     impl::make_eof_scan_error));
    auto reader = impl::reader_impl_for_int<char>{};
    return reader.read_default_with_base(ranges::subrange{beg, source.end()},
                                         value, base);
}

template <typename T>
auto scan_int_exhaustive_valid_impl(std::string_view source) -> T
{
    T value{};
    impl::parse_integer_value_exhaustive_valid(source, value);
    return value;
}

}  // namespace detail

SCN_PUBLIC vscan_result<stdin_tag_t> vinput(std::string_view format,
                                            scan_args args)
{
    return detail::vscan_generic(stdin_tag, format, SCN_MOVE(args));
}

template <typename Locale, typename>
SCN_PUBLIC vscan_result<stdin_tag_t> vinput(const Locale& loc,
                                            std::string_view format,
                                            scan_args args)
{
    return detail::vscan_localized_generic(loc, stdin_tag, format,
                                           SCN_MOVE(args));
}

#if !SCN_DISABLE_LOCALE
template SCN_PUBLIC auto vinput<std::locale, void>(const std::locale&,
                                                   std::string_view,
                                                   scan_args)
    -> vscan_result<stdin_tag_t>;
#endif

namespace detail {

SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_impl(std::string_view source,
                                                    std::string_view format,
                                                    const scan_args& args)
{
    return vscan_internal(source, format, args);
}
SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_impl(
    scan_buffer::range_type source,
    std::string_view format,
    const scan_args& args)
{
    return vscan_internal(source, format, args);
}

SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_impl(std::wstring_view source,
                                                    std::wstring_view format,
                                                    const wscan_args& args)
{
    return vscan_internal(source, format, args);
}
SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_impl(
    wscan_buffer::range_type source,
    std::wstring_view format,
    const wscan_args& args)
{
    return vscan_internal(source, format, args);
}

#if !SCN_DISABLE_LOCALE
template <typename Locale>
scan_expected<std::ptrdiff_t> vscan_localized_impl(const Locale& loc,
                                                   std::string_view source,
                                                   std::string_view format,
                                                   const scan_args& args)
{
    return vscan_internal(source, format, args, detail::locale_ref{loc});
}
template <typename Locale>
scan_expected<std::ptrdiff_t> vscan_localized_impl(
    const Locale& loc,
    scan_buffer::range_type source,
    std::string_view format,
    const scan_args& args)
{
    return vscan_internal(source, format, args, detail::locale_ref{loc});
}

template <typename Locale>
scan_expected<std::ptrdiff_t> vscan_localized_impl(const Locale& loc,
                                                   std::wstring_view source,
                                                   std::wstring_view format,
                                                   const wscan_args& args)
{
    return vscan_internal(source, format, args, detail::locale_ref{loc});
}
template <typename Locale>
scan_expected<std::ptrdiff_t> vscan_localized_impl(
    const Locale& loc,
    wscan_buffer::range_type source,
    std::wstring_view format,
    const wscan_args& args)
{
    return vscan_internal(source, format, args, detail::locale_ref{loc});
}

template SCN_PUBLIC auto vscan_localized_impl<std::locale>(const std::locale&,
                                                           std::string_view,
                                                           std::string_view,
                                                           const scan_args&)
    -> scan_expected<std::ptrdiff_t>;
template SCN_PUBLIC auto vscan_localized_impl<std::locale>(
    const std::locale&,
    scan_buffer::range_type,
    std::string_view,
    const scan_args&) -> scan_expected<std::ptrdiff_t>;
template SCN_PUBLIC auto vscan_localized_impl<std::locale>(const std::locale&,
                                                           std::wstring_view,
                                                           std::wstring_view,
                                                           const wscan_args&)
    -> scan_expected<std::ptrdiff_t>;
template SCN_PUBLIC auto vscan_localized_impl<std::locale>(
    const std::locale&,
    wscan_buffer::range_type,
    std::wstring_view,
    const wscan_args&) -> scan_expected<std::ptrdiff_t>;
#endif

SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_value_impl(
    std::string_view source,
    basic_scan_arg<scan_context>& arg)
{
    return vscan_value_internal(source, arg);
}
SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_value_impl(
    scan_buffer::range_type source,
    basic_scan_arg<scan_context>& arg)
{
    return vscan_value_internal(source, arg);
}

SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_value_impl(
    std::wstring_view source,
    basic_scan_arg<wscan_context>& arg)
{
    return vscan_value_internal(source, arg);
}
SCN_PUBLIC scan_expected<std::ptrdiff_t> vscan_value_impl(
    wscan_buffer::range_type source,
    basic_scan_arg<wscan_context>& arg)
{
    return vscan_value_internal(source, arg);
}

#if !SCN_DISABLE_TYPE_SCHAR
template SCN_PUBLIC auto scan_int_impl(std::string_view, signed char&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> signed char;
#endif
#if !SCN_DISABLE_TYPE_SHORT
template SCN_PUBLIC auto scan_int_impl(std::string_view, short&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> short;
#endif
#if !SCN_DISABLE_TYPE_INT
template SCN_PUBLIC auto scan_int_impl(std::string_view, int&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> int;
#endif
#if !SCN_DISABLE_TYPE_LONG
template SCN_PUBLIC auto scan_int_impl(std::string_view, long&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> long;
#endif
#if !SCN_DISABLE_TYPE_LONG_LONG
template SCN_PUBLIC auto scan_int_impl(std::string_view, long long&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> long long;
#endif
#if !SCN_DISABLE_TYPE_UCHAR
template SCN_PUBLIC auto scan_int_impl(std::string_view, unsigned char&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> unsigned char;
#endif
#if !SCN_DISABLE_TYPE_USHORT
template SCN_PUBLIC auto scan_int_impl(std::string_view, unsigned short&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> unsigned short;
#endif
#if !SCN_DISABLE_TYPE_UINT
template SCN_PUBLIC auto scan_int_impl(std::string_view, unsigned int&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> unsigned int;
#endif
#if !SCN_DISABLE_TYPE_ULONG
template SCN_PUBLIC auto scan_int_impl(std::string_view, unsigned long&, int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> unsigned long;
#endif
#if !SCN_DISABLE_TYPE_ULONG_LONG
template SCN_PUBLIC auto scan_int_impl(std::string_view,
                                       unsigned long long&,
                                       int)
    -> scan_expected<std::string_view::iterator>;
template SCN_PUBLIC auto scan_int_exhaustive_valid_impl(std::string_view)
    -> unsigned long long;
#endif

#if SCN_HAS_INT128

#if !SCN_DISABLE_TYPE_INT128
template SCN_PUBLIC auto scan_int_impl(std::string_view, int128&, int)
    -> scan_expected<std::string_view::iterator>;
#endif

#if !SCN_DISABLE_TYPE_UINT128
template SCN_PUBLIC auto scan_int_impl(std::string_view, uint128&, int)
    -> scan_expected<std::string_view::iterator>;
#endif

#endif

///////////////////////////////////////////////////////////////////////////////
// <chrono> scanning
///////////////////////////////////////////////////////////////////////////////

#if !SCN_DISABLE_CHRONO

template <typename T>
struct datetime_setter;

template <>
struct datetime_setter<std::tm> {
    template <typename Handler>
    static void set_subsec(Handler& h, std::tm&, setter_state&, double)
    {
        h.set_error({scan_error::invalid_format_string,
                     "Subsecond precision not supported with std::tm"});
    }

    template <typename Handler>
    static void set_sec(Handler& h, std::tm& t, setter_state& st, int s)
    {
        if (SCN_UNLIKELY(s < 0 || s > 60)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %S"});
        }
        t.tm_sec = s;
        st.set_sec(h);
    }
    template <typename Handler>
    static void set_min(Handler& h, std::tm& t, setter_state& st, int m)
    {
        if (SCN_UNLIKELY(m < 0 || m > 59)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %M"});
        }
        t.tm_min = m;
        st.set_min(h);
    }
    template <typename Handler>
    static void set_hour24(Handler& hdl, std::tm& t, setter_state& st, int h)
    {
        if (SCN_UNLIKELY(h < 0 || h > 23)) {
            return hdl.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %H"});
        }
        t.tm_hour = h;
        st.set_hour24(hdl);
    }
    template <typename Handler>
    static void set_hour12(Handler& hdl, std::tm& t, setter_state& st, int h)
    {
        if (SCN_UNLIKELY(h < 1 || h > 12)) {
            return hdl.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %I"});
        }
        t.tm_hour = h;
        st.set_hour12(hdl);
    }
    template <typename Handler>
    static void set_mday(Handler& h, std::tm& t, setter_state& st, int d)
    {
        if (SCN_UNLIKELY(d < 1 || d > 31)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %d"});
        }
        t.tm_mday = d;
        st.set_mday(h);
    }
    template <typename Handler>
    static void set_mon(Handler& h, std::tm& t, setter_state& st, int m)
    {
        if (SCN_UNLIKELY(m < 1 || m > 12)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %m"});
        }
        t.tm_mon = m - 1;
        st.set_mon(h);
    }
    template <typename Handler>
    static void set_full_year(Handler& h, std::tm& t, setter_state& st, int y)
    {
        if (SCN_UNLIKELY(y < std::numeric_limits<int>::min() + 1900)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %Y"});
        }
        t.tm_year = y - 1900;
        st.set_full_year(h);
    }
    template <typename Handler>
    static void set_century(Handler& h, std::tm&, setter_state& st, int c)
    {
        if (SCN_UNLIKELY(c < 0 || c > 99)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %C"});
        }
        st.century_value = static_cast<unsigned char>(c);
        st.set_century(h);
    }
    template <typename Handler>
    static void set_short_year(Handler& h, std::tm&, setter_state& st, int y)
    {
        if (SCN_UNLIKELY(y < 0 || y > 99)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %y"});
        }
        st.short_year_value = static_cast<unsigned char>(y);
        st.set_short_year(h);
    }
    template <typename Handler>
    static void set_wday(Handler& h, std::tm& t, setter_state& st, int d)
    {
        if (SCN_UNLIKELY(d < 0 || d > 6)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %w"});
        }
        t.tm_wday = d;
        st.set_wday(h);
    }
    template <typename Handler>
    static void set_yday(Handler& h, std::tm& t, setter_state& st, int d)
    {
        if (SCN_UNLIKELY(d < 0 || d > 365)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %j"});
        }
        t.tm_yday = d;
        st.set_yday(h);
    }

    template <typename Handler>
    static void set_tz_offset(Handler& h,
                              std::tm& t,
                              setter_state&,
                              std::chrono::minutes o)
    {
        if constexpr (mp_valid<tm_gmtoff, std::tm>::value) {
            assign_gmtoff(t,
                          std::chrono::duration_cast<std::chrono::seconds>(o));
        }
        else {
            return h.set_error(
                {scan_error::invalid_format_string, "tm_gmtoff not supported"});
        }
    }

    template <typename Handler>
    static void set_tz_name(Handler& h,
                            std::tm&,
                            setter_state&,
                            const std::string&)
    {
        return h.set_error(
            {scan_error::invalid_format_string, "tm_zone not supported"});
    }

    static void handle_am_pm(std::tm& t, setter_state& st)
    {
        return st.handle_am_pm(t.tm_hour);
    }

    static void handle_short_year_and_century(std::tm& t, setter_state& st)
    {
        st.handle_short_year_and_century(t.tm_year, 1900);
    }
};

template <>
struct datetime_setter<datetime_components> {
    template <typename Handler>
    static void set_subsec(Handler& h,
                           datetime_components& t,
                           setter_state& st,
                           double s)
    {
        SCN_EXPECT(s >= 0.0 && s < 1.0);
        t.subsec = s;
        st.set_subsec(h);
    }
    template <typename Handler>
    static void set_sec(Handler& h,
                        datetime_components& t,
                        setter_state& st,
                        int s)
    {
        if (SCN_UNLIKELY(s < 0 || s > 60)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %S"});
        }
        t.sec = s;
        st.set_sec(h);
    }
    template <typename Handler>
    static void set_min(Handler& h,
                        datetime_components& t,
                        setter_state& st,
                        int m)
    {
        if (SCN_UNLIKELY(m < 0 || m > 59)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %M"});
        }
        t.min = m;
        st.set_min(h);
    }
    template <typename Handler>
    static void set_hour24(Handler& hdl,
                           datetime_components& t,
                           setter_state& st,
                           int h)
    {
        if (SCN_UNLIKELY(h < 0 || h > 23)) {
            return hdl.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %H"});
        }
        t.hour = h;
        st.set_hour24(hdl);
    }
    template <typename Handler>
    static void set_hour12(Handler& hdl,
                           datetime_components& t,
                           setter_state& st,
                           int h)
    {
        if (SCN_UNLIKELY(h < 1 || h > 12)) {
            return hdl.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %I"});
        }
        t.hour = h;
        st.set_hour12(hdl);
    }
    template <typename Handler>
    static void set_mday(Handler& h,
                         datetime_components& t,
                         setter_state& st,
                         int d)
    {
        if (SCN_UNLIKELY(d < 1 || d > 31)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %d"});
        }
        t.mday = d;
        st.set_mday(h);
    }
    template <typename Handler>
    static void set_mon(Handler& h,
                        datetime_components& t,
                        setter_state& st,
                        int m)
    {
        if (SCN_UNLIKELY(m < 1 || m > 12)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %m"});
        }
        t.mon = month{static_cast<unsigned>(m)};
        st.set_mon(h);
    }
    template <typename Handler>
    static void set_full_year(Handler& h,
                              datetime_components& t,
                              setter_state& st,
                              int y)
    {
        t.year = y;
        st.set_full_year(h);
    }
    template <typename Handler>
    static void set_century(Handler& h,
                            datetime_components&,
                            setter_state& st,
                            int c)
    {
        if (SCN_UNLIKELY(c < 0 || c > 99)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %C"});
        }
        st.century_value = static_cast<unsigned char>(c);
        st.set_century(h);
    }
    template <typename Handler>
    static void set_short_year(Handler& h,
                               datetime_components&,
                               setter_state& st,
                               int y)
    {
        if (SCN_UNLIKELY(y < 0 || y > 99)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %y"});
        }
        st.short_year_value = static_cast<unsigned char>(y);
        st.set_short_year(h);
    }
    template <typename Handler>
    static void set_wday(Handler& h,
                         datetime_components& t,
                         setter_state& st,
                         int d)
    {
        if (SCN_UNLIKELY(d < 0 || d > 6)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %w"});
        }
        t.wday = weekday{static_cast<unsigned>(d)};
        st.set_wday(h);
    }
    template <typename Handler>
    static void set_yday(Handler& h,
                         datetime_components& t,
                         setter_state& st,
                         int d)
    {
        if (SCN_UNLIKELY(d < 0 || d > 365)) {
            return h.set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %j"});
        }
        t.yday = d;
        st.set_yday(h);
    }

    template <typename Handler>
    static void set_tz_offset(Handler& h,
                              datetime_components& t,
                              setter_state& st,
                              std::chrono::minutes o)
    {
        t.tz_offset = o;
        return st.set_tzoff(h);
    }

    template <typename Handler>
    static void set_tz_name(Handler& h,
                            datetime_components& t,
                            setter_state& st,
                            std::string n)
    {
        t.tz_name = SCN_MOVE(n);
        return st.set_tzname(h);
    }

    static void handle_am_pm(datetime_components& t, setter_state& st)
    {
        SCN_EXPECT(t.hour);
        st.handle_am_pm(*t.hour);
    }

    static void handle_short_year_and_century(datetime_components& t,
                                              setter_state& st)
    {
        int year{};
        st.handle_short_year_and_century(year, 0);
        t.year = year;
    }
};

template <>
struct datetime_setter<tm_with_tz> : datetime_setter<std::tm> {
    template <typename Handler>
    static void set_tz_offset(Handler& h,
                              tm_with_tz& t,
                              setter_state& st,
                              std::chrono::minutes o)
    {
        if constexpr (mp_valid<tm_gmtoff, std::tm>::value) {
            t.tz_offset = o;
            return datetime_setter<std::tm>::set_tz_offset(h, t, st, o);
        }
        else {
            t.tz_offset = o;
            return st.set_tzoff(h);
        }
    }

    template <typename Handler>
    static void set_tz_name(Handler& h,
                            tm_with_tz& t,
                            setter_state& st,
                            std::string n)
    {
        t.tz_name = SCN_MOVE(n);
        return st.set_tzname(h);
    }
};

template <typename T, typename Range, typename CharT>
class tm_reader {
public:
    using type = T;
    using setter = datetime_setter<T>;
    using iterator = ranges::iterator_t<Range>;

    tm_reader(Range r, T& t, locale_ref loc, seconds_format sec_format)
        : m_range(SCN_MOVE(r)),
          m_begin(ranges::begin(m_range)),
          m_tm(t),
          m_loc(loc),
          m_sec_format(sec_format)
    {
    }

    void on_text(const CharT* beg, const CharT* end)
    {
        while (beg != end) {
            if (m_begin == ranges::end(m_range)) {
                return set_error({scan_error::end_of_input, "EOF"});
            }
            if (*beg != *m_begin) {
                return on_error("Invalid literal character");
            }
            ++beg;
            ++m_begin;
        }
    }
    void on_whitespace()
    {
        if (auto res = internal_skip_classic_whitespace(
                ranges::subrange{m_begin, ranges::end(m_range)}, true);
            res) {
            m_begin = SCN_MOVE(*res);
        }
        else {
            set_error(res.error());
        }
    }

    void on_localized()
    {
        m_st.localized = true;
    }

    void on_full_year(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%EY", L"%EY")) {
                setter::set_full_year(*this, m_tm, m_st, t->tm_year + 1900);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int yr = read_classic_unsigned_integer(1, 4);
        setter::set_full_year(*this, m_tm, m_st, yr);
    }
    void on_short_year(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%Ey", L"%Ey")) {
                setter::set_short_year(*this, m_tm, m_st,
                                       (t->tm_year + 1900) % 100);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int yr = read_classic_unsigned_integer(2, 2);
        setter::set_short_year(*this, m_tm, m_st, yr);
    }
    void on_century(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%EC", L"%EC")) {
                setter::set_century(*this, m_tm, m_st,
                                    (t->tm_year + 1900) / 100);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int c = read_classic_unsigned_integer(2, 2);
        setter::set_century(*this, m_tm, m_st, c);
    }
    void on_iso_week_based_year()
    {
        on_error("Unimplemented: %G");
    }
    void on_iso_week_based_short_year()
    {
        on_error("Unimplemented: %g");
    }
    void on_loc_offset_year()
    {
        on_error("Unimplemented: %Ey");
    }

    void on_month_name()
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized) {
            if (auto t = read_localized("%b", L"%b")) {
                setter::set_mon(*this, m_tm, m_st, t->tm_mon + 1);
            }
            return;
        }
#endif

        std::array<std::pair<std::string_view, int>, 12> long_mapping = {{
            {"January", 1},
            {"February", 2},
            {"March", 3},
            {"April", 4},
            {"May", 5},
            {"June", 6},
            {"July", 7},
            {"August", 8},
            {"September", 9},
            {"October", 10},
            {"November", 11},
            {"December", 12},
        }};
        if (auto m = try_one_of_str_nocase(long_mapping)) {
            return setter::set_mon(*this, m_tm, m_st, *m);
        }
        std::array<std::pair<std::string_view, int>, 11> short_mapping = {{
            {"Jan", 1},
            {"Feb", 2},
            {"Mar", 3},
            {"Apr", 4},
            {"Jun", 6},
            {"Jul", 7},
            {"Aug", 8},
            {"Sep", 9},
            {"Oct", 10},
            {"Nov", 11},
            {"Dec", 12},
        }};
        if (auto m = try_one_of_str_nocase(short_mapping)) {
            return setter::set_mon(*this, m_tm, m_st, *m);
        }
        set_error({scan_error::invalid_scanned_value, "Invalid month name"});
    }
    void on_dec_month(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%Om", L"%Om")) {
                setter::set_mon(*this, m_tm, m_st, t->tm_mon + 1);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int mon = read_classic_unsigned_integer(1, 2);
        setter::set_mon(*this, m_tm, m_st, mon);
    }

    void on_dec0_week_of_year(numeric_system = numeric_system::standard)
    {
        on_error("Unimplemented: %U");
    }
    void on_dec1_week_of_year(numeric_system = numeric_system::standard)
    {
        on_error("Unimplemented: %W");
    }
    void on_iso_week_of_year(numeric_system = numeric_system::standard)
    {
        on_error("Unimplemented: %V");
    }
    void on_day_of_year()
    {
        int yday = read_classic_unsigned_integer(1, 3);
        setter::set_yday(*this, m_tm, m_st, yday - 1);
    }
    void on_day_of_month(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%Od", L"%Od")) {
                setter::set_mday(*this, m_tm, m_st, t->tm_mday);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int mday = read_classic_unsigned_integer(1, 2);
        setter::set_mday(*this, m_tm, m_st, mday);
    }

    void on_weekday_name()
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized) {
            if (auto t = read_localized("%a", L"%a")) {
                setter::set_wday(*this, m_tm, m_st, t->tm_wday);
            }
            return;
        }
#endif

        std::array<std::pair<std::string_view, int>, 7> long_mapping = {{
            {"Sunday", 0},
            {"Monday", 1},
            {"Tuesday", 2},
            {"Wednesday", 3},
            {"Thursday", 4},
            {"Friday", 5},
            {"Saturday", 6},
        }};
        if (auto d = try_one_of_str_nocase(long_mapping)) {
            return setter::set_wday(*this, m_tm, m_st, *d);
        }
        std::array<std::pair<std::string_view, int>, 7> short_mapping = {{
            {"Sun", 0},
            {"Mon", 1},
            {"Tue", 2},
            {"Wed", 3},
            {"Thu", 4},
            {"Fri", 5},
            {"Sat", 6},
        }};
        if (auto d = try_one_of_str_nocase(short_mapping)) {
            return setter::set_wday(*this, m_tm, m_st, *d);
        }
        return set_error(
            {scan_error::invalid_scanned_value, "Invalid weekday name"});
    }
    void on_dec0_weekday(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%Ow", L"%Ow")) {
                setter::set_wday(*this, m_tm, m_st, t->tm_wday);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int wday = read_classic_unsigned_integer(1, 1);
        setter::set_wday(*this, m_tm, m_st, wday);
    }
    void on_dec1_weekday(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            // std::time_get has no %Ou, so read with %Ow instead.
            // It accepts 0 for Sunday, but not 7.
            if (auto t = read_localized("%Ow", L"%Ow")) {
                setter::set_wday(*this, m_tm, m_st, t->tm_wday);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        // 1 (Monday) to 7 (Sunday)
        int wday = read_classic_unsigned_integer(1, 1);
        if (wday == 0 || wday > 7) {
            return set_error(
                {scan_error::invalid_scanned_value, "Invalid value for %u"});
        }
        setter::set_wday(*this, m_tm, m_st, wday % 7);
    }

    void on_24_hour(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%OH", L"%OH")) {
                setter::set_hour24(*this, m_tm, m_st, t->tm_hour);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int hr = read_classic_unsigned_integer(1, 2);
        setter::set_hour24(*this, m_tm, m_st, hr);
    }
    void on_12_hour(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%OI", L"%OI")) {
                // Some implementations (libstdc++) return 0 for 12
                setter::set_hour12(*this, m_tm, m_st,
                                   t->tm_hour != 0 ? t->tm_hour : 12);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int hr = read_classic_unsigned_integer(1, 2);
        setter::set_hour12(*this, m_tm, m_st, hr);
    }
    void on_minute(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%OM", L"%OM")) {
                setter::set_min(*this, m_tm, m_st, t->tm_min);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int min = read_classic_unsigned_integer(1, 2);
        setter::set_min(*this, m_tm, m_st, min);
    }
    void on_second(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            if (auto t = read_localized("%OS", L"%OS")) {
                setter::set_sec(*this, m_tm, m_st, t->tm_sec);
                if (m_sec_format == seconds_format::fractional) {
                    read_optional_subsecond(sys);
                }
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        int sec = read_classic_unsigned_integer(1, 2);
        setter::set_sec(*this, m_tm, m_st, sec);
        if (m_sec_format == seconds_format::fractional) {
            read_optional_subsecond(sys);
        }
    }
    void on_subsecond(numeric_system sys = numeric_system::standard)
    {
        if constexpr (!always_supports_field<T, field_tags::subsec>::value) {
            SCN_UNUSED(sys);
            return on_error("Subsecond precision not supported with std::tm");
        }
        else {
            int sec = read_classic_unsigned_integer(1, 2);
            setter::set_sec(*this, m_tm, m_st, sec);
            read_optional_subsecond(sys);
        }
    }

    void on_tz_offset(numeric_system sys = numeric_system::standard)
    {
        // [+|-]
        if (m_begin == ranges::end(m_range)) {
            return set_error({scan_error::end_of_input, "EOF"});
        }
        bool is_minus = false;
        {
            const auto sign_ch = *m_begin;
            if (sign_ch == CharT{'+'}) {
                ++m_begin;
            }
            else if (sign_ch == CharT{'-'}) {
                is_minus = true;
                ++m_begin;
            }
        }
        if (m_begin == ranges::end(m_range)) {
            return set_error({scan_error::end_of_input, "EOF"});
        }

        int hour = 0;
        int minute = 0;
        if (sys == numeric_system::standard) {
            // hh[[:]mm]
            hour = read_classic_unsigned_integer(2, 2);
            if (m_begin != ranges::end(m_range)) {
                auto it_before_colon = m_begin;
                if (*m_begin == CharT{':'}) {
                    ++m_begin;
                }
                if (m_begin == ranges::end(m_range) || *m_begin < CharT{'0'} ||
                    *m_begin > CharT{'9'}) {
                    m_begin = it_before_colon;
                }
                else {
                    minute = read_classic_unsigned_integer(2, 2);
                }
            }
        }
        else {
            // h[h][:mm]
            hour = read_classic_unsigned_integer(1, 2);
            if (m_begin != ranges::end(m_range)) {
                auto it_before_colon = m_begin;
                if (*m_begin == CharT{':'}) {
                    ++m_begin;
                    if (m_begin == ranges::end(m_range) ||
                        *m_begin < CharT{'0'} || *m_begin > CharT{'9'}) {
                        m_begin = it_before_colon;
                    }
                    else {
                        minute = read_classic_unsigned_integer(2, 2);
                    }
                }
            }
        }

        if (minute > 59) {
            return set_error(
                {scan_error::invalid_scanned_value, "Invalid timezone offset"});
        }
        setter::set_tz_offset(
            *this, m_tm, m_st,
            std::chrono::minutes{(is_minus ? -1 : 1) * (hour * 60 + minute)});
    }
    void on_tz_name()
    {
        // Parsed by hand instead of with scn::scan, so that chrono doesn't
        // depend on string support (SCN_DISABLE_TYPE_STRING)
        const auto is_name_char = [](CharT ch) {
            return (ch >= CharT{'a'} && ch <= CharT{'z'}) ||
                   (ch >= CharT{'A'} && ch <= CharT{'Z'}) ||
                   (ch >= CharT{'0'} && ch <= CharT{'9'}) || ch == CharT{'-'} ||
                   ch == CharT{'+'} || ch == CharT{'_'} || ch == CharT{'/'};
        };
        if (m_begin == ranges::end(m_range)) {
            return set_error({scan_error::end_of_input, "EOF"});
        }
        if (!is_name_char(*m_begin)) {
            return set_error({scan_error::invalid_scanned_value,
                              "Expected a timezone name"});
        }
        std::string name;
        while (m_begin != m_range.end() && is_name_char(*m_begin)) {
            name.push_back(static_cast<char>(*m_begin));
            ++m_begin;
        }
        setter::set_tz_name(*this, m_tm, m_st, SCN_MOVE(name));
    }

    void on_loc_datetime(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized) {
            const auto t = [&]() {
                if (sys != numeric_system::standard) {
                    return read_localized("%Ec", L"%Ec");
                }
                return read_localized("%c", L"%c");
            }();

            if (t) {
                setter::set_full_year(*this, m_tm, m_st, t->tm_year + 1900);
                setter::set_mon(*this, m_tm, m_st, t->tm_mon + 1);
                setter::set_mday(*this, m_tm, m_st, t->tm_mday);
                setter::set_hour24(*this, m_tm, m_st, t->tm_hour);
                setter::set_min(*this, m_tm, m_st, t->tm_min);
                setter::set_sec(*this, m_tm, m_st, t->tm_sec);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif
        // %c == %a %b %d %H:%M:%S %Y
        constexpr CharT colon = ':';
        on_weekday_name();
        on_whitespace();
        on_month_name();
        on_whitespace();
        on_day_of_month();
        on_whitespace();
        on_24_hour();
        on_text(&colon, &colon + 1);
        on_minute();
        on_text(&colon, &colon + 1);
        on_second();
        on_whitespace();
        on_full_year();
    }
    void on_loc_date(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized) {
            const auto t = [&]() {
                if (sys != numeric_system::standard) {
                    return read_localized("%Ex", L"%Ex");
                }
                return read_localized("%x", L"%x");
            }();

            if (t) {
                setter::set_full_year(*this, m_tm, m_st, t->tm_year + 1900);
                setter::set_mon(*this, m_tm, m_st, t->tm_mon + 1);
                setter::set_mday(*this, m_tm, m_st, t->tm_mday);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif

        // %x == %m/%d/%y
        constexpr CharT slash = '/';
        on_dec_month();
        on_text(&slash, &slash + 1);
        on_day_of_month();
        on_text(&slash, &slash + 1);
        on_short_year();
    }
    void on_loc_time(numeric_system sys = numeric_system::standard)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized) {
            const auto t = [&]() {
                if (sys != numeric_system::standard) {
                    return read_localized("%EX", L"%EX");
                }
                return read_localized("%X", L"%X");
            }();

            if (t) {
                setter::set_hour24(*this, m_tm, m_st, t->tm_hour);
                setter::set_min(*this, m_tm, m_st, t->tm_min);
                setter::set_sec(*this, m_tm, m_st, t->tm_sec);
            }
            return;
        }
#else
        SCN_UNUSED(sys);
#endif
        // %X == %H:%M:%S
        on_iso_time();
    }
    void on_us_date()
    {
        // %m/%d/%y
        constexpr CharT slash = '/';
        on_dec_month();
        on_text(&slash, &slash + 1);
        on_day_of_month();
        on_text(&slash, &slash + 1);
        on_short_year();
    }
    void on_iso_date()
    {
        // %Y-%m-%d
        constexpr CharT dash = '-';
        on_full_year();
        on_text(&dash, &dash + 1);
        on_dec_month();
        on_text(&dash, &dash + 1);
        on_day_of_month();
    }
    void on_loc_12_hour_time()
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized) {
            if (auto t = read_localized("%r", L"%r")) {
                setter::set_hour24(*this, m_tm, m_st, t->tm_hour);
                setter::set_min(*this, m_tm, m_st, t->tm_min);
                setter::set_sec(*this, m_tm, m_st, t->tm_sec);
            }
            return;
        }
#endif
        // %r == %I:%M:%S %p
        constexpr CharT colon = ':';
        on_12_hour();
        on_text(&colon, &colon + 1);
        on_minute();
        on_text(&colon, &colon + 1);
        on_second();
        on_whitespace();
        on_am_pm();
    }
    void on_24_hour_time()
    {
        // %H:%M
        constexpr CharT colon = ':';
        on_24_hour();
        on_text(&colon, &colon + 1);
        on_minute();
    }
    void on_iso_time()
    {
        // %H:%M:%S
        constexpr CharT colon = ':';
        on_24_hour();
        on_text(&colon, &colon + 1);
        on_minute();
        on_text(&colon, &colon + 1);
        on_second();
    }
    void on_am_pm()
    {
        std::array<std::pair<std::string_view, bool>, 4> mapping = {{
            {"am", false},
            {"a.m.", false},
            {"pm", true},
            {"p.m.", true},
        }};
        if (auto b = try_one_of_str_nocase(mapping)) {
            m_st.is_pm = *b;
            return m_st.set_am_pm(*this);
        }
        set_error(
            {scan_error::invalid_scanned_value, "Invalid am/pm specifier"});
    }

    void on_epoch_offset()
    {
        on_error("Unimplemented: %s");
    }
    void on_duration_tick_count()
    {
        on_error("Unimplemented: %Q");
    }
    void on_duration_suffix()
    {
        on_error("Unimplemented: %q");
    }

    void verify()
    {
        m_st.verify(*this);
        if (m_st.am_pm_set && m_st.hour12_set) {
            setter::handle_am_pm(m_tm, m_st);
        }
        if (!m_st.full_year_set && (m_st.short_year_set || m_st.century_set)) {
            setter::handle_short_year_and_century(m_tm, m_st);
        }
    }

    scan_expected<void> get_error() const
    {
        return m_error;
    }

    void on_error(const char* msg)
    {
        set_error({scan_error::invalid_format_string, msg});
    }

    void set_error(scan_error e)
    {
        if (m_error.has_value()) {
            m_error = unexpected(e);
        }
    }

    iterator get_iterator() const
    {
        return m_begin;
    }

private:
    int read_classic_unsigned_integer(int min_digits, int max_digits)
    {
        int digits_read = 0;
        int accumulator = 0;
        while (m_begin != m_range.end()) {
            const auto ch = *m_begin;
            if (ch < CharT{'0'} || ch > CharT{'9'}) {
                break;
            }
            ++m_begin;
            ++digits_read;
            accumulator = accumulator * 10 + static_cast<int>(ch - CharT{'0'});
            if (digits_read >= max_digits) {
                break;
            }
        }
        if (digits_read < min_digits) {
            set_error(scan_error{scan_error::invalid_scanned_value,
                                 "Too few integer digits"});
            return -1;
        }
        return accumulator;
    }

    // Reads `[sep digits]`, where `sep` is the decimal separator.
    // Without digits after it, the separator is left unread.
    void read_optional_subsecond(numeric_system sys)
    {
        auto it_before_separator = m_begin;
        if (!consume_decimal_separator(sys)) {
            return;
        }

        constexpr int max_digits = 9;
        std::int64_t nanoseconds = 0;
        int digits_read = 0;
        while (m_begin != m_range.end()) {
            const auto ch = *m_begin;
            if (ch < CharT{'0'} || ch > CharT{'9'}) {
                break;
            }
            ++m_begin;
            // Digits beyond nanoseconds are skipped, truncating the value
            if (digits_read < max_digits) {
                nanoseconds = nanoseconds * 10 + (ch - CharT{'0'});
                ++digits_read;
            }
        }
        if (digits_read == 0) {
            m_begin = it_before_separator;
            return;
        }
        for (; digits_read < max_digits; ++digits_read) {
            nanoseconds *= 10;
        }
        setter::set_subsec(*this, m_tm, m_st,
                           static_cast<double>(nanoseconds) /
                               static_cast<double>(std::nano::den));
    }

    bool consume_decimal_separator(numeric_system sys)
    {
#if !SCN_DISABLE_LOCALE
        if (m_st.localized && sys != numeric_system::standard) {
            return consume_code_unit(
                get_localized_read_state().numpunct_facet->decimal_point());
        }
#else
        SCN_UNUSED(sys);
#endif
        return consume_ch('.');
    }

    bool consume_ch(char ch)
    {
        if (m_begin == m_range.end()) {
            return false;
        }
        if (*m_begin == static_cast<CharT>(ch)) {
            ++m_begin;
            return true;
        }
        return false;
    }

    bool consume_code_unit(CharT ch)
    {
        if (m_begin == m_range.end()) {
            return false;
        }
        if (*m_begin == ch) {
            ++m_begin;
            return true;
        }
        return false;
    }

    template <typename OptT, std::size_t N>
    std::optional<OptT> try_one_of_str_nocase(
        std::array<std::pair<std::string_view, OptT>, N>& options)
    {
        auto start_it = m_begin;
        std::size_t options_available = N;
        std::size_t chars_consumed = 0;
        while (options_available >= 1 &&
               options.front().first.size() > chars_consumed) {
            std::size_t i = 0;
            if (m_begin == m_range.end()) {
                options_available = 0;
                break;
            }
            const auto ch = *m_begin;
            ++m_begin;
            while (i < options_available) {
                bool is_mismatch = options[i].first.size() <= chars_consumed;
                if (!is_mismatch) {
                    is_mismatch = impl::ascii_tolower(ch) !=
                                  static_cast<CharT>(impl::ascii_tolower(
                                      options[i].first[chars_consumed]));
                }
                if (is_mismatch) {
                    std::rotate(
                        options.begin() + static_cast<std::ptrdiff_t>(i),
                        options.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                        options.end());
                    --options_available;
                    continue;
                }
                ++i;
            }
            ++chars_consumed;
        }
        if (options_available != 1) {
            m_begin = start_it;
            return std::nullopt;
        }
        return options.front().second;
    }

#if !SCN_DISABLE_LOCALE
    using remaining_range_type =
        ranges::subrange<iterator, ranges::sentinel_t<Range>>;

    struct localized_read_state {
        using facet_iterator_type =
            ranges::iterator_t<decltype(ranges::views::common(
                SCN_DECLVAL(remaining_range_type&)))>;
        using time_facet_type = std::time_get<CharT, facet_iterator_type>;
        using numpunct_facet_type = std::numpunct<CharT>;

        std::locale locale;
        const time_facet_type* time_facet;
        const numpunct_facet_type* numpunct_facet;
        std::basic_stringstream<CharT> dummy_stream;
    };

    localized_read_state& get_localized_read_state()
    {
        if (!m_loc_state) {
            auto loc = [&]() {
                if (m_st.localized) {
                    return m_loc.get<std::locale>();
                }
                return std::locale::classic();
            }();
            if (!std::has_facet<typename localized_read_state::time_facet_type>(
                    loc)) {
                loc = std::locale(
                    loc, new typename localized_read_state::time_facet_type{});
            }
            if (!std::has_facet<
                    typename localized_read_state::numpunct_facet_type>(loc)) {
                loc = std::locale(
                    loc,
                    new typename localized_read_state::numpunct_facet_type{});
            }

            m_loc_state = localized_read_state{
                SCN_MOVE(loc),
                &std::use_facet<typename localized_read_state::time_facet_type>(
                    loc),
                &std::use_facet<
                    typename localized_read_state::numpunct_facet_type>(loc),
                std::basic_stringstream<CharT>{}};

            m_loc_state->dummy_stream.imbue(m_loc_state->locale);
        }

        return *m_loc_state;
    }

    std::optional<std::tm> do_read_localized(std::basic_string_view<CharT> fmt)
    {
        const auto& facet = *get_localized_read_state().time_facet;
        std::ios_base::iostate err{std::ios_base::goodbit};
        std::tm tm{};
        auto remaining = remaining_range_type{m_begin, ranges::end(m_range)};
        auto&& common_range = ranges::views::common(remaining);
        // `fmt` is a single conversion specification, like "%b" or "%OS".
        // It's passed as separate conversion and modifier characters, because
        // the overload taking a format string doesn't recognize the `O`
        // modifier in libc++.
        SCN_EXPECT(fmt.size() == 2 || fmt.size() == 3);
        const auto conversion = static_cast<char>(fmt.back());
        const auto modifier =
            fmt.size() == 3 ? static_cast<char>(fmt[1]) : '\0';
        auto iter = facet.get(
            ranges::begin(common_range), ranges::end(common_range),
            m_loc_state->dummy_stream, err, &tm, conversion, modifier);
        if ((err & std::ios_base::failbit) != 0) {
            set_error({scan_error::invalid_scanned_value,
                       "Failed to scan localized datetime"});
            return std::nullopt;
        }
        if constexpr (ranges::common_range<remaining_range_type>) {
            m_begin = SCN_MOVE(iter);
        }
        else {
            m_begin = SCN_MOVE(iter.base());
        }
        return tm;
    }

    std::optional<std::tm> read_localized(std::string_view fmt,
                                          std::wstring_view wfmt)
    {
        SCN_UNUSED(fmt);
        SCN_UNUSED(wfmt);
        if constexpr (std::is_same_v<CharT, char>) {
            return do_read_localized(fmt);
        }
        else {
            return do_read_localized(wfmt);
        }
    }

    std::optional<localized_read_state> m_loc_state;
#else
    std::optional<std::tm> read_localized(std::string_view, std::wstring_view)
    {
        set_error(
            {scan_error::invalid_format_string,
             "Failed to scan localized datetime with SCN_DISABLE_LOCALE on"});
        return std::nullopt;
    }
#endif  // !SCN_DISABLE_LOCALE

    Range m_range;
    iterator m_begin;
    T& m_tm;
    setter_state m_st{};
    locale_ref m_loc{};
    seconds_format m_sec_format;
    scan_expected<void> m_error{};
};

template <typename CharT, typename T, typename Context>
auto chrono_scan_inner_impl(std::basic_string_view<CharT> fmt,
                            T& t,
                            Context& ctx,
                            seconds_format sec_format)
    -> scan_expected<typename Context::iterator>
{
    {
        SCN_TRY(it,
                detail::internal_skip_classic_whitespace(ctx.range(), false));
        ctx.advance_to(SCN_MOVE(it));
    }

    auto r = detail::tm_reader<T, typename Context::range_type, CharT>(
        ctx.range(), t, ctx.locale(), sec_format);
    detail::parse_chrono_format_specs(fmt.data(), fmt.data() + fmt.size(), r);
    if (auto e = r.get_error(); SCN_UNLIKELY(!e)) {
        return unexpected(e.error());
    }
    return r.get_iterator();
}

template <typename CharT, typename T, typename Context>
auto chrono_scan_impl(std::basic_string_view<CharT> fmt_str,
                      T& t,
                      Context& ctx,
                      seconds_format sec_format)
    -> scan_expected<typename Context::iterator>
{
    if (!impl::is_entire_source_contiguous(ctx.range())) {
        // ctx.begin() stores parent (buffer) -> not contiguous
        return chrono_scan_inner_impl(fmt_str, t, ctx, sec_format);
    }

    auto crange = impl::get_as_contiguous(ctx.range());
    auto contiguous_ctx = impl::basic_contiguous_scan_context<CharT>(
        ranges::subrange<const CharT*>(crange.data(),
                                       crange.data() + crange.size()),
        ctx.args(), ctx.locale());
    auto begin = contiguous_ctx.begin();
    SCN_TRY(it, chrono_scan_inner_impl(fmt_str, t, contiguous_ctx, sec_format));
    return ctx.begin().batch_advance(std::distance(begin, it));
}

template SCN_PUBLIC auto chrono_scan_impl(std::string_view,
                                          std::tm&,
                                          scan_context&,
                                          seconds_format)
    -> scan_expected<scan_context::iterator>;
template SCN_PUBLIC auto chrono_scan_impl(std::string_view,
                                          tm_with_tz&,
                                          scan_context&,
                                          seconds_format)
    -> scan_expected<scan_context::iterator>;
template SCN_PUBLIC auto chrono_scan_impl(std::string_view,
                                          datetime_components&,
                                          scan_context&,
                                          seconds_format)
    -> scan_expected<scan_context::iterator>;

template SCN_PUBLIC auto chrono_scan_impl(std::wstring_view,
                                          std::tm&,
                                          wscan_context&,
                                          seconds_format)
    -> scan_expected<wscan_context::iterator>;
template SCN_PUBLIC auto chrono_scan_impl(std::wstring_view,
                                          tm_with_tz&,
                                          wscan_context&,
                                          seconds_format)
    -> scan_expected<wscan_context::iterator>;
template SCN_PUBLIC auto chrono_scan_impl(std::wstring_view,
                                          datetime_components&,
                                          wscan_context&,
                                          seconds_format)
    -> scan_expected<wscan_context::iterator>;

#endif  // !SCN_DISABLE_CHRONO

}  // namespace detail

#if !SCN_DISABLE_IOSTREAM

namespace detail {

template <typename CharT>
SCN_PUBLIC basic_scan_istream_buffer<CharT>::basic_scan_istream_buffer(
    std::basic_streambuf<CharT>* streambuf,
    const std::basic_filebuf<CharT>* filebuf) noexcept
    : base(typename base::non_contiguous_tag{}),
      m_streambuf(streambuf),
      m_filebuf(filebuf)
{
    this->m_source_identity = m_streambuf;
}

template <typename CharT>
SCN_PUBLIC basic_scan_istream_buffer<CharT>::~basic_scan_istream_buffer() =
    default;

namespace {
// Calls `f`, which calls a member function of a stream buffer, and returns its
// result. If `f` throws, sets `source_error`, and returns an empty optional,
// like `std::istream` sets `badbit` when its stream buffer throws.
// Only the calls to the stream buffer are wrapped, not the whole scan, so that
// an exception from scnlib itself (e.g., `std::bad_alloc`) propagates instead
// of being reported as a source error.
template <typename F>
auto call_streambuf(scan_expected<void>& source_error, F&& f)
    -> std::optional<decltype(SCN_FWD(f)())>
{
#if SCN_HAS_EXCEPTIONS
    try {
        return SCN_FWD(f)();
    }
#if SCN_STDLIB_GLIBCXX
    catch (abi::__forced_unwind&) {
        throw;
    }
#endif
    catch (...) {
        source_error =
            detail::unexpected_scan_error(scan_error::invalid_source_state,
                                          "Stream buffer threw an exception");
        return std::nullopt;
    }
#else   // SCN_HAS_EXCEPTIONS
    SCN_UNUSED(source_error);
    return SCN_FWD(f)();
#endif  // SCN_HAS_EXCEPTIONS
}

// Like `call_streambuf`, for the calls made while syncing.
// If `f` throws, returns `on_exception`, so that the exception is handled like
// a failure to put back or to seek.
template <typename T, typename F>
T call_streambuf_or(T on_exception, F&& f)
{
    scan_expected<void> source_error{};
    return call_streambuf(source_error, SCN_FWD(f)).value_or(on_exception);
}

// Used by `do_fill`, and defined after `filebuf_descriptor`, which it calls
template <typename CharT>
bool is_write_only_filebuf(const std::basic_filebuf<CharT>& filebuf,
                           std::basic_streambuf<CharT>& streambuf);
}  // namespace

template <typename CharT>
SCN_PUBLIC bool basic_scan_istream_buffer<CharT>::do_fill()
{
    auto* const streambuf = m_streambuf;
    if (streambuf == nullptr) {
        return false;
    }

    // Everything in the current view has been scanned.
    // A character that was only peeked at is now consumed from the stream.
    if (m_view_is_peeked) {
        if (!call_streambuf(this->m_source_error,
                            [&] { return streambuf->sbumpc(); })) {
            return false;
        }
        m_view_is_peeked = false;
    }
    if (!this->m_current_view.empty()) {
        this->m_putback_buffer.append(this->m_current_view.begin(),
                                      this->m_current_view.end());
    }
    this->m_current_view = {};

    const auto peek_result = call_streambuf(this->m_source_error,
                                            [&] { return streambuf->sgetc(); });
    if (!peek_result) {
        return false;
    }
    if (traits::eq_int_type(*peek_result, traits::eof())) {
        // For a `std::basic_filebuf` that wasn't opened for reading, the scan
        // fails with a source error, instead of the end of input as if the file
        // were empty. Other stream buffers aren't checked, since any of them
        // may return -1 from `in_avail()` only because it has run
        // out of characters.
        if (m_filebuf != nullptr) {
            const auto write_only = call_streambuf(this->m_source_error, [&] {
                return is_write_only_filebuf(*m_filebuf, *streambuf);
            });
            if (write_only && *write_only) {
                this->m_source_error = detail::unexpected_scan_error(
                    scan_error::invalid_source_state,
                    "Failed to read from std::basic_filebuf, not opened for "
                    "reading");
            }
        }
        return false;
    }

    // Reading in bulk consumes characters from the stream,
    // so it relies on the stream supporting putback.
    // Without a get area, putback is not generally possible.
    const auto n_avail = call_streambuf(this->m_source_error,
                                        [&] { return streambuf->in_avail(); });
    if (!n_avail) {
        return false;
    }
    if (*n_avail > 0) {
        // `in_avail()` can't be verified, and may be arbitrarily large.
        // Read a limited amount at a time, and handle getting fewer
        // characters.
        // The characters that the scan doesn't consume are put back one at a
        // time when it ends, and a scan often consumes only a few.
        // Thus, the first read is small, and each read after it is twice as
        // large, up to `max_bulk_read_size`.
        constexpr std::streamsize max_bulk_read_size = 4096;
        const auto n_to_read = std::min(*n_avail, m_bulk_read_size);
        m_bulk_read_size = std::min(m_bulk_read_size * 2, max_bulk_read_size);
        m_buf.resize(static_cast<std::size_t>(n_to_read));
        // If `sgetn` throws, the characters it had already taken from the
        // stream are lost
        const auto n_read_signed = call_streambuf(this->m_source_error, [&] {
            return streambuf->sgetn(m_buf.data(), n_to_read);
        });
        if (!n_read_signed) {
            return false;
        }
        // A user-written `xsgetn` could return a negative count, or one
        // larger than requested
        std::size_t n_read = 0;
        if (*n_read_signed > 0) {
            n_read =
                static_cast<std::size_t>(std::min(*n_read_signed, n_to_read));
        }
        if (n_read != 0) {
            this->m_current_view =
                std::basic_string_view<CharT>{m_buf.data(), n_read};
            return true;
        }
    }

    // Nothing could be read in bulk, so use the character from `sgetc`.
    // The stream isn't advanced until the character has been scanned, so a
    // stream without putback support works as long as no scan fails.
    m_buf.resize(1);
    m_buf[0] = traits::to_char_type(*peek_result);
    this->m_current_view = std::basic_string_view<CharT>{m_buf.data(), 1};
    m_view_is_peeked = true;
    return true;
}

#if SCN_POSIX && !SCN_WINDOWS
namespace {
// Before C++26, the standard library doesn't give access to the file
// descriptor of a `std::basic_filebuf`. `impl::buffer_sync_seek_fallback` needs
// it to `fstat` the file before verifying a seek by reading: if the file isn't
// regular, the seek may appear to succeed, and the read then blocks.
// In libc++, the `FILE*` is in the private member `__file_`. An explicit
// instantiation isn't access checked, so it can name the member to get a
// pointer to it. CMake checks that the member exists, and defines
// `SCN_HAS_LIBCXX_FILEBUF_FILE` if it does. If libc++ renames the member, the
// descriptor isn't available, and `IstreamSourceTest.SeekableFilebuf*` fails.
#if !defined(__cpp_lib_fstream_native_handle) && \
    defined(SCN_HAS_LIBCXX_FILEBUF_FILE)
#define SCN_HAS_FILEBUF_DESCRIPTOR 1
template <typename Tag, typename Tag::type Member>
struct filebuf_file_access {
    friend typename Tag::type get_filebuf_file(Tag)
    {
        return Member;
    }
};
template <typename CharT>
struct filebuf_file_tag {
    using type = std::FILE* std::basic_filebuf<CharT>::*;
    friend type get_filebuf_file(filebuf_file_tag);
};
template struct filebuf_file_access<filebuf_file_tag<char>,
                                    &std::basic_filebuf<char>::__file_>;
template struct filebuf_file_access<filebuf_file_tag<wchar_t>,
                                    &std::basic_filebuf<wchar_t>::__file_>;

template <typename CharT>
int filebuf_descriptor(const std::basic_filebuf<CharT>& filebuf)
{
    return fileno(filebuf.*get_filebuf_file(filebuf_file_tag<CharT>{}));
}
#elif defined(__cpp_lib_fstream_native_handle)
#define SCN_HAS_FILEBUF_DESCRIPTOR 1
template <typename CharT>
int filebuf_descriptor(const std::basic_filebuf<CharT>& filebuf)
{
    const auto handle = filebuf.native_handle();
    if constexpr (std::is_same_v<std::remove_cv_t<decltype(handle)>, int>) {
        return handle;
    }
    else {
        return fileno(handle);
    }
}
#endif
}  // namespace
#endif

namespace {
template <typename CharT>
bool is_write_only_filebuf(const std::basic_filebuf<CharT>& filebuf,
                           std::basic_streambuf<CharT>& streambuf)
{
    if (!filebuf.is_open()) {
        return false;
    }
#if defined(SCN_HAS_FILEBUF_DESCRIPTOR)
    SCN_UNUSED(streambuf);
    return impl::stdio_file_interface_base<std::FILE>::is_write_only(
        filebuf_descriptor(filebuf));
#elif SCN_STDLIB_GLIBCXX
    // The file descriptor isn't available, but libstdc++ reports a filebuf that
    // wasn't opened for input as having no characters to read (-1).
    // An open filebuf that can be read from reports at least 0 here.
    return streambuf.in_avail() == -1;
#else
    // There's no way to tell, so the scan fails with the end of input, as if
    // the file were empty
    SCN_UNUSED(streambuf);
    return false;
#endif  // defined(SCN_HAS_FILEBUF_DESCRIPTOR)
}
}  // namespace

template <typename CharT>
SCN_PUBLIC std::optional<bool> is_seekable_filebuf(
    const std::basic_filebuf<CharT>& filebuf)
{
    if (!filebuf.is_open()) {
        return false;
    }
#if defined(SCN_HAS_FILEBUF_DESCRIPTOR)
    struct stat st{};
    if (fstat(filebuf_descriptor(filebuf), &st) != 0) {
        return false;
    }
    return S_ISREG(st.st_mode) || S_ISBLK(st.st_mode);
#else
    static_cast<void>(filebuf);
    return std::nullopt;
#endif
}

#if !SCN_WINDOWS
namespace {
// For `impl::buffer_sync_seek_fallback`
template <typename CharT>
struct seekable_streambuf {
    using traits = std::char_traits<CharT>;
    using pos_type = typename traits::pos_type;
    using off_type = typename traits::off_type;

    std::optional<pos_type> checked(pos_type pos) const
    {
        if (pos == pos_type(off_type(-1))) {
            return std::nullopt;
        }
        return pos;
    }

    std::optional<pos_type> tell()
    {
        return call_streambuf_or(std::optional<pos_type>{}, [&] {
            return checked(streambuf->pubseekoff(0, std::ios_base::cur,
                                                 std::ios_base::in));
        });
    }
    std::optional<pos_type> seek_back(std::ptrdiff_t n)
    {
        const off_type offset = -n;
        return call_streambuf_or(std::optional<pos_type>{}, [&] {
            return checked(streambuf->pubseekoff(offset, std::ios_base::cur,
                                                 std::ios_base::in));
        });
    }
    bool seek_to(pos_type pos)
    {
        return call_streambuf_or(false, [&] {
            return checked(streambuf->pubseekpos(pos, std::ios_base::in))
                .has_value();
        });
    }
    std::optional<CharT> read_one()
    {
        const auto ch = call_streambuf_or(traits::eof(),
                                          [&] { return streambuf->sbumpc(); });
        if (traits::eq_int_type(ch, traits::eof())) {
            return std::nullopt;
        }
        return traits::to_char_type(ch);
    }

    std::basic_streambuf<CharT>* streambuf;
};
}  // namespace
#endif

template <typename CharT>
SCN_PUBLIC std::ptrdiff_t basic_scan_istream_buffer<CharT>::sync_streambuf(
    std::ptrdiff_t position)
{
    auto* const streambuf = m_streambuf;
    if (streambuf == nullptr) {
        return position;
    }

    if (m_view_is_peeked) {
        m_view_is_peeked = false;
        if (position ==
            static_cast<std::ptrdiff_t>(this->m_current_view.size() +
                                        this->m_putback_buffer.size())) {
            if (!call_streambuf_or(false, [&] {
                    (void)streambuf->sbumpc();
                    return true;
                })) {
                return impl::sync_position_unknown;
            }
        }
        else {
            // The peeked character wasn't consumed from the stream
            this->m_current_view = {};
        }
    }

    const auto synced_position = impl::buffer_sync_helper(
        position, this->m_current_view, this->m_putback_buffer, [&](CharT ch) {
            return call_streambuf_or(false, [&] {
                return !traits::eq_int_type(streambuf->sputbackc(ch),
                                            traits::eof());
            });
        });
    if (synced_position == position) {
        return position;
    }

#if SCN_WINDOWS
    // On Windows, undoing a seek, or even a failed position query, after a
    // putback can lose the characters that were put back
    return synced_position;
#else
    // With a variable-width encoding, positions aren't character counts, and
    // with libc++, even asking for the position after a putback can lose
    // characters
    if (std::use_facet<std::codecvt<CharT, char, std::mbstate_t>>(
            streambuf->getloc())
            .encoding() <= 0) {
        return synced_position;
    }
    if (m_filebuf != nullptr) {
        // If the file type is unknown, seek anyway
        if (const auto seekable = is_seekable_filebuf(*m_filebuf);
            seekable && !*seekable) {
            return synced_position;
        }
    }
    seekable_streambuf<CharT> source{streambuf};
    return impl::buffer_sync_seek_fallback(position, synced_position,
                                           this->m_current_view,
                                           this->m_putback_buffer, source);
#endif
}

template <typename CharT>
SCN_PUBLIC bool basic_scan_istream_buffer<CharT>::do_sync(
    std::ptrdiff_t position)
{
    return sync_streambuf(position) == position;
}

template <typename CharT>
SCN_PUBLIC
basic_scan_istream_wrapper_buffer<CharT>::basic_scan_istream_wrapper_buffer(
    basic_scan_istream<CharT>& strm) noexcept
    : base(get_streambuf(strm), scan_istream_access::get_filebuf(strm)),
      m_unsynced(scan_istream_access::get_unsynced(strm))
{
    if (this->m_streambuf == nullptr) {
        this->m_source_error = detail::unexpected_scan_error(
            scan_error::invalid_source_state,
            "Failed to read from std::istream, null stream or stream buffer");
        return;
    }
    // A scan from the same stream buffer is already running on this thread, and
    // its buffer has taken the unsynced characters of the stream.
    // This buffer would read past them, so the nested scan fails instead.
    if (source_use_guard::is_in_use(this->m_streambuf)) {
        this->m_source_error = detail::unexpected_scan_error(
            scan_error::invalid_source_state, nested_source_scan_message);
        return;
    }
    // The unsynced characters have already been consumed from the stream
    this->m_putback_buffer = SCN_MOVE(m_unsynced);
    m_unsynced.clear();
}

template <typename CharT>
SCN_PUBLIC basic_scan_istream_wrapper_buffer<
    CharT>::~basic_scan_istream_wrapper_buffer() = default;

template <typename CharT>
SCN_PUBLIC bool basic_scan_istream_wrapper_buffer<CharT>::do_sync(
    std::ptrdiff_t position)
{
    const auto synced_position = this->sync_streambuf(position);
    if (synced_position == position) {
        return true;
    }
    const bool position_known = synced_position != impl::sync_position_unknown;
    // The characters from `position` up to `owed_up_to` were taken from the
    // stream, and couldn't be put back. They're kept as the unsynced
    // characters, which the next scan from the `std::istream` reads first.
    const auto owed_up_to =
        position_known ? synced_position : this->chars_available();
    if (owed_up_to <= position) {
        // There are none, e.g., when consuming a peeked character failed, and
        // the character is still in the stream
        return position_known;
    }
    detail::set_unsynced_after_sync(m_unsynced, position, owed_up_to,
                                    this->m_current_view,
                                    this->m_putback_buffer);
    return position_known;
}

template <typename CharT>
std::basic_streambuf<CharT>*
basic_scan_istream_wrapper_buffer<CharT>::get_streambuf(
    basic_scan_istream<CharT>& strm) noexcept
{
    if (auto* const filebuf = scan_istream_access::get_filebuf(strm)) {
        return filebuf;
    }
    auto* const stream = scan_istream_access::get_stream(strm);
    return stream ? stream->rdbuf() : nullptr;
}

template SCN_PUBLIC basic_scan_istream_buffer<char>::basic_scan_istream_buffer(
    std::streambuf*,
    const std::filebuf*) noexcept;
template SCN_PUBLIC basic_scan_istream_buffer<
    wchar_t>::basic_scan_istream_buffer(std::wstreambuf*,
                                        const std::wfilebuf*) noexcept;

template SCN_PUBLIC std::optional<bool> is_seekable_filebuf(
    const std::filebuf&);
template SCN_PUBLIC std::optional<bool> is_seekable_filebuf(
    const std::wfilebuf&);

template SCN_PUBLIC
    basic_scan_istream_buffer<char>::~basic_scan_istream_buffer();
template SCN_PUBLIC
    basic_scan_istream_buffer<wchar_t>::~basic_scan_istream_buffer();

template SCN_PUBLIC basic_scan_istream_wrapper_buffer<
    char>::basic_scan_istream_wrapper_buffer(scan_istream&) noexcept;
template SCN_PUBLIC basic_scan_istream_wrapper_buffer<
    wchar_t>::basic_scan_istream_wrapper_buffer(wscan_istream&) noexcept;

template SCN_PUBLIC basic_scan_istream_wrapper_buffer<
    char>::~basic_scan_istream_wrapper_buffer();
template SCN_PUBLIC basic_scan_istream_wrapper_buffer<
    wchar_t>::~basic_scan_istream_wrapper_buffer();

}  // namespace detail

template <typename CharT>
SCN_PUBLIC bool basic_scan_istream<CharT>::sync()
{
    if (m_unsynced.empty()) {
        return true;
    }
    // The buffer moves the unsynced characters into its putback buffer,
    // unless the stream can't be read from
    detail::basic_scan_istream_wrapper_buffer<CharT> buffer{*this};
    if (!buffer.get_source_error()) {
        return false;
    }
    return buffer.sync(0) && m_unsynced.empty();
}

template SCN_PUBLIC bool basic_scan_istream<char>::sync();
template SCN_PUBLIC bool basic_scan_istream<wchar_t>::sync();

#endif  // !SCN_DISABLE_IOSTREAM

SCN_END_NAMESPACE
}  // namespace scn
