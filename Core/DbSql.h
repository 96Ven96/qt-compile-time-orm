#pragma once

// std
#include <string_view>

// Qt
#include <QtGlobal>
#include <QString>

// ============================================================ //
//               SQL KEYWORD & ENUM CONVERSION SYSTEM           //
// ============================================================ //

/*!
 * \brief Static class centralising every SQL keyword and its enum representation.
 *
 * Design goals:
 *  - Single source of truth for SQL keywords: every string literal lives here.
 *  - Type-safe round-trip conversion between strongly-typed domain enums
 *    (Operation, JoinType, …) and the central KeyWord enum via
 *    template<> convert<From, To>(val).
 *  - Zero-cost toString<T>(): dispatched at compile time through if-constexpr,
 *    returns std::string_view so no heap allocation occurs.
 *
 * Usage:
 * \code
 *   // Enum → SQL string
 *   std::string_view kw = DbSql::toString(DbSql::KeyWord::Select); // "SELECT"
 *   QString          qs = DbSql::toQString(DbSql::JoinType::Inner); // "INNER JOIN"
 *
 *   // Cross-enum conversion (used internally by the ORM)
 *   DbSql::KeyWord kw = DbSql::convert<DbSql::Operation, DbSql::KeyWord>(DbSql::Operation::Select);
 * \endcode
 */
class DbSql {

public:

    static constexpr const std::string_view g_GenericPlaceHolder{"?"};
    static constexpr double NaN_D = std::numeric_limits<double>::quiet_NaN();

    DbSql() = delete;

    // ── Domain enums ──────────────────────────────────────────

    enum class Qualifier : quint16 {
        None          = 0,
        Null          = 1U,
        NotNull       = (1U << 1U),
        Unique        = (1U << 2U),
        AutoIncrement = (1U << 3U)
    };
    static constexpr int g_QualifierCardinality = 4;
    Q_DECLARE_FLAGS(Qualifiers, Qualifier)

    enum class Operation {
        CreateTable = 0,
        Delete,
        InsertInto,
        Select,
        Set,
        Update
    };

    enum class Option {
        Distinct,
        From,
        Where,
        GroupBy,
        Having,
        OrderBy,
        Limit,
        Offset
    };

    enum class EntryType : quint8 {
        Constraint = 0,
        PrimaryKey,
    };
    static constexpr int g_EntryTypeCardinality = 2;

    enum class NoValueOption {
        Null = 0,
        Default
    };

    enum class OnAction {
        Cascade,
        SetNull,
        SetDefault,
        Restrict,
        NoAction
    };

    enum class LogicalOperation {
        And,
        Or,
        Not
    };

    enum class CompareOperation {
        Equal,
        NotEqual,
        Greater,
        GreaterEquivalent,
        Lesser,
        LesserEquivalent,
        Like
    };

    enum class JoinType {
        Inner,
        Left,
        Cross
    };

    // ── Central keyword enum ──────────────────────────────────
    // Every SQL keyword has exactly one entry here. Domain enums
    // (Operation, JoinType, …) map 1-to-1 to a subset of KeyWord,
    // enforced by the convert<> specialisations below.
    enum class KeyWord {
        And, As, AutoIncrement,
        Cascade, Case, CaseWhen, Coalesce, Check, Constraint, Count, CreateTable,
        Default, Delete, Distinct,
        Else, Equal, End, EntireRow,
        ForeignKey, From,
        Greater, GreaterEquivalent, GroupBy,
        Having,
        IfNotExists, In, InsertInto, Is, IsNot,
        JoinCross, JoinInner, JoinLeft,
        Lesser, LesserEquivalent, Limit, Like,
        NaN, NoAction, None, Not, NotEqual, NotNull, Null,
        Offset, On, OnDelete, OnUpdate, Or, OrderBy,
        PrimaryKey,
        References, Restrict, Returning,
        Select, Set, SetDefault, SetNull,
        Then,
        Unique, UnionAll, Update,
        Values,
        When, Where,
    };

    // ── Type-safe bidirectional enum conversions ──────────────
    // Primary template is intentionally left undefined:
    // any unsupported (From, To) pair triggers a compile error.
    template <typename T, typename ReturnType>
    [[nodiscard]] static constexpr ReturnType convert(T) noexcept { Q_ASSERT(false); return ReturnType{}; }

    template<> [[nodiscard]] constexpr Qualifier  convert<KeyWord, Qualifier>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::None:          return Qualifier::None;
        case KeyWord::Null:          return Qualifier::Null;
        case KeyWord::NotNull:       return Qualifier::NotNull;
        case KeyWord::Unique:        return Qualifier::Unique;
        case KeyWord::AutoIncrement: return Qualifier::AutoIncrement;
        default: Q_ASSERT(false);    return Qualifier{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<Qualifier, KeyWord>(Qualifier val) noexcept {
        switch (val) {
        case Qualifier::None:          return KeyWord::None;
        case Qualifier::Null:          return KeyWord::Null;
        case Qualifier::NotNull:       return KeyWord::NotNull;
        case Qualifier::Unique:        return KeyWord::Unique;
        case Qualifier::AutoIncrement: return KeyWord::AutoIncrement;
        default: Q_ASSERT(false);      return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr Operation convert<KeyWord, Operation>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::CreateTable: return Operation::CreateTable;
        case KeyWord::Delete:      return Operation::Delete;
        case KeyWord::Set:         return Operation::Set;
        case KeyWord::Select:      return Operation::Select;
        case KeyWord::InsertInto:  return Operation::InsertInto;
        case KeyWord::Update:      return Operation::Update;
        default: Q_ASSERT(false);  return Operation{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<Operation, KeyWord>(Operation val) noexcept {
        switch (val) {
        case Operation::CreateTable: return KeyWord::CreateTable;
        case Operation::Delete:      return KeyWord::Delete;
        case Operation::Set:         return KeyWord::Set;
        case Operation::Select:      return KeyWord::Select;
        case Operation::InsertInto:  return KeyWord::InsertInto;
        case Operation::Update:      return KeyWord::Update;
        default: Q_ASSERT(false);    return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<Option, KeyWord>(Option val) noexcept {
        switch (val) {
        case Option::Distinct: return KeyWord::Distinct;
        case Option::From:     return KeyWord::From;
        case Option::Where:    return KeyWord::Where;
        case Option::GroupBy:  return KeyWord::GroupBy;
        case Option::Having:   return KeyWord::Having;
        case Option::OrderBy:  return KeyWord::OrderBy;
        case Option::Limit:    return KeyWord::Limit;
        case Option::Offset:   return KeyWord::Offset;
        default: Q_ASSERT(false); return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr Option convert<KeyWord, Option>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::Distinct: return Option::Distinct;
        case KeyWord::From:     return Option::From;
        case KeyWord::Where:    return Option::Where;
        case KeyWord::GroupBy:  return Option::GroupBy;
        case KeyWord::Having:   return Option::Having;
        case KeyWord::OrderBy:  return Option::OrderBy;
        case KeyWord::Limit:    return Option::Limit;
        case KeyWord::Offset:   return Option::Offset;
        default: Q_ASSERT(false); return Option{};
        }
    }
    template<> [[nodiscard]] constexpr EntryType convert<KeyWord, EntryType>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::Constraint: return EntryType::Constraint;
        case KeyWord::PrimaryKey: return EntryType::PrimaryKey;
        default: Q_ASSERT(false); return EntryType{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<EntryType, KeyWord>(EntryType val) noexcept {
        switch (val) {
        case EntryType::Constraint: return KeyWord::Constraint;
        case EntryType::PrimaryKey: return KeyWord::PrimaryKey;
        default: Q_ASSERT(false);   return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<NoValueOption, KeyWord>(NoValueOption val) noexcept {
        switch (val) {
        case NoValueOption::Null:    return KeyWord::Null;
        case NoValueOption::Default: return KeyWord::Default;
        default: Q_ASSERT(false);    return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr NoValueOption convert<KeyWord, NoValueOption>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::Null:    return NoValueOption::Null;
        case KeyWord::Default: return NoValueOption::Default;
        default: Q_ASSERT(false); return NoValueOption{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<OnAction, KeyWord>(OnAction val) noexcept {
        switch (val) {
        case OnAction::Cascade:    return KeyWord::Cascade;
        case OnAction::SetNull:    return KeyWord::SetNull;
        case OnAction::SetDefault: return KeyWord::SetDefault;
        case OnAction::Restrict:   return KeyWord::Restrict;
        case OnAction::NoAction:   return KeyWord::NoAction;
        default: Q_ASSERT(false);  return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<LogicalOperation, KeyWord>(LogicalOperation val) noexcept {
        switch (val) {
        case LogicalOperation::And: return KeyWord::And;
        case LogicalOperation::Or:  return KeyWord::Or;
        case LogicalOperation::Not: return KeyWord::Not;
        default: Q_ASSERT(false);   return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr LogicalOperation convert<KeyWord, LogicalOperation>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::And: return LogicalOperation::And;
        case KeyWord::Or:  return LogicalOperation::Or;
        case KeyWord::Not: return LogicalOperation::Not;
        default: Q_ASSERT(false); return LogicalOperation{};
        }
    }
    template<> [[nodiscard]] constexpr CompareOperation convert<KeyWord, CompareOperation>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::Equal:            return CompareOperation::Equal;
        case KeyWord::NotEqual:         return CompareOperation::NotEqual;
        case KeyWord::Greater:          return CompareOperation::Greater;
        case KeyWord::GreaterEquivalent:return CompareOperation::GreaterEquivalent;
        case KeyWord::Lesser:           return CompareOperation::Lesser;
        case KeyWord::LesserEquivalent: return CompareOperation::LesserEquivalent;
        case KeyWord::Like:             return CompareOperation::Like;
        default: Q_ASSERT(false);       return CompareOperation{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<CompareOperation, KeyWord>(CompareOperation val) noexcept {
        switch (val) {
        case CompareOperation::Equal:             return KeyWord::Equal;
        case CompareOperation::NotEqual:          return KeyWord::NotEqual;
        case CompareOperation::Greater:           return KeyWord::Greater;
        case CompareOperation::GreaterEquivalent: return KeyWord::GreaterEquivalent;
        case CompareOperation::Lesser:            return KeyWord::Lesser;
        case CompareOperation::LesserEquivalent:  return KeyWord::LesserEquivalent;
        case CompareOperation::Like:              return KeyWord::Like;
        default: Q_ASSERT(false);                 return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr KeyWord convert<JoinType, KeyWord>(JoinType val) noexcept {
        switch (val) {
        case JoinType::Inner: return KeyWord::JoinInner;
        case JoinType::Left:  return KeyWord::JoinLeft;
        case JoinType::Cross: return KeyWord::JoinCross;
        default: Q_ASSERT(false); return KeyWord{};
        }
    }
    template<> [[nodiscard]] constexpr JoinType convert<KeyWord, JoinType>(KeyWord val) noexcept {
        switch (val) {
        case KeyWord::JoinInner: return JoinType::Inner;
        case KeyWord::JoinLeft:  return JoinType::Left;
        case KeyWord::JoinCross: return JoinType::Cross;
        default: Q_ASSERT(false); return JoinType{};
        }
    }

    // ── toString / toQString ──────────────────────────────────
    // toString<T>(val) accepts any domain enum and routes through
    // KeyWord via if-constexpr — no virtual dispatch, no lookup table.
    template <typename T>
    [[nodiscard]] static constexpr std::string_view toString(T val) noexcept {
        if constexpr (std::is_same_v<T, KeyWord>) {
            switch (val) {
            case KeyWord::And:              return "AND";
            case KeyWord::As:               return "AS";
            case KeyWord::AutoIncrement:    return "AUTOINCREMENT";
            case KeyWord::Case:             return "CASE";
            case KeyWord::CaseWhen:         return "CASE WHEN";
            case KeyWord::Check:            return "CHECK";
            case KeyWord::Coalesce:         return "COALESCE";
            case KeyWord::Constraint:       return "CONSTRAINT";
            case KeyWord::Count:            return "COUNT";
            case KeyWord::CreateTable:      return "CREATE TABLE";
            case KeyWord::Default:          return "DEFAULT";
            case KeyWord::Delete:           return "DELETE";
            case KeyWord::Distinct:         return "DISTINCT";
            case KeyWord::Else:             return "ELSE";
            case KeyWord::Equal:            return "=";
            case KeyWord::End:              return "END";
            case KeyWord::EntireRow:        return "*";
            case KeyWord::ForeignKey:       return "FOREIGN KEY";
            case KeyWord::From:             return "FROM";
            case KeyWord::Greater:          return ">";
            case KeyWord::GreaterEquivalent:return ">=";
            case KeyWord::GroupBy:          return "GROUP BY";
            case KeyWord::Having:           return "HAVING";
            case KeyWord::IfNotExists:      return "IF NOT EXISTS";
            case KeyWord::In:               return "IN";
            case KeyWord::InsertInto:       return "INSERT INTO";
            case KeyWord::Is:               return "IS";
            case KeyWord::IsNot:            return "IS NOT";
            case KeyWord::JoinCross:        return "CROSS JOIN";
            case KeyWord::JoinInner:        return "INNER JOIN";
            case KeyWord::JoinLeft:         return "LEFT JOIN";
            case KeyWord::Lesser:           return "<";
            case KeyWord::LesserEquivalent: return "<=";
            case KeyWord::Limit:            return "LIMIT";
            case KeyWord::Like:             return "LIKE";
            case KeyWord::NaN:              return "NaN";
            case KeyWord::NoAction:         return "NO ACTION";
            case KeyWord::None:             return "NONE";
            case KeyWord::Not:              return "NOT";
            case KeyWord::NotEqual:         return "<>";
            case KeyWord::NotNull:          return "NOT NULL";
            case KeyWord::Null:             return "NULL";
            case KeyWord::Offset:           return "OFFSET";
            case KeyWord::On:               return "ON";
            case KeyWord::OnDelete:         return "ON DELETE";
            case KeyWord::OnUpdate:         return "ON UPDATE";
            case KeyWord::Or:               return "OR";
            case KeyWord::OrderBy:          return "ORDER BY";
            case KeyWord::PrimaryKey:       return "PRIMARY KEY";
            case KeyWord::References:       return "REFERENCES";
            case KeyWord::Restrict:         return "RESTRICT";
            case KeyWord::Returning:        return "RETURNING";
            case KeyWord::Select:           return "SELECT";
            case KeyWord::Set:              return "SET";
            case KeyWord::SetDefault:       return "SET DEFAULT";
            case KeyWord::SetNull:          return "SET NULL";
            case KeyWord::Then:             return "THEN";
            case KeyWord::Unique:           return "UNIQUE";
            case KeyWord::UnionAll:         return "UNION ALL";
            case KeyWord::Update:           return "UPDATE";
            case KeyWord::Values:           return "VALUES";
            case KeyWord::When:             return "WHEN";
            case KeyWord::Where:            return "WHERE";
            default: Q_ASSERT(false);       return "UNKNOWN";
            }
        } else {
            // For any other enum: convert to KeyWord first, then recurse.
            return toString<KeyWord>(convert<T, KeyWord>(val));
        }
    }

    template <typename T>
    [[nodiscard]] static QString toQString(T val) noexcept
    { return QLatin1String{toString<T>(val)}; }
};

Q_DECLARE_OPERATORS_FOR_FLAGS(DbSql::Qualifiers)
