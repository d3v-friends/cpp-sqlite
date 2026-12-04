#pragma once
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "types.hpp"

namespace csql {

    namespace detail {

        template <typename T> struct is_optional : std::false_type {};
        template <typename T> struct is_optional<std::optional<T>> : std::true_type {};

        template <typename T>
        concept json_scalar =
            std::same_as<T, sqlite_text> || std::same_as<T, sqlite_int64> ||
            std::same_as<T, sqlite_double> || std::same_as<T, sqlite_blob> ||
            std::same_as<T, sqlite_null>;

        // 스칼라 5종 + 그 optional (optional<nullptr_t>는 의미가 없어서 막음)
        template <typename T>
        concept json_element =
            json_scalar<T> ||
            (is_optional<T>::value && json_scalar<typename T::value_type> &&
             !std::same_as<typename T::value_type, sqlite_null>);

        // 문자열을 JSON 문자열 규칙으로 이스케이프한다. UTF-8 바이트는 그대로 둔다.
        inline void append_json_string(std::string& out, const std::string& s) {
            out += '"';
            for (const unsigned char c : s) {
                switch (c) {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\b':
                    out += "\\b";
                    break;
                case '\f':
                    out += "\\f";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    if (c < 0x20) {
                        out += std::format("\\u{:04x}", c); // 나머지 제어 문자
                    } else {
                        out += static_cast<char>(c);
                    }
                }
            }
            out += '"';
        }

        template <json_element T> void append_json_value(std::string& out, const T& v) {
            if constexpr (is_optional<T>::value) {
                if (v) {
                    append_json_value(out, *v);
                } else {
                    out += "null";
                }
            } else if constexpr (std::same_as<T, sqlite_null>) {
                out += "null";
            } else if constexpr (std::same_as<T, sqlite_int64>) {
                out += std::format("{}", v);
            } else if constexpr (std::same_as<T, sqlite_double>) {
                if (std::isfinite(v)) {
                    out += std::format("{}", v); // 최단 왕복 표현이라 정밀도 손실 없음
                } else {
                    out += "null"; // JSON에는 NaN/Infinity가 없음
                }
            } else if constexpr (std::same_as<T, sqlite_text>) {
                append_json_string(out, v);
            } else if constexpr (std::same_as<T, sqlite_blob>) {
                // JSON에는 BLOB이 없어서 16진수 문자열로 넣는다. SQL에서 unhex(value)로
                // 되돌린다.
                out += '"';
                for (const std::uint8_t b : v) {
                    out += std::format("{:02X}", b);
                }
                out += '"';
            }
        }

    } // namespace detail

    // {1,2,3} -> "[1,2,3]",  {"a", nullopt} -> "[\"a\",null]"
    template <detail::json_element T>
    std::string to_json_array(const std::vector<T>& values) {
        std::string out = "[";
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (i != 0) {
                out += ',';
            }
            detail::append_json_value(out, values[i]);
        }
        out += ']';
        return out;
    }

} // namespace csql
