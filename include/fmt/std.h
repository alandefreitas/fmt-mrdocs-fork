// Formatting library for C++ - formatters for standard library types
//
// Copyright (c) 2012 - present, Victor Zverovich and {fmt} contributors
// All rights reserved.
//
// For the license information refer to format.h.

#ifndef FMT_STD_H_
#define FMT_STD_H_

#include "format.h"
#include "ostream.h"

#ifndef FMT_MODULE
#  include <atomic>
#  include <bitset>
#  include <complex>
#  include <cstddef>     // std::byte
#  include <exception>   // std::exception
#  include <functional>  // std::reference_wrapper
#  include <memory>
#  include <thread>
#  include <type_traits>
#  include <typeinfo>  // std::type_info
#  include <utility>   // std::make_index_sequence

// Check FMT_CPLUSPLUS to suppress a bogus warning in MSVC.
#  if FMT_CPLUSPLUS >= 201703L
#    if FMT_HAS_INCLUDE(<filesystem>) && \
        (!defined(FMT_CPP_LIB_FILESYSTEM) || FMT_CPP_LIB_FILESYSTEM != 0)
#      include <filesystem>
#    endif
#    if FMT_HAS_INCLUDE(<variant>)
#      include <variant>
#    endif
#    if FMT_HAS_INCLUDE(<optional>)
#      include <optional>
#    endif
#  endif
// Use > instead of >= in the version check because <source_location> may be
// available after C++17 but before C++20 is marked as implemented.
#  if FMT_CPLUSPLUS > 201703L && FMT_HAS_INCLUDE(<source_location>)
#    include <source_location>
#  endif
#  if FMT_CPLUSPLUS > 202002L && FMT_HAS_INCLUDE(<expected>)
#    include <expected>
#  endif
#endif  // FMT_MODULE

#if FMT_HAS_INCLUDE(<version>)
#  include <version>
#endif

// GCC 4 does not support FMT_HAS_INCLUDE.
#if FMT_HAS_INCLUDE(<cxxabi.h>) || defined(__GLIBCXX__)
#  include <cxxabi.h>
// Android NDK with gabi++ library on some architectures does not implement
// abi::__cxa_demangle().
#  ifndef __GABIXX_CXXABI_H__
#    define FMT_HAS_ABI_CXA_DEMANGLE
#  endif
#endif

#ifdef FMT_CPP_LIB_FILESYSTEM
// Use the provided definition.
#elif defined(__cpp_lib_filesystem)
#  define FMT_CPP_LIB_FILESYSTEM __cpp_lib_filesystem
#else
#  define FMT_CPP_LIB_FILESYSTEM 0
#endif

#ifdef FMT_CPP_LIB_VARIANT
// Use the provided definition.
#elif defined(__cpp_lib_variant)
#  define FMT_CPP_LIB_VARIANT __cpp_lib_variant
#else
#  define FMT_CPP_LIB_VARIANT 0
#endif

FMT_BEGIN_NAMESPACE
namespace detail {

#ifdef FMT_USE_BITINT
// Use the provided definition.
#elif FMT_CLANG_VERSION >= 1500 && !defined(__CUDACC__)
#  define FMT_USE_BITINT 1
#else
#  define FMT_USE_BITINT 0
#endif

#if FMT_USE_BITINT
FMT_PRAGMA_CLANG(diagnostic ignored "-Wbit-int-extension")
template <int N> using bitint = _BitInt(N);
template <int N> using ubitint = unsigned _BitInt(N);
#else
template <int N> struct bitint {};
template <int N> struct ubitint {};
#endif  // FMT_USE_BITINT

#if FMT_CPP_LIB_FILESYSTEM

template <typename Char, typename PathChar>
auto get_path_string(const std::filesystem::path& p,
                     const std::basic_string<PathChar>& native) {
  if constexpr (std::is_same_v<Char, char> &&
                std::is_same_v<PathChar, wchar_t>) {
    return to_utf8<wchar_t>(native, to_utf8_error_policy::wtf);
  } else {
    return p.string<Char>();
  }
}

template <typename Char, typename PathChar>
void write_escaped_path(basic_memory_buffer<Char>& quoted,
                        const std::filesystem::path& p,
                        const std::basic_string<PathChar>& native) {
  if constexpr (std::is_same_v<Char, char> &&
                std::is_same_v<PathChar, wchar_t>) {
    auto buf = basic_memory_buffer<wchar_t>();
    write_escaped_string<wchar_t>(std::back_inserter(buf), native);
    bool valid = to_utf8<wchar_t>::convert(quoted, {buf.data(), buf.size()});
    FMT_ASSERT(valid, "invalid utf16");
  } else if constexpr (std::is_same_v<Char, PathChar>) {
    write_escaped_string<std::filesystem::path::value_type>(
        std::back_inserter(quoted), native);
  } else {
    write_escaped_string<Char>(std::back_inserter(quoted), p.string<Char>());
  }
}

#endif  // FMT_CPP_LIB_FILESYSTEM

#if defined(__cpp_lib_expected) || FMT_CPP_LIB_VARIANT

template <typename Char, typename OutputIt, typename T, typename FormatContext>
FMT_CONSTEXPR auto write_escaped_alternative(OutputIt out, const T& v,
                                             FormatContext& ctx) -> OutputIt {
  if constexpr (has_to_string_view<T>::value)
    return write_escaped_string<Char>(out, detail::to_string_view(v));
  if constexpr (std::is_same_v<T, Char>) return write_escaped_char(out, v);

  formatter<std::remove_cv_t<T>, Char> underlying;
  maybe_set_debug_format(underlying, true);
  return underlying.format(v, ctx);
}
#endif

#if FMT_CPP_LIB_VARIANT

template <typename> struct is_variant_like_ : std::false_type {};
template <typename... Types>
struct is_variant_like_<std::variant<Types...>> : std::true_type {};

template <typename Variant, typename Char> class is_variant_formattable {
  template <size_t... Is>
  static auto check(std::index_sequence<Is...>) -> std::conjunction<
      is_formattable<std::variant_alternative_t<Is, Variant>, Char>...>;

 public:
  static constexpr bool value = decltype(check(
      std::make_index_sequence<std::variant_size<Variant>::value>()))::value;
};

#endif  // FMT_CPP_LIB_VARIANT

#if FMT_USE_RTTI
inline auto normalize_libcxx_inline_namespaces(string_view demangled_name_view,
                                               char* begin) -> string_view {
  // Normalization of stdlib inline namespace names.
  // libc++ inline namespaces.
  //  std::__1::*       -> std::*
  //  std::__1::__fs::* -> std::*
  // libstdc++ inline namespaces.
  //  std::__cxx11::*             -> std::*
  //  std::filesystem::__cxx11::* -> std::filesystem::*
  if (demangled_name_view.starts_with("std::")) {
    char* to = begin + 5;  // std::
    for (const char *from = to, *end = begin + demangled_name_view.size();
         from < end;) {
      // This is safe, because demangled_name is NUL-terminated.
      if (from[0] == '_' && from[1] == '_') {
        const char* next = from + 1;
        while (next < end && *next != ':') next++;
        if (next[0] == ':' && next[1] == ':') {
          from = next + 2;
          continue;
        }
      }
      *to++ = *from++;
    }
    demangled_name_view = {begin, detail::to_unsigned(to - begin)};
  }
  return demangled_name_view;
}

template <class OutputIt>
auto normalize_msvc_abi_name(string_view abi_name_view, OutputIt out)
    -> OutputIt {
  const string_view demangled_name(abi_name_view);
  for (size_t i = 0; i < demangled_name.size(); ++i) {
    auto sub = demangled_name;
    sub.remove_prefix(i);
    if (sub.starts_with("enum ")) {
      i += 4;
      continue;
    }
    if (sub.starts_with("class ") || sub.starts_with("union ")) {
      i += 5;
      continue;
    }
    if (sub.starts_with("struct ")) {
      i += 6;
      continue;
    }
    if (*sub.begin() != ' ') *out++ = *sub.begin();
  }
  return out;
}

template <typename OutputIt>
auto write_demangled_name(OutputIt out, const std::type_info& ti) -> OutputIt {
#  ifdef FMT_HAS_ABI_CXA_DEMANGLE
  int status = 0;
  size_t size = 0;
  std::unique_ptr<char, void (*)(void*)> demangled_name_ptr(
      abi::__cxa_demangle(ti.name(), nullptr, &size, &status), &free);

  string_view demangled_name_view;
  if (demangled_name_ptr) {
    demangled_name_view = normalize_libcxx_inline_namespaces(
        demangled_name_ptr.get(), demangled_name_ptr.get());
  } else {
    demangled_name_view = string_view(ti.name());
  }
  return detail::write_bytes<char>(out, demangled_name_view);
#  elif FMT_MSC_VERSION && defined(_MSVC_STL_UPDATE)
  return normalize_msvc_abi_name(ti.name(), out);
#  elif FMT_MSC_VERSION && defined(_LIBCPP_VERSION)
  const string_view demangled_name = ti.name();
  std::string name_copy(demangled_name.size(), '\0');
  // normalize_msvc_abi_name removes class, struct, union etc that MSVC has in
  // front of types
  name_copy.erase(normalize_msvc_abi_name(demangled_name, name_copy.begin()),
                  name_copy.end());
  // normalize_libcxx_inline_namespaces removes the inline __1, __2, etc
  // namespaces libc++ uses for ABI versioning On MSVC ABI + libc++
  // environments, we need to eliminate both of them.
  const string_view normalized_name =
      normalize_libcxx_inline_namespaces(name_copy, name_copy.data());
  return detail::write_bytes<char>(out, normalized_name);
#  else
  return detail::write_bytes<char>(out, string_view(ti.name()));
#  endif
}

#endif  // FMT_USE_RTTI

template <typename T, typename Enable = void>
struct has_flip : std::false_type {};

template <typename T>
struct has_flip<T, void_t<decltype(std::declval<T>().flip())>>
    : std::true_type {};

template <typename T> struct is_bit_reference_like {
  static constexpr bool value = std::is_convertible<T, bool>::value &&
                                std::is_nothrow_assignable<T, bool>::value &&
                                has_flip<T>::value;
};

// Workaround for libc++ incompatibility with C++ standard.
// According to the Standard, `bitset::operator[] const` returns bool.
#if defined(_LIBCPP_VERSION) && !defined(FMT_IMPORT_STD)
template <typename C>
struct is_bit_reference_like<std::__bit_const_reference<C>> {
  static constexpr bool value = true;
};
#endif

template <typename T, typename Enable = void>
struct has_format_as : std::false_type {};
template <typename T>
struct has_format_as<T, void_t<decltype(format_as(std::declval<const T&>()))>>
    : std::true_type {};

template <typename T, typename Enable = void>
struct has_format_as_member : std::false_type {};
template <typename T>
struct has_format_as_member<
    T, void_t<decltype(formatter<T>::format_as(std::declval<const T&>()))>>
    : std::true_type {};

}  // namespace detail

/// Returns `p.get()` as a `const void*` for use with the `{}` pointer
/// format.
/// @param p The `unique_ptr` whose managed pointer is returned.
/// @return The raw pointer managed by `p`.
template <typename T, typename Deleter>
auto ptr(const std::unique_ptr<T, Deleter>& p) -> const void* {
  return p.get();
}
/// Returns `p.get()` as a `const void*` for use with the `{}` pointer
/// format.
/// @param p The `shared_ptr` whose managed pointer is returned.
/// @return The raw pointer managed by `p`.
template <typename T> auto ptr(const std::shared_ptr<T>& p) -> const void* {
  return p.get();
}

#if FMT_CPP_LIB_FILESYSTEM

/// Formats `std::filesystem::path`, honoring the `?` debug-quoting and
/// `g` generic-path-format specifiers.
template <typename Char> struct formatter<std::filesystem::path, Char> {
 private:
  format_specs specs_;
  detail::arg_ref<Char> width_ref_;
  bool debug_ = false;
  char path_type_ = 0;

 public:
  /// Enables or disables debug (quoted) formatting.
  /// @param set `true` to quote and escape the formatted path.
  FMT_CONSTEXPR void set_debug_format(bool set = true) { debug_ = set; }

  /// Parses the path-specific format specifier, e.g. width, `?`, or `g`.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) {
    auto it = ctx.begin(), end = ctx.end();
    if (it == end) return it;

    it = detail::parse_align(it, end, specs_);
    if (it == end) return it;

    Char c = *it;
    if ((c >= '1' && c <= '9') || c == '{')
      it = detail::parse_width(it, end, specs_, width_ref_, ctx);
    if (it != end && *it == '?') {
      debug_ = true;
      ++it;
    }
    if (it != end && (*it == 'g')) path_type_ = detail::to_ascii(*it++);
    return it;
  }

  /// Formats `p` into `ctx`, applying width and the parsed debug/generic
  /// options.
  /// @param p The filesystem path to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::filesystem::path& p, FormatContext& ctx) const {
    auto specs = specs_;
    auto path_string =
        !path_type_ ? p.native()
                    : p.generic_string<std::filesystem::path::value_type>();

    detail::handle_dynamic_spec(specs.dynamic_width(), specs.width, width_ref_,
                                ctx);
    if (!debug_) {
      auto s = detail::get_path_string<Char>(p, path_string);
      return detail::write(ctx.out(), basic_string_view<Char>(s), specs);
    }
    auto quoted = basic_memory_buffer<Char>();
    detail::write_escaped_path(quoted, p, path_string);
    return detail::write(ctx.out(),
                         basic_string_view<Char>(quoted.data(), quoted.size()),
                         specs);
  }
};

/// A `std::filesystem::path` subclass whose `string()`-like accessors
/// return UTF-8 encoded strings regardless of platform.
class path : public std::filesystem::path {
 public:
  /// Returns the path as a UTF-8 encoded string, formatted for display.
  /// @return The native-format path, converted to UTF-8.
  auto display_string() const -> std::string {
    const std::filesystem::path& base = *this;
    return fmt::format(FMT_STRING("{}"), base);
  }
  /// Returns the path in the native narrow (system) encoding.
  /// @return The result of `string()`.
  auto system_string() const -> std::string { return string(); }

  /// Returns the generic-format path as a UTF-8 encoded, debug-quoted
  /// string.
  /// @return The generic-format path, quoted and escaped for display.
  auto generic_display_string() const -> std::string {
    const std::filesystem::path& base = *this;
    return fmt::format(FMT_STRING("{:g}"), base);
  }
  /// Returns the generic-format path in the native narrow encoding.
  /// @return The result of `generic_string()`.
  auto generic_system_string() const -> std::string { return generic_string(); }
};

#endif  // FMT_CPP_LIB_FILESYSTEM

/// Formats `std::bitset<N>` as a string of `'0'`/`'1'` characters, most
/// significant bit first.
template <size_t N, typename Char>
struct formatter<std::bitset<N>, Char>
    : nested_formatter<basic_string_view<Char>, Char> {
 private:
  // This is a functor because C++11 doesn't support generic lambdas.
  struct writer {
    const std::bitset<N>& bs;

    template <typename OutputIt>
    FMT_CONSTEXPR auto operator()(OutputIt out) -> OutputIt {
      for (auto pos = N; pos > 0; --pos)
        out = detail::write<Char>(out, bs[pos - 1] ? Char('1') : Char('0'));
      return out;
    }
  };

 public:
  /// Formats `bs` as a bit string into `ctx`.
  /// @param bs The bitset to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::bitset<N>& bs, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    return this->write_padded(ctx, writer{bs});
  }
};

/// Formats `std::thread::id` the same way as its `operator<<` overload,
/// via `basic_ostream_formatter`.
template <typename Char>
struct formatter<std::thread::id, Char> : basic_ostream_formatter<Char> {};

#ifdef __cpp_lib_optional
/// Formats `std::optional<T>` as `optional(value)`, or as `none` when it
/// is empty.
template <typename T, typename Char>
struct formatter<std::optional<T>, Char,
                 std::enable_if_t<is_formattable<T, Char>::value>> {
 private:
  formatter<std::remove_cv_t<T>, Char> underlying_;
  static constexpr basic_string_view<Char> optional =
      detail::string_literal<Char, 'o', 'p', 't', 'i', 'o', 'n', 'a', 'l',
                             '('>{};
  static constexpr basic_string_view<Char> none =
      detail::string_literal<Char, 'n', 'o', 'n', 'e'>{};

 public:
  /// Parses the format specifier for the underlying value's formatter.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) {
    detail::maybe_set_debug_format(underlying_, true);
    return underlying_.parse(ctx);
  }

  /// Formats `opt` as `optional(value)`, or as `none` when empty, into
  /// `ctx`.
  /// @param opt The optional value to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::optional<T>& opt, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    if (!opt) return detail::write<Char>(ctx.out(), none);

    auto out = ctx.out();
    out = detail::write<Char>(out, optional);
    ctx.advance_to(out);
    out = underlying_.format(*opt, ctx);
    return detail::write(out, ')');
  }
};
#endif  // __cpp_lib_optional

#ifdef __cpp_lib_expected
/// Formats `std::expected<T, E>` as `expected(value)` when it holds a
/// value, or as `unexpected(error)` when it holds an error.
template <typename T, typename E, typename Char>
struct formatter<std::expected<T, E>, Char,
                 std::enable_if_t<(std::is_void<T>::value ||
                                   is_formattable<T, Char>::value) &&
                                  is_formattable<E, Char>::value>> {
  /// Accepts no format specifier of its own; returns `ctx` unchanged.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) -> const Char* {
    return ctx.begin();
  }

  /// Formats `value` as `expected(value)` or `unexpected(error)` into
  /// `ctx`.
  /// @param value The expected object to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::expected<T, E>& value, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    auto out = ctx.out();

    if (value.has_value()) {
      out = detail::write<Char>(out, "expected(");
      if constexpr (!std::is_void<T>::value)
        out = detail::write_escaped_alternative<Char>(out, *value, ctx);
    } else {
      out = detail::write<Char>(out, "unexpected(");
      out = detail::write_escaped_alternative<Char>(out, value.error(), ctx);
    }
    *out++ = ')';
    return out;
  }
};

/// Formats `std::unexpected<E>` as `unexpected(error)`.
template <typename E, typename Char>
struct formatter<std::unexpected<E>, Char,
                 std::enable_if_t<is_formattable<E, Char>::value>> {
  /// Accepts no format specifier of its own; returns `ctx` unchanged.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) -> const Char* {
    return ctx.begin();
  }

  /// Formats `value` as `unexpected(error)` into `ctx`.
  /// @param value The unexpected object to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::unexpected<E>& value, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    auto out = ctx.out();

    out = detail::write<Char>(out, "unexpected(");
    out = detail::write_escaped_alternative<Char>(out, value.error(), ctx);

    *out++ = ')';
    return out;
  }
};
#endif  // __cpp_lib_expected

#ifdef __cpp_lib_source_location
/// Formats `std::source_location` as `file:line:column: function`.
template <> struct formatter<std::source_location> {
  /// Accepts no format specifier of its own; returns `ctx` unchanged.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<>& ctx) { return ctx.begin(); }

  /// Formats `loc` as `file:line:column: function` into `ctx`.
  /// @param loc The source location to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::source_location& loc, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    auto out = ctx.out();
    out = detail::write(out, loc.file_name());
    out = detail::write(out, ':');
    out = detail::write<char>(out, loc.line());
    out = detail::write(out, ':');
    out = detail::write<char>(out, loc.column());
    out = detail::write(out, ": ");
    out = detail::write(out, loc.function_name());
    return out;
  }
};
#endif

#if FMT_CPP_LIB_VARIANT

/// Detects whether `T` is a variant-like type, i.e. exposes the
/// `std::variant`-style `index()`/`std::visit` interface.
template <typename T> struct is_variant_like {
  /// `true` if `T` is variant-like, `false` otherwise.
  static constexpr bool value = detail::is_variant_like_<T>::value;
};

/// Formats `std::monostate` as the literal string `monostate`.
template <typename Char> struct formatter<std::monostate, Char> {
  /// Accepts no format specifier of its own; returns `ctx` unchanged.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) -> const Char* {
    return ctx.begin();
  }

  /// Writes the literal string `monostate` into `ctx`.
  /// @param value The monostate object to format (carries no data).
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  FMT_CONSTEXPR auto format([[maybe_unused]] const std::monostate& value,
                            FormatContext& ctx) const
      -> decltype(ctx.out()) {
    return detail::write<Char>(ctx.out(), "monostate");
  }
};

/// Formats a variant-like type as `variant(alternative)`, or as
/// `valueless by exception` if it holds no value.
template <typename Variant, typename Char>
struct formatter<Variant, Char,
                 std::enable_if_t<std::conjunction_v<
                     is_variant_like<Variant>,
                     detail::is_variant_formattable<Variant, Char>>>> {
  /// Accepts no format specifier of its own; returns `ctx` unchanged.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) -> const Char* {
    return ctx.begin();
  }

  /// Formats `value` as `variant(alternative)` into `ctx`.
  /// @param value The variant-like object to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  FMT_CONSTEXPR20 auto format(const Variant& value, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    auto out = ctx.out();

    out = detail::write<Char>(out, "variant(");
    FMT_TRY {
      std::visit(
          [&](const auto& v) {
            out = detail::write_escaped_alternative<Char>(out, v, ctx);
          },
          value);
    }
    FMT_CATCH(const std::bad_variant_access&) {
      detail::write<Char>(out, "valueless by exception");
    }
    *out++ = ')';
    return out;
  }
};

#endif  // FMT_CPP_LIB_VARIANT

/// Formats `std::error_code` as `category:value`, or as its `message()`
/// when the `s` type specifier is given.
template <> struct formatter<std::error_code> {
 private:
  format_specs specs_;
  detail::arg_ref<char> width_ref_;
  bool debug_ = false;

 public:
  /// Enables (or disables) debug-quoting of the formatted output.
  /// @param set Whether debug format is enabled.
  FMT_CONSTEXPR void set_debug_format(bool set = true) { debug_ = set; }

  /// Parses fill/align/width, the `?` debug flag, and the `s` (message)
  /// type specifier.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<>& ctx) -> const char* {
    auto it = ctx.begin(), end = ctx.end();
    if (it == end) return it;

    it = detail::parse_align(it, end, specs_);

    char c = *it;
    if (it != end && ((c >= '1' && c <= '9') || c == '{'))
      it = detail::parse_width(it, end, specs_, width_ref_, ctx);

    if (it != end && *it == '?') {
      debug_ = true;
      ++it;
    }
    if (it != end && *it == 's') {
      specs_.set_type(presentation_type::string);
      ++it;
    }
    return it;
  }

  /// Formats `ec` as `category:value`, or as `ec.message()` when the `s`
  /// specifier was given, into `ctx`.
  /// @param ec The error code to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  FMT_CONSTEXPR20 auto format(const std::error_code& ec,
                              FormatContext& ctx) const -> decltype(ctx.out()) {
    auto specs = specs_;
    detail::handle_dynamic_spec(specs.dynamic_width(), specs.width, width_ref_,
                                ctx);
    auto buf = memory_buffer();
    if (specs_.type() == presentation_type::string) {
      buf.append(ec.message());
    } else {
      buf.append(string_view(ec.category().name()));
      buf.push_back(':');
      detail::write<char>(appender(buf), ec.value());
    }
    auto quoted = memory_buffer();
    auto str = string_view(buf.data(), buf.size());
    if (debug_) {
      detail::write_escaped_string<char>(std::back_inserter(quoted), str);
      str = string_view(quoted.data(), quoted.size());
    }
    return detail::write<char>(ctx.out(), str, specs);
  }
};

#if FMT_USE_RTTI
/// Formats `std::type_info` as its demangled type name.
template <> struct formatter<std::type_info> {
 public:
  /// Accepts no format specifier of its own; returns `ctx` unchanged.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<>& ctx) -> const char* {
    return ctx.begin();
  }

  /// Writes the demangled name of `ti` into `ctx`.
  /// @param ti The type info to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename Context>
  auto format(const std::type_info& ti, Context& ctx) const
      -> decltype(ctx.out()) {
    return detail::write_demangled_name(ctx.out(), ti);
  }
};
#endif  // FMT_USE_RTTI

/// Formats any type derived from `std::exception` as its `what()` message,
/// optionally prefixed with its demangled type name when the `t`
/// specifier is given.
template <typename T>
struct formatter<
    T, char,
    typename std::enable_if<std::is_base_of<std::exception, T>::value>::type> {
 private:
  format_specs specs_;
  detail::arg_ref<char> width_ref_;
  bool with_typename_ = false;

 public:
  /// Parses fill/align/width and the `t` (with-typename) type specifier.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<>& ctx) -> const char* {
    auto it = ctx.begin();
    auto end = ctx.end();
    if (it == end || *it == '}') return it;

    it = detail::parse_align(it, end, specs_);
    if (it == end) return it;

    char c = *it;
    if ((c >= '1' && c <= '9') || c == '{')
      it = detail::parse_width(it, end, specs_, width_ref_, ctx);
    if (it != end && *it == 't') {
      ++it;
      with_typename_ = FMT_USE_RTTI != 0;
    }
    return it;
  }

  /// Formats `ex`'s message (and optionally its type name) into `ctx`,
  /// applying the parsed fill/align/width.
  /// @param ex The exception to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename Context>
  auto format(const std::exception& ex, Context& ctx) const
      -> decltype(ctx.out()) {
    // Common case: no width requested, so write directly without buffering.
    if (specs_.width == 0 && specs_.dynamic_width() == arg_id_kind::none)
      return write(ctx.out(), ex);
    auto buf = memory_buffer();
    write(appender(buf), ex);
    return write_padded(ctx, string_view(buf.data(), buf.size()));
  }

 protected:
  /// Applies the parsed fill/align/width to an already-formatted message.
  /// @param ctx The format context to write the output to.
  /// @param message The already-formatted message to pad and write.
  /// @return An iterator past the end of the output.
  template <typename Context>
  auto write_padded(Context& ctx, string_view message) const
      -> decltype(ctx.out()) {
    auto specs = specs_;
    detail::handle_dynamic_spec(specs.dynamic_width(), specs.width, width_ref_,
                                ctx);
    return detail::write(ctx.out(), message, specs);
  }

 private:
  template <typename OutputIt>
  auto write(OutputIt out, const std::exception& ex) const -> OutputIt {
#if FMT_USE_RTTI
    if (with_typename_) {
      out = detail::write_demangled_name(out, typeid(ex));
      *out++ = ':';
      *out++ = ' ';
    }
#endif  // FMT_USE_RTTI
    out = detail::write_bytes<char>(out, string_view(ex.what()));
#if FMT_USE_RTTI
    // If the exception carries a nested exception (e.g. via
    // std::throw_with_nested), format the whole chain.
    if (auto* nested = dynamic_cast<const std::nested_exception*>(&ex)) {
      if (auto ep = nested->nested_ptr()) {
        out = detail::write(out, string_view(": "));
        try {
          std::rethrow_exception(ep);
        } catch (const std::exception& nested_ex) {
          out = write(out, nested_ex);
        } catch (...) {
          out = detail::write(out, string_view("unknown exception"));
        }
      }
    }
#endif  // FMT_USE_RTTI
    return out;
  }
};

/// Formats `std::exception_ptr` by rethrowing and formatting the exception
/// it holds, or as `none` when empty.
template <> struct formatter<std::exception_ptr> : formatter<std::exception> {
  /// Rethrows `ep` and formats the caught exception's message into `ctx`,
  /// or writes `none`/`unknown exception` when appropriate.
  /// @param ep The exception pointer to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::exception_ptr& ep, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    if (!ep) return this->write_padded(ctx, string_view("none"));
    try {
      std::rethrow_exception(ep);
    } catch (const std::exception& e) {
      return formatter<std::exception>::format(e, ctx);
    } catch (...) {
      return this->write_padded(ctx, string_view("unknown exception"));
    }
  }
};

/// Formats a signed bit-precise integer (`_BitInt(N)`) the same way as
/// `long long`, by first converting it.
template <int N, typename Char>
struct formatter<detail::bitint<N>, Char> : formatter<long long, Char> {
  static_assert(N <= 64, "unsupported _BitInt");
  /// Converts `x` to `long long`.
  /// @param x The bit-precise integer to convert.
  /// @return The value of `x` as a `long long`.
  static auto format_as(detail::bitint<N> x) -> long long {
    return static_cast<long long>(x);
  }
  /// Converts `x` to `long long` and formats the resulting value into
  /// `ctx`.
  /// @param x The bit-precise integer to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename Context>
  auto format(detail::bitint<N> x, Context& ctx) const -> decltype(ctx.out()) {
    return formatter<long long, Char>::format(format_as(x), ctx);
  }
};

template <int N, typename Char>
struct formatter<detail::ubitint<N>, Char> : formatter<ullong, Char> {
  static_assert(N <= 64, "unsupported _BitInt");
  static auto format_as(detail::ubitint<N> x) -> ullong {
    return static_cast<ullong>(x);
  }
  /// Converts `x` to `ullong` and formats the resulting value into `ctx`.
  /// @param x The unsigned bit-precise integer to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename Context>
  auto format(detail::ubitint<N> x, Context& ctx) const -> decltype(ctx.out()) {
    return formatter<ullong, Char>::format(format_as(x), ctx);
  }
};

// We can't use std::vector<bool, Allocator>::reference and
// std::bitset<N>::reference because the compiler can't deduce Allocator and N
// in partial specialization.
/// Formats a bit-reference proxy (e.g. `std::vector<bool>::reference` or
/// `std::bitset<N>::reference`) the same way as the `bool` it refers to.
template <typename BitRef, typename Char>
struct formatter<BitRef, Char,
                 enable_if_t<detail::is_bit_reference_like<BitRef>::value>>
    : formatter<bool, Char> {
  /// Formats `v`, converted to `bool`, into `ctx`.
  /// @param v The bit-reference proxy to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  FMT_CONSTEXPR auto format(const BitRef& v, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    return formatter<bool, Char>::format(v, ctx);
  }
};

#ifdef __cpp_lib_byte
/// Formats `std::byte` the same way as the `unsigned char` it holds.
template <typename Char>
struct formatter<std::byte, Char> : formatter<unsigned, Char> {
  /// Converts `b` to its underlying `unsigned char` value.
  /// @param b The byte to convert.
  /// @return The value of `b` as an `unsigned char`.
  FMT_CONSTEXPR static auto format_as(std::byte b) -> unsigned char {
    return static_cast<unsigned char>(b);
  }
  /// Formats `b`, converted to `unsigned char`, into `ctx`.
  /// @param b The byte to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename Context>
  FMT_CONSTEXPR auto format(std::byte b, Context& ctx) const
      -> decltype(ctx.out()) {
    return formatter<unsigned, Char>::format(format_as(b), ctx);
  }
};
#endif

/// Formats `std::atomic<T>` the same way as the `T` value it holds, loading
/// it before formatting.
template <typename T, typename Char>
struct formatter<std::atomic<T>, Char,
                 enable_if_t<is_formattable<T, Char>::value>>
    : formatter<T, Char> {
  /// Loads `v` and formats the resulting value into `ctx`.
  /// @param v The atomic value to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::atomic<T>& v, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    return formatter<T, Char>::format(v.load(), ctx);
  }
};

#ifdef __cpp_lib_atomic_flag_test
/// Formats `std::atomic_flag` the same way as the `bool` returned by `test`.
template <typename Char>
struct formatter<std::atomic_flag, Char> : formatter<bool, Char> {
  /// Tests `v` and formats the resulting value into `ctx`.
  /// @param v The atomic flag to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::atomic_flag& v, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    return formatter<bool, Char>::format(v.test(), ctx);
  }
};
#endif  // __cpp_lib_atomic_flag_test

template <typename T> struct is_tuple_like;

/// `std::complex<T>` is formatted as a complex number, not as a tuple-like
/// pair of its real and imaginary parts.
template <typename T>
struct is_tuple_like<std::complex<T>> : std::false_type {};

/// Formats `std::complex<T>` as `real+imagi` (or `real-imagi`), applying the
/// parsed specs to both the real and imaginary parts.
template <typename T, typename Char> struct formatter<std::complex<T>, Char> {
 private:
  detail::dynamic_format_specs<Char> specs_;

  template <typename FormatContext, typename OutputIt>
  FMT_CONSTEXPR auto do_format(const std::complex<T>& c,
                               detail::dynamic_format_specs<Char>& specs,
                               FormatContext& ctx, OutputIt out) const
      -> OutputIt {
    if (c.real() != 0) {
      *out++ = Char('(');
      out = detail::write<Char>(out, c.real(), specs, ctx.locale());
      specs.set_sign(sign::plus);
      out = detail::write<Char>(out, c.imag(), specs, ctx.locale());
      if (!detail::isfinite(c.imag())) *out++ = Char(' ');
      *out++ = Char('i');
      *out++ = Char(')');
      return out;
    }
    out = detail::write<Char>(out, c.imag(), specs, ctx.locale());
    if (!detail::isfinite(c.imag())) *out++ = Char(' ');
    *out++ = Char('i');
    return out;
  }

 public:
  /// Parses the format specifier for the complex number's real and
  /// imaginary parts.
  /// @param ctx The parse context, positioned after the argument id.
  /// @return An iterator past the end of the parsed specifier.
  FMT_CONSTEXPR auto parse(parse_context<Char>& ctx) -> const Char* {
    if (ctx.begin() == ctx.end() || *ctx.begin() == '}') return ctx.begin();
    return parse_format_specs(ctx.begin(), ctx.end(), specs_, ctx,
                              detail::type_constant<T, Char>::value);
  }

  /// Formats `c` as `real+imagi` (or `real-imagi`) into `ctx`.
  /// @param c The complex number to format.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(const std::complex<T>& c, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    auto specs = specs_;
    if (specs.dynamic()) {
      detail::handle_dynamic_spec(specs.dynamic_width(), specs.width,
                                  specs.width_ref, ctx);
      detail::handle_dynamic_spec(specs.dynamic_precision(), specs.precision,
                                  specs.precision_ref, ctx);
    }

    if (specs.width == 0) return do_format(c, specs, ctx, ctx.out());
    auto buf = basic_memory_buffer<Char>();

    auto outer_specs = format_specs();
    outer_specs.width = specs.width;
    outer_specs.copy_fill_from(specs);
    outer_specs.set_align(specs.align());

    specs.width = 0;
    specs.set_fill({});
    specs.set_align(align::none);

    do_format(c, specs, ctx, basic_appender<Char>(buf));
    return detail::write<Char>(ctx.out(),
                               basic_string_view<Char>(buf.data(), buf.size()),
                               outer_specs);
  }
};

/// Formats `std::reference_wrapper<T>` the same way as the referenced `T`.
template <typename T, typename Char>
struct formatter<std::reference_wrapper<T>, Char,
                 // Guard against format_as because reference_wrapper is
                 // implicitly convertible to T&.
                 enable_if_t<is_formattable<remove_cvref_t<T>, Char>::value &&
                             !detail::has_format_as<T>::value &&
                             !detail::has_format_as_member<T>::value>>
    : formatter<remove_cvref_t<T>, Char> {
  /// Formats the object referenced by `ref` into `ctx`.
  /// @param ref The reference wrapper whose referent is formatted.
  /// @param ctx The format context to write the output to.
  /// @return An iterator past the end of the output.
  template <typename FormatContext>
  auto format(std::reference_wrapper<T> ref, FormatContext& ctx) const
      -> decltype(ctx.out()) {
    return formatter<remove_cvref_t<T>, Char>::format(ref.get(), ctx);
  }
};

FMT_END_NAMESPACE

#endif  // FMT_STD_H_
