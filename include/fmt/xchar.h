// Formatting library for C++ - optional wchar_t and exotic character support
//
// Copyright (c) 2012 - present, Victor Zverovich and {fmt} contributors
// All rights reserved.
//
// For the license information refer to format.h.

#ifndef FMT_XCHAR_H_
#define FMT_XCHAR_H_

#include "color.h"
#include "format.h"
#include "ostream.h"
#include "ranges.h"

#ifndef FMT_MODULE
#  include <cwchar>
#  if FMT_USE_LOCALE
#    include <locale>
#  endif
#endif

FMT_BEGIN_NAMESPACE
namespace detail {

template <typename T>
using is_exotic_char = bool_constant<!std::is_same<T, char>::value>;

template <typename S, typename = void> struct format_string_char {};

template <typename S>
struct format_string_char<
    S, void_t<decltype(sizeof(detail::to_string_view(std::declval<S>())))>> {
  using type = char_t<S>;
};

template <typename S>
struct format_string_char<
    S, enable_if_t<std::is_base_of<detail::compile_string, S>::value>> {
  using type = typename S::char_type;
};

template <typename S>
using format_string_char_t = typename format_string_char<S>::type;

inline auto write_loc(basic_appender<wchar_t> out, loc_value value,
                      const format_specs& specs, locale_ref loc) -> bool {
#if FMT_USE_LOCALE
  auto locale = loc.get<std::locale>();  // Workaround a gcc 14 bug (#4876).
  auto& numpunct = std::use_facet<std::numpunct<wchar_t>>(locale);
  auto separator = std::wstring();
  auto grouping = numpunct.grouping();
  if (!grouping.empty()) separator = std::wstring(1, numpunct.thousands_sep());
  return value.visit(loc_writer<wchar_t>{out, specs, separator, grouping, {}});
#endif
  return false;
}

template <typename Char>
void vformat_to(buffer<Char>& buf, basic_string_view<Char> fmt,
                basic_format_args<buffered_context<Char>> args,
                locale_ref loc = {}) {
  static_assert(!std::is_same<Char, char>::value, "");
  auto out = basic_appender<Char>(buf);
  parse_format_string(
      fmt, format_handler<Char>{parse_context<Char>(fmt), {out, args, loc}});
}
}  // namespace detail

FMT_BEGIN_EXPORT

/// A `wchar_t` counterpart of `string_view`.
using wstring_view = basic_string_view<wchar_t>;
/// A `wchar_t` counterpart of `format_parse_context`.
using wformat_parse_context = parse_context<wchar_t>;
/// A `wchar_t` counterpart of `context`.
using wformat_context = buffered_context<wchar_t>;
/// A `wchar_t` counterpart of `format_args`.
using wformat_args = basic_format_args<wformat_context>;
/// A `wchar_t` counterpart of `memory_buffer`.
using wmemory_buffer = basic_memory_buffer<wchar_t>;

/// A `Char` counterpart of `fstring`. Use `basic_format_string` in the public
/// API to prevent type deduction.
template <typename Char, typename... T> struct basic_fstring {
 private:
  basic_string_view<Char> str_;

  static constexpr int num_static_named_args =
      detail::count_static_named_args<T...>();

  using checker = detail::format_string_checker<
      Char, static_cast<int>(sizeof...(T)), num_static_named_args,
      num_static_named_args != detail::count_named_args<T...>()>;

  using arg_pack = detail::arg_pack<T...>;

 public:
  /// Alias for this type, used by `basic_format_string` to prevent type
  /// deduction.
  using t = basic_fstring;

  /**
   * Constructs a format string from an object convertible to
   * `basic_string_view<Char>`, checking at compile time that it is valid for
   * the argument types `T`.
   *
   * @param s The format string.
   */
  template <typename S,
            FMT_ENABLE_IF(
                std::is_convertible<const S&, basic_string_view<Char>>::value)>
  FMT_CONSTEVAL FMT_ALWAYS_INLINE basic_fstring(const S& s) : str_(s) {
    if (FMT_USE_CONSTEVAL)
      detail::parse_format_string<Char>(s, checker(s, arg_pack()));
  }
  /**
   * Constructs a format string from a compile-time string type, checking
   * that it is valid for the argument types `T`.
   *
   * @param s The compile-time string.
   */
  template <typename S,
            FMT_ENABLE_IF(std::is_base_of<detail::compile_string, S>::value&&
                              std::is_same<typename S::char_type, Char>::value)>
  FMT_ALWAYS_INLINE basic_fstring(const S& s) : str_(S()) {
    FMT_CONSTEXPR auto sv = basic_string_view<Char>(S());
    FMT_CONSTEXPR int ignore =
        (parse_format_string(sv, checker(sv, arg_pack())), 0);
    detail::ignore_unused(ignore, s);
  }
  /**
   * Constructs a format string from a runtime format string, skipping the
   * compile-time check.
   *
   * @param fmt The runtime format string.
   */
  basic_fstring(runtime_format_string<Char> fmt) : str_(fmt.str) {}

  /// Deprecated conversion to `basic_string_view<Char>`; use `get` instead.
  /// @return The underlying format string.
  FMT_DEPRECATED operator basic_string_view<Char>() const { return str_; }
  /**
   * Returns the underlying format string.
   *
   * @return The underlying format string.
   */
  auto get() const -> basic_string_view<Char> { return str_; }
};

/// A format string for character type `Char` that is validated at compile
/// time.
template <typename Char, typename... T>
using basic_format_string = basic_fstring<Char, T...>;

/// A `wchar_t` counterpart of `format_string`.
template <typename... T>
using wformat_string = typename basic_format_string<wchar_t, T...>::t;

/**
 * Creates a runtime format string from a `wchar_t` format string.
 *
 * @param s The format string to check at runtime.
 * @return A `runtime_format_string` object wrapping `s`.
 */
inline auto runtime(wstring_view s) -> runtime_format_string<wchar_t> {
  return {{s}};
}

/**
 * A `wchar_t` counterpart of `make_format_args`.
 *
 * @param args The arguments to store references to.
 * @return An object storing references to `args` that converts to
 *         `wformat_args`.
 */
template <typename... T>
constexpr auto make_wformat_args(T&... args)
    -> decltype(fmt::make_format_args<wformat_context>(args...)) {
  return fmt::make_format_args<wformat_context>(args...);
}

#if !FMT_USE_NONTYPE_TEMPLATE_ARGS
inline namespace literals {
inline auto operator""_a(const wchar_t* s, size_t) -> detail::udl_arg<wchar_t> {
  return {s};
}
}  // namespace literals
#endif

/**
 * A `wchar_t` counterpart of `fmt::arg`.
 *
 * @param name The name of the argument.
 * @param arg The argument value.
 * @return A named argument wrapping `arg` under `name`.
 */
template <typename T>
auto arg(const wchar_t* name, const T& arg) -> named_arg<T, wchar_t> {
  return {name, arg};
}

/// Returns a view that formats the iterator range `[begin, end)`, with an
/// exotic (non-`char`) character type, with elements separated by `sep`.
/// @param begin The iterator to the first element to format.
/// @param end The sentinel marking the end of the range.
/// @param sep The separator to insert between elements.
/// @return A view that formats `[begin, end)` with elements separated by
///   `sep`.
template <typename It, typename Sentinel, typename S,
          typename Char = typename decltype(detail::to_string_view(
              std::declval<S>()))::value_type,
          FMT_ENABLE_IF(detail::is_exotic_char<Char>::value)>
auto join(It begin, Sentinel end, S&& sep) -> join_view<It, Sentinel, Char> {
  return {begin, end, detail::to_string_view(sep)};
}

/// Returns a view that formats `range`, with an exotic (non-`char`)
/// character type, with elements separated by `sep`.
/// @param range The range to format.
/// @param sep The separator to insert between elements.
/// @return A view that formats `range` with elements separated by `sep`.
template <typename Range, typename S,
          typename Char = typename decltype(detail::to_string_view(
              std::declval<S>()))::value_type,
          FMT_ENABLE_IF(detail::is_exotic_char<Char>::value &&
                        !is_tuple_like<Range>::value)>
auto join(Range&& range, S&& sep)
    -> join_view<decltype(std::begin(range)), decltype(std::end(range)), Char> {
  return {std::begin(range), std::end(range), detail::to_string_view(sep)};
}

/// Returns a view that formats `list` with elements separated by `sep`.
/// @deprecated Use the range overload of `join` instead.
/// Returns a view that formats `list` with elements separated by `sep`.
/// @param list The list of elements to format.
/// @param sep The separator to insert between elements.
/// @return A view that formats `list` with elements separated by `sep`.
template <typename T>
FMT_DEPRECATED auto join(std::initializer_list<T> list, wstring_view sep)
    -> join_view<const T*, const T*, wchar_t> {
  return join(std::begin(list), std::end(list), sep);
}

/// Returns a view that formats `tuple`, with an exotic (non-`char`)
/// character type, with elements separated by `sep`.
/// @param tuple The tuple-like object to format.
/// @param sep The separator to insert between elements.
/// @return A view that formats `tuple` with elements separated by `sep`.
template <typename Tuple, typename S,
          typename Char = typename decltype(detail::to_string_view(
              std::declval<S>()))::value_type,
          FMT_ENABLE_IF(detail::is_exotic_char<Char>::value&&
                            is_tuple_like<Tuple>::value)>
auto join(const Tuple& tuple, S&& sep) -> tuple_join_view<Tuple, Char> {
  return {tuple, detail::to_string_view(sep)};
}

/// Formats `args` according to specifications in `fmt`, with an exotic
/// (non-`char`) character type, and returns the result as a string.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
/// @return The formatted result as a string.
template <typename Char, FMT_ENABLE_IF(!std::is_same<Char, char>::value)>
auto vformat(basic_string_view<Char> fmt,
             basic_format_args<buffered_context<Char>> args)
    -> std::basic_string<Char> {
  auto buf = basic_memory_buffer<Char>();
  detail::vformat_to(buf, fmt, args);
  return {buf.data(), buf.size()};
}

/// Formats `args` according to specifications in `fmt` and returns the
/// result as a `std::wstring`.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The formatted result as a `std::wstring`.
template <typename... T>
auto format(wformat_string<T...> fmt, T&&... args) -> std::wstring {
  return vformat(fmt.get(), fmt::make_wformat_args(args...));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// result to the output iterator `out`.
/// @param out The output iterator to write to.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return An iterator past the end of the output.
template <typename OutputIt, typename... T>
auto format_to(OutputIt out, wformat_string<T...> fmt, T&&... args)
    -> OutputIt {
  return vformat_to(out, fmt.get(), fmt::make_wformat_args(args...));
}

// Pass char_t as a default template parameter instead of using
// std::basic_string<char_t<S>> to reduce the symbol size.
/// Formats `args` according to specifications in `fmt`, with an exotic
/// (non-`char`, non-`wchar_t`) character type, and returns the result as a
/// string.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The formatted result as a string.
template <typename S, typename... T,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(!std::is_same<Char, char>::value &&
                        !std::is_same<Char, wchar_t>::value)>
auto format(const S& fmt, T&&... args) -> std::basic_string<Char> {
  return vformat(detail::to_string_view(fmt),
                 fmt::make_format_args<buffered_context<Char>>(args...));
}

/// Formats `args` according to specifications in `fmt`, using the given
/// locale, with an exotic character type, and returns the result as a
/// string.
/// @param loc The locale to use for locale-specific formatting.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
/// @return The formatted result as a string.
template <typename S, typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_exotic_char<Char>::value)>
inline auto vformat(locale_ref loc, const S& fmt,
                    basic_format_args<buffered_context<Char>> args)
    -> std::basic_string<Char> {
  auto buf = basic_memory_buffer<Char>();
  detail::vformat_to(buf, detail::to_string_view(fmt), args, loc);
  return {buf.data(), buf.size()};
}

/// Formats `args` according to specifications in `fmt`, using the given
/// locale, with an exotic character type, and returns the result as a
/// string.
/// @param loc The locale to use for locale-specific formatting.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The formatted result as a string.
template <typename S, typename... T,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_exotic_char<Char>::value)>
inline auto format(locale_ref loc, const S& fmt, T&&... args)
    -> std::basic_string<Char> {
  return vformat(loc, detail::to_string_view(fmt),
                 fmt::make_format_args<buffered_context<Char>>(args...));
}

/// Formats `args` according to specifications in `fmt`, with an exotic
/// character type, and writes the result to the output iterator `out`.
/// @param out The output iterator to write to.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
/// @return An iterator past the end of the output.
template <typename OutputIt, typename S,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_output_iterator<OutputIt, Char>::value&&
                            detail::is_exotic_char<Char>::value)>
auto vformat_to(OutputIt out, const S& fmt,
                basic_format_args<buffered_context<Char>> args) -> OutputIt {
  auto&& buf = detail::get_buffer<Char>(out);
  detail::vformat_to(buf, detail::to_string_view(fmt), args);
  return detail::get_iterator(buf, out);
}

/// Formats `args` according to specifications in `fmt`, with an exotic
/// (non-`char`, non-`wchar_t`) character type, and writes the result to the
/// output iterator `out`.
/// @param out The output iterator to write to.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return An iterator past the end of the output.
template <typename OutputIt, typename S, typename... T,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_output_iterator<OutputIt, Char>::value &&
                        !std::is_same<Char, char>::value &&
                        !std::is_same<Char, wchar_t>::value)>
inline auto format_to(OutputIt out, const S& fmt, T&&... args) -> OutputIt {
  return vformat_to(out, detail::to_string_view(fmt),
                    fmt::make_format_args<buffered_context<Char>>(args...));
}

/// Formats `args` according to specifications in `fmt`, using the given
/// locale, with an exotic character type, and writes the result to the
/// output iterator `out`.
/// @param out The output iterator to write to.
/// @param loc The locale to use for locale-specific formatting.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
/// @return An iterator past the end of the output.
template <typename S, typename OutputIt, typename... Args,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_output_iterator<OutputIt, Char>::value&&
                            detail::is_exotic_char<Char>::value)>
inline auto vformat_to(OutputIt out, locale_ref loc, const S& fmt,
                       basic_format_args<buffered_context<Char>> args)
    -> OutputIt {
  auto&& buf = detail::get_buffer<Char>(out);
  vformat_to(buf, detail::to_string_view(fmt), args, loc);
  return detail::get_iterator(buf, out);
}

/// Formats `args` according to specifications in `fmt`, using the given
/// locale, with an exotic character type, and writes the result to the
/// output iterator `out`.
/// @param out The output iterator to write to.
/// @param loc The locale to use for locale-specific formatting.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return An iterator past the end of the output.
template <typename OutputIt, typename S, typename... T,
          typename Char = detail::format_string_char_t<S>,
          bool enable = detail::is_output_iterator<OutputIt, Char>::value &&
                        detail::is_exotic_char<Char>::value>
inline auto format_to(OutputIt out, locale_ref loc, const S& fmt, T&&... args)
    -> typename std::enable_if<enable, OutputIt>::type {
  return vformat_to(out, loc, detail::to_string_view(fmt),
                    fmt::make_format_args<buffered_context<Char>>(args...));
}

/// Formats `args` according to specifications in `fmt`, with an exotic
/// character type, writes up to `n` characters of the result to the output
/// iterator `out` and returns the total (not truncated) output size and the
/// iterator past the end of the output range.
/// @param out The output iterator to write to.
/// @param n The maximum number of characters to write.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
/// @return The total (not truncated) output size and the iterator past the
///   end of the output range.
template <typename OutputIt, typename Char, typename... Args,
          FMT_ENABLE_IF(detail::is_output_iterator<OutputIt, Char>::value&&
                            detail::is_exotic_char<Char>::value)>
inline auto vformat_to_n(OutputIt out, size_t n, basic_string_view<Char> fmt,
                         basic_format_args<buffered_context<Char>> args)
    -> format_to_n_result<OutputIt> {
  using traits = detail::fixed_buffer_traits;
  auto buf = detail::iterator_buffer<OutputIt, Char, traits>(out, n);
  detail::vformat_to(buf, fmt, args);
  return {buf.out(), buf.count()};
}

/// Formats `args` according to specifications in `fmt`, writes up to `n`
/// characters of the result to the output iterator `out` and returns the
/// total (not truncated) output size and the iterator past the end of the
/// output range.
/// @param out The output iterator to write to.
/// @param n The maximum number of characters to write.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The total (not truncated) output size and the iterator past the
///   end of the output range.
template <typename OutputIt, typename... T,
          FMT_ENABLE_IF(detail::is_output_iterator<OutputIt, wchar_t>::value)>
FMT_INLINE auto format_to_n(OutputIt out, size_t n, wformat_string<T...> fmt,
                            T&&... args) -> format_to_n_result<OutputIt> {
  return vformat_to_n(out, n, fmt.get(), fmt::make_wformat_args(args...));
}

/// Formats `args` according to specifications in `fmt`, with an exotic
/// (non-`char`, non-`wchar_t`) character type, writes up to `n` characters
/// of the result to the output iterator `out` and returns the total (not
/// truncated) output size and the iterator past the end of the output
/// range.
/// @param out The output iterator to write to.
/// @param n The maximum number of characters to write.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The total (not truncated) output size and the iterator past the
///   end of the output range.
template <typename OutputIt, typename S, typename... T,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_output_iterator<OutputIt, Char>::value &&
                        !std::is_same<Char, char>::value &&
                        !std::is_same<Char, wchar_t>::value)>
inline auto format_to_n(OutputIt out, size_t n, const S& fmt, T&&... args)
    -> format_to_n_result<OutputIt> {
  return vformat_to_n(out, n, fmt::basic_string_view<Char>(fmt),
                      fmt::make_format_args<buffered_context<Char>>(args...));
}

/// Returns the number of characters in the output of `format(fmt,
/// args...)`, for an exotic character type, without writing the output
/// anywhere.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The number of characters in the formatted output.
template <typename S, typename... T,
          typename Char = detail::format_string_char_t<S>,
          FMT_ENABLE_IF(detail::is_exotic_char<Char>::value)>
inline auto formatted_size(const S& fmt, T&&... args) -> size_t {
  auto buf = detail::counting_buffer<Char>();
  detail::vformat_to(buf, detail::to_string_view(fmt),
                     fmt::make_format_args<buffered_context<Char>>(args...));
  return buf.count();
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to the file `f`.
/// @param f The file to write to.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
inline void vprint(std::FILE* f, wstring_view fmt, wformat_args args) {
  auto buf = wmemory_buffer();
  detail::vformat_to(buf, fmt, args);
  buf.push_back(L'\0');
  if (std::fputws(buf.data(), f) == -1)
    FMT_THROW(system_error(errno, FMT_STRING("cannot write to file")));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to `stdout`.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
inline void vprint(wstring_view fmt, wformat_args args) {
  vprint(stdout, fmt, args);
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to the file `f`.
/// @param f The file to write to.
/// @param fmt The format string.
/// @param args The arguments to format.
template <typename... T>
void print(std::FILE* f, wformat_string<T...> fmt, T&&... args) {
  return vprint(f, fmt.get(), fmt::make_wformat_args(args...));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to `stdout`.
/// @param fmt The format string.
/// @param args The arguments to format.
template <typename... T> void print(wformat_string<T...> fmt, T&&... args) {
  return vprint(fmt.get(), fmt::make_wformat_args(args...));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to the file `f` followed by a newline.
/// @param f The file to write to.
/// @param fmt The format string.
/// @param args The arguments to format.
template <typename... T>
void println(std::FILE* f, wformat_string<T...> fmt, T&&... args) {
  return print(f, L"{}\n", fmt::format(fmt, std::forward<T>(args)...));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to `stdout` followed by a newline.
/// @param fmt The format string.
/// @param args The arguments to format.
template <typename... T> void println(wformat_string<T...> fmt, T&&... args) {
  return print(L"{}\n", fmt::format(fmt, std::forward<T>(args)...));
}

/// Formats `args` according to specifications in `fmt`, applying the text
/// style `ts`, and returns the result as a `std::wstring`.
/// @param ts The text style (colors, emphasis) to apply.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
/// @return The formatted result as a `std::wstring`.
inline auto vformat(text_style ts, wstring_view fmt, wformat_args args)
    -> std::wstring {
  auto buf = wmemory_buffer();
  detail::vformat_to(buf, ts, fmt, args);
  return {buf.data(), buf.size()};
}

/// Formats `args` according to specifications in `fmt`, applying the text
/// style `ts`, and returns the result as a `std::wstring`.
/// @param ts The text style (colors, emphasis) to apply.
/// @param fmt The format string.
/// @param args The arguments to format.
/// @return The formatted result as a `std::wstring`.
template <typename... T>
inline auto format(text_style ts, wformat_string<T...> fmt, T&&... args)
    -> std::wstring {
  return fmt::vformat(ts, fmt.get(), fmt::make_wformat_args(args...));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to the stream `os`.
/// @param os The output stream to write to.
/// @param fmt The format string.
/// @param args The type-erased arguments to format.
inline void vprint(std::wostream& os, wstring_view fmt, wformat_args args) {
  auto buffer = basic_memory_buffer<wchar_t>();
  detail::vformat_to(buffer, fmt, args);
  detail::write_buffer(os, buffer);
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to the stream `os`.
/// @param os The output stream to write to.
/// @param fmt The format string.
/// @param args The arguments to format.
template <typename... T>
void print(std::wostream& os, wformat_string<T...> fmt, T&&... args) {
  vprint(os, fmt.get(),
         fmt::make_format_args<buffered_context<wchar_t>>(args...));
}

/// Formats `args` according to specifications in `fmt` and writes the
/// output to the stream `os` followed by a newline.
/// @param os The output stream to write to.
/// @param fmt The format string.
/// @param args The arguments to format.
template <typename... T>
void println(std::wostream& os, wformat_string<T...> fmt, T&&... args) {
  print(os, L"{}\n", fmt::format(fmt, std::forward<T>(args)...));
}

/// Converts `value` to `std::wstring` using the default format for type `T`.
/// @param value The value to convert.
/// @return The default wide-string representation of `value`.
template <typename T> inline auto to_wstring(const T& value) -> std::wstring {
  return format(FMT_STRING(L"{}"), value);
}
FMT_END_EXPORT
FMT_END_NAMESPACE

#endif  // FMT_XCHAR_H_
