// csql/util.hpp 테스트
// - is_optional / json_scalar / json_element : static_assert 로 컴파일 시기에 확인
// - append_json_string / append_json_value   : detail 함수를 직접 불러서 출력 문자열 확인
// - to_json_array                            : 출력 문자열 확인 + ":memory:" sqlite 에 넣어서
//                                              json_valid / json_each / unhex 로 실제로 읽히는지 확인
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <sqlite3.h>

#include "csql/types.hpp"
#include "csql/util.hpp"

namespace {
    using csql::sqlite_blob;
    using csql::sqlite_blob_optional;
    using csql::sqlite_double;
    using csql::sqlite_double_optional;
    using csql::sqlite_int64;
    using csql::sqlite_int64_optional;
    using csql::sqlite_null;
    using csql::sqlite_text;
    using csql::sqlite_text_optional;

    // ---------------------------------------------------------------- is_optional (컴파일 시기)
    static_assert(csql::detail::is_optional<std::optional<int>>::value);
    static_assert(csql::detail::is_optional<sqlite_text_optional>::value);
    static_assert(!csql::detail::is_optional<int>::value);
    static_assert(!csql::detail::is_optional<sqlite_text>::value);
    static_assert(!csql::detail::is_optional<const std::optional<int>>::value); // cv 는 안 벗긴다

    // ---------------------------------------------------------------- json_scalar (컴파일 시기)
    static_assert(csql::detail::json_scalar<sqlite_text>);
    static_assert(csql::detail::json_scalar<sqlite_int64>);
    static_assert(csql::detail::json_scalar<sqlite_double>);
    static_assert(csql::detail::json_scalar<sqlite_blob>);
    static_assert(csql::detail::json_scalar<sqlite_null>);
    static_assert(!csql::detail::json_scalar<int>);
    static_assert(!csql::detail::json_scalar<float>);
    static_assert(!csql::detail::json_scalar<bool>);
    static_assert(!csql::detail::json_scalar<const char*>);
    static_assert(!csql::detail::json_scalar<sqlite_int64_optional>);

    // ---------------------------------------------------------------- json_element (컴파일 시기)
    static_assert(csql::detail::json_element<sqlite_text>);
    static_assert(csql::detail::json_element<sqlite_null>);
    static_assert(csql::detail::json_element<sqlite_text_optional>);
    static_assert(csql::detail::json_element<sqlite_int64_optional>);
    static_assert(csql::detail::json_element<sqlite_double_optional>);
    static_assert(csql::detail::json_element<sqlite_blob_optional>);
    static_assert(!csql::detail::json_element<std::optional<sqlite_null>>); // 일부러 막음
    static_assert(!csql::detail::json_element<std::optional<int>>);
    static_assert(!csql::detail::json_element<std::optional<sqlite_int64_optional>>);
    static_assert(!csql::detail::json_element<int>);

    // ---------------------------------------------------------------- to_json_array 호출 제약
    template <class T>
    concept to_json_callable = requires(const std::vector<T>& v) { csql::to_json_array(v); };

    static_assert(to_json_callable<sqlite_int64>);
    static_assert(to_json_callable<sqlite_text_optional>);
    static_assert(to_json_callable<sqlite_null>);
    static_assert(!to_json_callable<int>);
    static_assert(!to_json_callable<std::int32_t>);
    static_assert(!to_json_callable<float>);
    static_assert(!to_json_callable<bool>);
    static_assert(!to_json_callable<std::optional<sqlite_null>>);
    static_assert(std::is_same_v<decltype(csql::to_json_array(std::declval<const std::vector<sqlite_int64>&>())),
                                 std::string>);

    // ---------------------------------------------------------------- 헬퍼
    std::string json_string(const std::string& s) {
        std::string out;
        csql::detail::append_json_string(out, s);
        return out;
    }

    template <class T> std::string json_value(const T& v) {
        std::string out;
        csql::detail::append_json_value(out, v);
        return out;
    }

    // ---------------------------------------------------------------- append_json_string
    TEST(AppendJsonStringTest, PlainText) {
        EXPECT_EQ(json_string("abc"), R"("abc")");
    }

    TEST(AppendJsonStringTest, EmptyText) {
        EXPECT_EQ(json_string(""), R"("")");
    }

    TEST(AppendJsonStringTest, AppendsToExistingContent) {
        std::string out = "prefix:";
        csql::detail::append_json_string(out, "x");
        EXPECT_EQ(out, R"(prefix:"x")");
    }

    TEST(AppendJsonStringTest, EscapesQuoteAndBackslash) {
        EXPECT_EQ(json_string(R"(a"b\c)"), R"("a\"b\\c")");
    }

    TEST(AppendJsonStringTest, EscapesNamedControlChars) {
        EXPECT_EQ(json_string("\b\f\n\r\t"), R"("\b\f\n\r\t")");
    }

    TEST(AppendJsonStringTest, EscapesOtherControlCharsAsUnicode) {
        EXPECT_EQ(json_string(std::string("\x01\x1f", 2)), R"("\u0001\u001f")");
        EXPECT_EQ(json_string(std::string("a\0b", 3)), R"("a\u0000b")"); // 중간 NUL
    }

    TEST(AppendJsonStringTest, KeepsNonControlAsciiAsIs) {
        // 0x20(공백), '/', 0x7F(DEL) 은 이스케이프 대상이 아니다
        EXPECT_EQ(json_string(" /\x7f"), "\" /\x7f\"");
    }

    TEST(AppendJsonStringTest, KeepsUtf8BytesAsIs) {
        EXPECT_EQ(json_string("차오 😀"), "\"차오 😀\"");
    }

    // ---------------------------------------------------------------- append_json_value
    TEST(AppendJsonValueTest, Null) {
        EXPECT_EQ(json_value(sqlite_null{}), "null");
    }

    TEST(AppendJsonValueTest, Int64) {
        EXPECT_EQ(json_value(sqlite_int64{0}), "0");
        EXPECT_EQ(json_value(sqlite_int64{-42}), "-42");
        EXPECT_EQ(json_value(std::numeric_limits<sqlite_int64>::max()), "9223372036854775807");
        EXPECT_EQ(json_value(std::numeric_limits<sqlite_int64>::min()), "-9223372036854775808");
    }

    TEST(AppendJsonValueTest, DoubleUsesShortestRoundTrip) {
        EXPECT_EQ(json_value(sqlite_double{1.5}), "1.5");
        EXPECT_EQ(json_value(sqlite_double{0.1}), "0.1");
        EXPECT_EQ(json_value(sqlite_double{1.0}), "1"); // 소수점이 붙지 않는다
        EXPECT_EQ(json_value(sqlite_double{-0.0}), "-0");
        EXPECT_EQ(json_value(sqlite_double{1e300}), "1e+300");
    }

    TEST(AppendJsonValueTest, DoubleRoundTripsExactly) {
        const sqlite_double values[] = {
            0.1 + 0.2,
            std::numeric_limits<double>::max(),
            std::numeric_limits<double>::min(),
            std::numeric_limits<double>::denorm_min(),
            -123456.789e-30,
        };
        for (const auto v : values) {
            // std::stod 는 denormal 에서 ERANGE 로 out_of_range 를 던져서 strtod 로 직접 읽는다
            const auto s = json_value(v);
            EXPECT_EQ(std::strtod(s.c_str(), nullptr), v) << s;
        }
    }

    TEST(AppendJsonValueTest, NonFiniteDoubleBecomesNull) {
        EXPECT_EQ(json_value(std::numeric_limits<double>::quiet_NaN()), "null");
        EXPECT_EQ(json_value(std::numeric_limits<double>::infinity()), "null");
        EXPECT_EQ(json_value(-std::numeric_limits<double>::infinity()), "null");
    }

    TEST(AppendJsonValueTest, TextIsEscaped) {
        EXPECT_EQ(json_value(sqlite_text{"a\"b"}), R"("a\"b")");
    }

    TEST(AppendJsonValueTest, BlobBecomesUpperHexString) {
        EXPECT_EQ(json_value(sqlite_blob{0x00, 0x0a, 0xab, 0xff}), R"("000AABFF")");
        EXPECT_EQ(json_value(sqlite_blob{}), R"("")"); // 빈 blob 은 빈 문자열 (null 아님)
    }

    TEST(AppendJsonValueTest, OptionalWithValueUsesInnerType) {
        EXPECT_EQ(json_value(sqlite_text_optional{"x"}), R"("x")");
        EXPECT_EQ(json_value(sqlite_int64_optional{7}), "7");
        EXPECT_EQ(json_value(sqlite_double_optional{2.5}), "2.5");
        EXPECT_EQ(json_value(sqlite_blob_optional{sqlite_blob{0x01}}), R"("01")");
    }

    TEST(AppendJsonValueTest, EmptyOptionalBecomesNull) {
        EXPECT_EQ(json_value(sqlite_text_optional{}), "null");
        EXPECT_EQ(json_value(sqlite_int64_optional{}), "null");
        EXPECT_EQ(json_value(sqlite_double_optional{}), "null");
        EXPECT_EQ(json_value(sqlite_blob_optional{}), "null");
    }

    TEST(AppendJsonValueTest, OptionalNanBecomesNull) {
        EXPECT_EQ(json_value(sqlite_double_optional{std::nan("")}), "null");
    }

    TEST(AppendJsonValueTest, AppendsToExistingContent) {
        std::string out = "[1,";
        csql::detail::append_json_value(out, sqlite_int64{2});
        EXPECT_EQ(out, "[1,2");
    }

    // ---------------------------------------------------------------- to_json_array (문자열)
    TEST(ToJsonArrayTest, EmptyVector) {
        EXPECT_EQ(csql::to_json_array(std::vector<sqlite_int64>{}), "[]");
        EXPECT_EQ(csql::to_json_array(std::vector<sqlite_text_optional>{}), "[]");
    }

    TEST(ToJsonArrayTest, SingleElementHasNoComma) {
        EXPECT_EQ(csql::to_json_array(std::vector<sqlite_int64>{5}), "[5]");
    }

    TEST(ToJsonArrayTest, Int64Array) {
        EXPECT_EQ(csql::to_json_array(std::vector<sqlite_int64>{1, 2, 3}), "[1,2,3]");
    }

    TEST(ToJsonArrayTest, DoubleArray) {
        const std::vector<sqlite_double> v{1.5, -2.0, std::numeric_limits<double>::infinity()};
        EXPECT_EQ(csql::to_json_array(v), "[1.5,-2,null]");
    }

    TEST(ToJsonArrayTest, TextArray) {
        const std::vector<sqlite_text> v{"a", "b\"c", ""};
        EXPECT_EQ(csql::to_json_array(v), R"(["a","b\"c",""])");
    }

    TEST(ToJsonArrayTest, BlobArray) {
        const std::vector<sqlite_blob> v{{0xde, 0xad}, {}};
        EXPECT_EQ(csql::to_json_array(v), R"(["DEAD",""])");
    }

    TEST(ToJsonArrayTest, NullArray) {
        EXPECT_EQ(csql::to_json_array(std::vector<sqlite_null>{nullptr, nullptr}), "[null,null]");
    }

    TEST(ToJsonArrayTest, OptionalArrayMixesValuesAndNull) {
        const std::vector<sqlite_text_optional> v{"a", std::nullopt, "b"};
        EXPECT_EQ(csql::to_json_array(v), R"(["a",null,"b"])");

        const std::vector<sqlite_int64_optional> n{std::nullopt, 1};
        EXPECT_EQ(csql::to_json_array(n), "[null,1]");
    }

    TEST(ToJsonArrayTest, InputIsNotModified) {
        const std::vector<sqlite_text> v{"x", "y"};
        const auto copy = v;
        (void)csql::to_json_array(v);
        EXPECT_EQ(v, copy);
    }

    // ---------------------------------------------------------------- to_json_array (sqlite 연동)
    // 실제 용도: "SELECT ... FROM json_each(?)" 같은 쿼리에 바인딩하는 것
    class ToJsonArraySqliteTest : public ::testing::Test {
    protected:
        sqlite3* db = nullptr;

        void SetUp() override {
            ASSERT_EQ(sqlite3_open(":memory:", &db), SQLITE_OK);
        }

        void TearDown() override {
            EXPECT_EQ(sqlite3_close(db), SQLITE_OK); // stmt 를 안 닫았으면 SQLITE_BUSY
        }

        // sql 에 json 을 ?1 로 바인딩하고, 각 행의 첫 컬럼을 문자열로 모은다 (NULL 은 "<null>")
        std::vector<std::string> query_column(const char* sql, const std::string& json) {
            std::vector<std::string> out;
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
                ADD_FAILURE() << "prepare: " << sqlite3_errmsg(db);
                return out;
            }
            sqlite3_bind_text(stmt, 1, json.data(), static_cast<int>(json.size()), SQLITE_TRANSIENT);
            int rc = 0;
            while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
                if (sqlite3_column_type(stmt, 0) == SQLITE_NULL) {
                    out.emplace_back("<null>");
                } else {
                    const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                    out.emplace_back(p, static_cast<std::size_t>(sqlite3_column_bytes(stmt, 0)));
                }
            }
            if (rc != SQLITE_DONE) {
                ADD_FAILURE() << "step: " << sqlite3_errmsg(db);
            }
            sqlite3_finalize(stmt);
            return out;
        }

        bool json_valid(const std::string& json) {
            const auto r = query_column("SELECT json_valid(?1)", json);
            return r.size() == 1 && r[0] == "1";
        }
    };

    TEST_F(ToJsonArraySqliteTest, OutputIsValidJson) {
        EXPECT_TRUE(json_valid(csql::to_json_array(std::vector<sqlite_int64>{})));
        EXPECT_TRUE(json_valid(csql::to_json_array(std::vector<sqlite_double>{
            0.1, -0.0, 1e300, 5e-324, std::nan("")})));
        EXPECT_TRUE(json_valid(csql::to_json_array(std::vector<sqlite_text>{
            "\"\\\b\f\n\r\t", std::string("\x01\0\x1f", 3), "차오 😀", "/\x7f"})));
        EXPECT_TRUE(json_valid(csql::to_json_array(std::vector<sqlite_blob_optional>{
            sqlite_blob{0x00, 0xff}, std::nullopt})));
    }

    TEST_F(ToJsonArraySqliteTest, TextRoundTripsThroughJsonEach) {
        const std::vector<sqlite_text> v{"a\"b", "c\\d", "줄\n바꿈\t탭", std::string("x\x01y", 3), ""};
        const auto r = query_column("SELECT value FROM json_each(?1) ORDER BY key",
                                    csql::to_json_array(v));
        EXPECT_EQ(r, v);
    }

    TEST_F(ToJsonArraySqliteTest, Int64RoundTripsThroughJsonEach) {
        const std::vector<sqlite_int64> v{0, -1, std::numeric_limits<sqlite_int64>::max(),
                                          std::numeric_limits<sqlite_int64>::min()};
        const auto r = query_column("SELECT value FROM json_each(?1) ORDER BY key",
                                    csql::to_json_array(v));
        EXPECT_EQ(r, (std::vector<std::string>{"0", "-1", "9223372036854775807",
                                               "-9223372036854775808"}));
    }

    TEST_F(ToJsonArraySqliteTest, OptionalNullBecomesSqlNull) {
        const std::vector<sqlite_int64_optional> v{1, std::nullopt, 3};
        const auto r = query_column("SELECT value FROM json_each(?1) ORDER BY key",
                                    csql::to_json_array(v));
        EXPECT_EQ(r, (std::vector<std::string>{"1", "<null>", "3"}));
    }

    TEST_F(ToJsonArraySqliteTest, BlobRoundTripsWithUnhex) {
        const std::vector<sqlite_blob> v{{0x00, 0x01, 0xab, 0xff}, {}};
        const auto r = query_column("SELECT hex(unhex(value)) FROM json_each(?1) ORDER BY key",
                                    csql::to_json_array(v));
        EXPECT_EQ(r, (std::vector<std::string>{"0001ABFF", ""}));
    }

    TEST_F(ToJsonArraySqliteTest, UsableInWhereIn) {
        sqlite3_exec(db,
                     "CREATE TABLE t(id INTEGER PRIMARY KEY, name TEXT);"
                     "INSERT INTO t VALUES (1,'a'),(2,'b'),(3,'c'),(4,'d');",
                     nullptr, nullptr, nullptr);
        const auto r = query_column(
            "SELECT name FROM t WHERE id IN (SELECT value FROM json_each(?1)) ORDER BY id",
            csql::to_json_array(std::vector<sqlite_int64>{4, 2, 99}));
        EXPECT_EQ(r, (std::vector<std::string>{"b", "d"}));
    }
} // namespace
