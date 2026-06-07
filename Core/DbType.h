#pragma once

// std
#include <utility>

// Qt
#include <QString>
#include <QByteArray>
#include <QDateTime>
#include <QVariant>

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>
// Core
#include "DbSql.h"

// ============================================================ //
//              SQL-MAPPED CUSTOM STRING TYPES                   //
// ============================================================ //

// Sentinel types used to tag schema entries that carry no C++ value.
class NoType       {};   // column with no associated value (e.g. pure constraint)
class ConstraintType {}; // multi-column UNIQUE / PRIMARY KEY constraint entry

// LongText — unbounded text column (SQL TEXT).
// Wraps a QString to give the type system a distinct identity:
// LongText and VarChar<N> are intentionally not implicitly convertible
// so a column declared as LongText can never accidentally receive a
// length-checked VarChar without an explicit conversion.
class LongText {
public:
    LongText() = default;
    template <typename StrT>
    explicit LongText(const StrT &val)
        : m_str{ConversionTypesNs::Qt_::toQString(val)} {}

    LongText(const LongText &)            = default;
    LongText(LongText &&) noexcept        = default;
    LongText &operator=(const LongText &) = default;
    LongText &operator=(LongText &&) noexcept = default;

    [[nodiscard]] const QString &cText() const noexcept { return m_str; }
    [[nodiscard]]       QString &text()        noexcept { return m_str; }

    [[nodiscard]] bool operator==(const QString  &val) const noexcept { return m_str == val; }
    [[nodiscard]] bool operator==(const LongText &val) const noexcept { return m_str == val.m_str; }
    [[nodiscard]] bool isEmpty() const noexcept { return m_str.isEmpty(); }

private:
    QString m_str;
};

// VarChar<Length> — fixed-max-length text column (SQL VARCHAR(N)).
// The length is baked into the type, enabling compile-time checks and
// accurate SQL DDL generation (VARCHAR(255), VARCHAR(64), …).
template <int Length>
class VarChar {
    static_assert(Length > 0 && Length <= 65535, "Invalid VARCHAR length");

public:
    static constexpr int length = Length;

    VarChar() = default;
    template <typename Str>
    explicit VarChar(const Str &val)
        : m_str{ConversionTypesNs::Qt_::toQString(val)} {}

    VarChar(const VarChar &)            = default;
    VarChar(VarChar &&) noexcept        = default;
    VarChar &operator=(const VarChar &) = default;
    VarChar &operator=(VarChar &&) noexcept = default;

    [[nodiscard]] const QString &cText() const noexcept { return m_str; }
    [[nodiscard]]       QString &text()        noexcept { return m_str; }

    void setText(const QString &val) noexcept {
        Q_ASSERT_X(val.size() <= length, Q_FUNC_INFO, "String exceeds declared VARCHAR length");
        m_str = val;
    }

    [[nodiscard]] bool operator==(const QString      &val) const noexcept { return m_str == val; }
    [[nodiscard]] bool operator==(const VarChar<Length> &val) const noexcept { return m_str == val.m_str; }
    [[nodiscard]] bool isEmpty() const noexcept { return m_str.isEmpty(); }

private:
    QString m_str;
};

// ============================================================ //
//                  DB KEY-GET-VALUE STRUCT                      //
// ============================================================ //

// DbKeyGetValStruct<Str, GetValFn>
//   Associates a column name with a pointer-to-member (or any callable)
//   that retrieves the column's value from an entity object.
//   Used by CommonTableFunctions::dbKeyGetValTuple() to build
//   (name, accessor) pairs at compile time from the entity's Parameter enum.
template <typename Str, typename GetValFn>
struct DbKeyGetValStruct {
    explicit DbKeyGetValStruct(const Str &nameToUse, const GetValFn &getValFnToUse)
        : name{nameToUse}, getValFn{getValFnToUse} {}
    Str      name;
    GetValFn getValFn;
};

// ============================================================ //
//           C++ ↔ SQL TYPE MAPPING: DbType                    //
// ============================================================ //

/*!
 * \brief Maps C++ types to SQL type strings and DB-safe literal values.
 *
 * Entirely static; constructed via delete to prevent instantiation.
 *
 * Key methods:
 *  - toString<T>()    → SQL type name string  (INTEGER, REAL, VARCHAR(N), …)
 *  - toDbValue(val)   → SQL literal string    (42, 3.14, 'hello', X'deadbeef', …)
 *  - fromVariant<T>() → C++ value from QVariant (used when reading query results)
 *
 * All methods use if-constexpr dispatch: the compiler selects the
 * correct branch at instantiation time with no runtime overhead.
 */
class DbType {

public:

    static constexpr const char *g_DateFormat     = "yyyy-MM-dd";
    static constexpr const char *g_TimeFormat      = "hh:mm:ss";
    static constexpr const char *g_DateTimeFormat  = "yyyy-MM-ddThh:mm:ssz";

    template <typename T> [[nodiscard]] static QString toString() noexcept;
    template <typename T> [[nodiscard]] static constexpr QString toDbValue(T &&val) noexcept;
    template <typename T> [[nodiscard]] static T fromVariant(const QVariant &val) noexcept;

    [[nodiscard]] static QString adjustStringForDbWrite(const QString &str) noexcept {
        QString escaped = str;
        escaped.replace("'", "''");
        return QLatin1String("'%1'").arg(escaped);
    }

    DbType() = delete;

private:

    template <typename T>
    [[nodiscard]] static T fromVariantPrivate(const QVariant &val) noexcept {
        Q_ASSERT_X(val.canConvert<T>(), Q_FUNC_INFO, "Invalid QVariant conversion");
        return val.value<T>();
    }
};

// ── Type trait utilities ──────────────────────────────────────

namespace DbTypeUtility {

    // SqlTypeTraits<T>: opt-in specialisation for types that have a custom
    // SQL type name (e.g. VarChar<N> → "VARCHAR(N)").
    template <typename T> struct SqlTypeTraits;

    template <int Length>
    struct SqlTypeTraits<VarChar<Length>> {
        [[nodiscard]] static QString toSqlType() noexcept {
            return QStringLiteral("VARCHAR(%1)").arg(Length);
        }
        [[nodiscard]] static QString toDbValue(const VarChar<Length> &val) noexcept {
            return DbType::adjustStringForDbWrite(val.cText());
        }
    };

    template <typename, typename = std::void_t<>>
    struct has_toSqlType : std::false_type {};
    template <typename T>
    struct has_toSqlType<T, std::void_t<decltype(SqlTypeTraits<T>::toSqlType())>> : std::true_type {};
    template <typename T>
    inline constexpr bool has_toSqlType_v = has_toSqlType<T>::value;

    template <typename T> struct is_var_char : std::false_type {};
    template <int N>
    struct is_var_char<VarChar<N>> : std::true_type { static constexpr int length = N; };
    template <typename T>
    inline constexpr bool is_var_char_v = is_var_char<T>::value;

    // is_db_string_type<T> — true for VarChar<N> and LongText.
    // Allows generic code to branch on "is this a DB string wrapper?"
    // rather than checking each concrete type.
    template <typename T> struct is_db_string_type {
        using CleanT = std::remove_cvref_t<T>;
        static constexpr bool value = (is_var_char_v<CleanT> || std::is_same_v<CleanT, LongText>);
    };
    template <typename T>
    inline constexpr bool is_db_string_type_v = is_db_string_type<T>::value;

    template <typename T> struct is_dbKeyGetValStruct : std::false_type {};
    template <typename Str, typename GetValFn>
    struct is_dbKeyGetValStruct<DbKeyGetValStruct<Str, GetValFn>> : std::true_type {};
    template <typename T>
    inline constexpr bool is_dbKeyGetValStruct_v = is_dbKeyGetValStruct<std::decay_t<T>>::value;

    namespace Factory {
        template <typename RefTable, auto Par>
        [[nodiscard]] static constexpr auto keyGetValStruct() noexcept {
            return DbKeyGetValStruct{
                RefTable::template parameterToStr<Par>(),
                RefTable::template parameter<Par>()
            };
        }
    }

} // namespace DbTypeUtility

// ── DbType method implementations ────────────────────────────

template <typename T>
inline QString DbType::toString() noexcept
{
    if constexpr (std::is_enum_v<T>) {
        return toString<std::underlying_type_t<T>>();
    } else if constexpr (std::is_same_v<T, bool>) {
        // MUST come before is_integral / is_arithmetic: bool satisfies both,
        // so without this earlier branch bool would map to INTEGER (dead code below).
        return QStringLiteral("BOOLEAN");
    } else if constexpr (std::is_same_v<T, quint64> || std::is_same_v<T, qint64>) {
        return QStringLiteral("BIGINT");
    } else if constexpr (std::is_same_v<T, quint16> || std::is_same_v<T, qint16>) {
        return QStringLiteral("SMALLINT");
    } else if constexpr (std::is_integral_v<T>) {
        return QStringLiteral("INTEGER");
    } else if constexpr (std::is_same_v<T, QDateTime>) {
        return QStringLiteral("DATETIME");
    } else if constexpr (std::is_same_v<T, QDate>) {
        return QStringLiteral("DATE");
    } else if constexpr (std::is_same_v<T, QTime>) {
        return QStringLiteral("TIME");
    } else if constexpr (std::is_same_v<T, QString>) {
        return QStringLiteral("VARCHAR(255)");
    } else if constexpr (std::is_same_v<T, LongText>) {
        return QStringLiteral("TEXT");
    } else if constexpr (std::is_arithmetic_v<T>) {
        return QStringLiteral("REAL");
    } else if constexpr (std::is_same_v<T, QByteArray>) {
        return QStringLiteral("BLOB");
    } else if constexpr (std::is_same_v<T, NoType> || std::is_same_v<T, ConstraintType>) {
        return {};
    } else if constexpr (DbTypeUtility::has_toSqlType_v<T>) {
        return DbTypeUtility::SqlTypeTraits<T>::toSqlType();
    } else {
        static_assert(sizeof(T) == 0, "Unsupported type for SQL mapping");
    }
}

template <typename T>
inline constexpr QString DbType::toDbValue(T &&val) noexcept
{
    using BaseT = std::decay_t<T>;
    if constexpr (std::is_enum_v<BaseT>) {
        return toDbValue(static_cast<std::underlying_type_t<BaseT>>(std::forward<T>(val)));
    } else if constexpr (std::is_same_v<BaseT, bool>) {
        // MUST precede is_integral: bool is integral, so without this earlier branch
        // bool would hit QString::number below and the dedicated branch is dead code.
        return toDbValue<int>(val ? 1 : 0);
    } else if constexpr (std::is_integral_v<BaseT>) {
        return QString::number(std::forward<T>(val));
    } else if constexpr (std::is_same_v<BaseT, QDateTime>) {
        return toDbValue(val.toString(g_DateTimeFormat));
    } else if constexpr (std::is_same_v<BaseT, QDate>) {
        return toDbValue(val.toString(g_DateFormat));
    } else if constexpr (std::is_same_v<BaseT, QTime>) {
        return toDbValue(val.toString(g_TimeFormat));
    } else if constexpr (std::is_same_v<BaseT, QString>) {
        return adjustStringForDbWrite(std::forward<T>(val));
    } else if constexpr (std::is_same_v<BaseT, LongText>) {
        return toDbValue(val.cText());
    } else if constexpr (std::is_floating_point_v<BaseT>) {   // double, float, …
        if (qIsNaN(val)) { return DbSql::toQString(DbSql::KeyWord::NaN); }
        // 'g' drops trailing zeros by itself (3.5 -> "3.5", 10.0 -> "10") and always
        // uses '.' as the separator, so no manual trimming is needed. Precision is
        // set explicitly: the default (6) loses precision; 15 significant digits is
        // double's safe round-trip precision without surfacing binary-representation
        // noise (e.g. 0.1 stays "0.1" rather than "0.0999999999999999...").
        return QString::number(val, 'g', 15);
    } else if constexpr (std::is_same_v<BaseT, QByteArray>) {
        return "X'" + val.toHex() + "'";
    } else if constexpr (DbTypeUtility::has_toSqlType_v<BaseT>) {
        return DbTypeUtility::SqlTypeTraits<BaseT>::toDbValue(std::forward<T>(val));
    } else if constexpr (std::is_same_v<BaseT, std::nullptr_t>) {
        return "NULL";
    } else {
        static_assert(sizeof(T) == 0, "Unsupported type for DB value serialisation");
        return {};
    }
}

template <typename T>
inline T DbType::fromVariant(const QVariant &val) noexcept
{
    if constexpr (std::is_enum_v<T>) {
        return static_cast<T>(fromVariantPrivate<int>(val));
    } else if constexpr (std::is_same_v<T, NoType> || std::is_same_v<T, ConstraintType>) {
        return {};
    } else if constexpr (std::is_same_v<T, LongText> || DbTypeUtility::has_toSqlType_v<T>) {
        return T{fromVariantPrivate<QString>(val)};
    } else {
        return fromVariantPrivate<T>(val);
    }
}
