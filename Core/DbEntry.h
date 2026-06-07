#pragma once

// std
#include <concepts>
#include <optional>

// Qt
#include <QtGlobal>
#include <QDateTime>
#include <QDebug>
#include <QList>
#include <QStringList>
#include <QRegularExpression>

// Core
#include "DbSql.h"
#include "DbCondition.h"
#include "DbType.h"

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

// ============================================================ //
//              SCHEMA DEFINITION: EntryScheme & InsertScheme   //
// ============================================================ //

/*!
 * \brief Types used to describe table schemas and INSERT payloads.
 *
 * This namespace provides:
 *
 *  EntryScheme<T, DefaultValue>
 *    Describes a single column in a CREATE TABLE statement.
 *    Carries the column name, C++ type (mapped to SQL type by DbType),
 *    qualifiers (NOT NULL, UNIQUE, …), an optional default value, and
 *    an optional CHECK constraint expressed as a DbCondition.
 *    asQueryString() produces the column DDL fragment ready to embed
 *    in CREATE TABLE (...).
 *
 *  PrimaryKeyScheme<T>
 *    Specialisation of EntryScheme for primary key columns.
 *    Enforces that only AutoIncrement is a valid qualifier and generates
 *    "col_name TYPE PRIMARY KEY [AUTOINCREMENT]" syntax.
 *
 *  InsertScheme<T, DefaultValue>
 *    Holds the name and value for a single column in an INSERT statement.
 *    Supports optional values: if the value is std::nullopt the scheme
 *    uses the configured NoValueOption (NULL or DEFAULT) instead.
 *    asInsertTuple() in each entity class returns a std::tuple of
 *    InsertScheme elements, one per non-PK column, which the ORM engine
 *    unfolds into VALUES(?, ?, …) at compile time.
 *
 *  Factory::insertScheme<Par>(entity)
 *    Convenience helper that creates an InsertScheme by reading the
 *    member variable for Parameter Par from entity via pointer-to-member.
 *    This removes all boilerplate from entity class implementations.
 */
namespace DbEntry {

    using Qualifier     = DbSql::Qualifier;
    using Qualifiers    = DbSql::Qualifiers;
    using NoValueOption = DbSql::NoValueOption;
    using NullAsDefaultT = std::nullptr_t;
    static constexpr NullAsDefaultT NullAsDefault = nullptr;

    struct NoDefaultT {};
    template <typename T> concept HasDefaultValue = !std::is_same_v<NoDefaultT, T>;
    template <typename T> concept IsNullAsDefault  = std::is_same_v<NullAsDefaultT, T>;

    [[nodiscard]] static Qualifiers defaultQualifiers() noexcept
    { return Qualifiers(Qualifier::None); }

    // ── Internal debug helpers ────────────────────────────────

    namespace Private {
#ifdef QT_DEBUG
        static void checkForDuplication(const QStringList &list) noexcept {
            QStringList seen, duplicates;
            for (const auto &e : list) {
                if (seen.contains(e)) { duplicates.append(e); }
                else                  { seen.append(e); }
            }
            if (!duplicates.isEmpty()) {
                qCritical() << "Duplicate column names in multi-column entry:" << duplicates.join(", ");
                Q_ASSERT_X(false, Q_FUNC_INFO, "Duplicate column name detected");
            }
        }
#endif
    } // namespace Private

    [[nodiscard]] static QString multiColumnIdNoParens(const QStringList &names) noexcept
    { return names.join(", "); }

    [[nodiscard]] static QString multiColumnId(const QStringList &names) noexcept {
#ifdef QT_DEBUG
        Private::checkForDuplication(names);
#endif
        return QLatin1String("(%1)").arg(multiColumnIdNoParens(names));
    }

    // ============================================================
    //                    EntryScheme<T, Default>
    // ============================================================

    template <typename T, auto DefaultValue_ = NoDefaultT()>
    struct EntryScheme {

        using DefaultValueT = decltype(DefaultValue_);
        static constexpr DefaultValueT DefaultValue = DefaultValue_;

        template <typename NameStr>
        explicit EntryScheme(const NameStr &name,
                             Qualifiers qualifiers = defaultQualifiers(),
                             const DbCondition &check = {})
            : m_name{ConversionTypesNs::Qt_::toQString(name)}, m_checkCondition{check}
        { setQualifiers(qualifiers); }

        // Multi-column constraint constructor (only valid for ConstraintType columns)
        template <typename U = T, typename std::enable_if<std::is_same_v<U, ConstraintType>, int>::type = 0>
        explicit EntryScheme(const QStringList &names,
                             Qualifier qualifier = Qualifier::Unique,
                             const DbCondition &check = {})
            : m_name(multiColumnId(names)), m_checkCondition{check}
        { setQualifiers(qualifier); }

        [[nodiscard]] virtual QString asQueryString() const noexcept {
            if constexpr (std::is_same_v<T, ConstraintType>) {
                Q_ASSERT_X(m_qualifiers.testFlag(Qualifier::Unique), Q_FUNC_INFO,
                           "ConstraintType requires Unique qualifier");
                return QLatin1String("%1 %2").arg(DbSql::toQString(Qualifier::Unique), name());
            } else {
                QString entry;
                if constexpr (std::is_same_v<T, NoType>) { entry = name(); }
                else { entry = QString("%1 %2").arg(name(), DbType::toString<T>()); }

                if (hasQualifiers()) { entry.append(" " + qualifierListStr().join(" ")); }

                if constexpr (HasDefaultValue<DefaultValueT>) {
                    entry.append(" " + DbSql::toQString(DbSql::KeyWord::Default) + " ");
                    if constexpr (IsNullAsDefault<DefaultValueT>) { entry.append(DbSql::toQString(DbSql::KeyWord::Null)); }
                    else { entry.append(DbType::toDbValue(DefaultValue)); }
                }

                if (hasCheckCondition()) {
                    entry.append(QLatin1String{" %1(%2)"}.arg(
                        DbSql::toQString(DbSql::KeyWord::Check),
                        m_checkCondition.conditionWithoutPlaceHolder<T>()));
                }

                return entry;
            }
        }

        [[nodiscard]] const QString    &name()           const noexcept { return m_name;           }
        [[nodiscard]] const DbCondition &checkCondition() const noexcept { return m_checkCondition; }
        [[nodiscard]] bool hasCheckCondition()            const noexcept { return !m_checkCondition.isEmpty(); }
        [[nodiscard]] Qualifiers qualifiers()             const noexcept { return m_qualifiers;     }

        [[nodiscard]] QList<Qualifier> qualifiersList() const noexcept {
            if (!hasQualifiers()) { return {}; }
            QList<Qualifier> list;
            for (quint16 i = 0; i < DbSql::g_QualifierCardinality; ++i) {
                auto q = static_cast<Qualifier>(1U << i);
                if (m_qualifiers.testFlag(q)) { list.append(q); }
            }
            return list;
        }

        [[nodiscard]] QStringList qualifierListStr() const noexcept {
            QStringList list;
            for (auto q : qualifiersList()) { list.append(DbSql::toQString(q)); }
            return list;
        }

        [[nodiscard]] bool hasQualifiers() const noexcept
        { return m_qualifiers != Qualifiers(Qualifier::None); }

        [[nodiscard]] bool isComposed() const noexcept {
            static QRegularExpression re(R"(^\([^()]*,[^()]*\)$)");
            return re.match(name()).hasMatch();
        }

        void setName(std::string_view newName) noexcept
        { m_name = QLatin1String(newName); }

        virtual void setQualifiers(Qualifiers q) noexcept {
            Q_ASSERT_X(!q.testFlag(Qualifier::AutoIncrement) || std::is_integral_v<T>,
                       Q_FUNC_INFO, "AutoIncrement requires an integral type");
            Q_ASSERT_X(!(q.testFlag(Qualifier::Null) && q.testFlag(Qualifier::NotNull)),
                       Q_FUNC_INFO, "NULL and NOT NULL are mutually exclusive");
            m_qualifiers = q;
        }

        void setCheckCondition(const DbCondition &cond) noexcept { m_checkCondition = cond; }

    protected:
        QString      m_name;
        Qualifiers   m_qualifiers = defaultQualifiers();
        DbCondition  m_checkCondition;
    };

    // ============================================================
    //                 PrimaryKeyScheme<T, Default>
    // ============================================================

    template <typename T, auto DefaultValue_ = NoDefaultT()>
    struct PrimaryKeyScheme : public EntryScheme<T, DefaultValue_> {

        template <typename NameStr>
        explicit PrimaryKeyScheme(const NameStr &name, bool autoIncrement = true)
            : EntryScheme<T, DefaultValue_>(
                  name, autoIncrement ? Qualifier::AutoIncrement : Qualifier::None) {}

        template <typename U = T, typename std::enable_if<std::is_same_v<U, ConstraintType>, int>::type = 0>
        explicit PrimaryKeyScheme(const QStringList &names)
            : EntryScheme<T>(multiColumnId(names)) {}

        [[nodiscard]] QString asQueryString() const noexcept override {
            Q_ASSERT_X(!EntryScheme<T>::hasCheckCondition(), Q_FUNC_INFO,
                       "Primary key columns must not have CHECK constraints");
            if constexpr (std::is_same_v<T, ConstraintType>) {
                return QLatin1String("%1 %2").arg(
                    DbSql::toString(DbSql::EntryType::PrimaryKey),
                    EntryScheme<T>::name());
            } else {
                QString s = QLatin1String("%1 %2 %3").arg(
                    EntryScheme<T>::name(),
                    DbType::toString<T>(),
                    DbSql::toString(DbSql::EntryType::PrimaryKey));
                if (EntryScheme<T>::hasQualifiers()) {
                    Q_ASSERT_X(EntryScheme<T>::qualifiers().testFlag(Qualifier::AutoIncrement),
                               Q_FUNC_INFO, "PrimaryKey only accepts AutoIncrement qualifier");
                    s.append(" " + DbSql::toQString(Qualifier::AutoIncrement));
                }
                return s;
            }
        }

        void setQualifiers(Qualifiers q) noexcept override {
            if (q != Qualifiers(Qualifier::None) && q != Qualifiers(Qualifier::AutoIncrement)) {
                qWarning("PrimaryKeyScheme: only AutoIncrement is a valid qualifier");
                return;
            }
            EntryScheme<T, DefaultValue_>::setQualifiers(q);
        }
    };

    // ============================================================
    //                   InsertScheme<T, Default>
    // ============================================================

    /*!
     * \brief Holds name + value for a single column in an INSERT statement.
     *
     * The value is stored as std::optional<T>: if absent, NoValueOption
     * controls whether the column receives NULL or the column DEFAULT.
     *
     * Entity classes return a std::tuple<InsertScheme<...>, ...> from
     * asInsertTuple(). The ORM unfolds the tuple at compile time to build
     * the INSERT INTO tbl (col1, col2, …) VALUES (?, ?, …) query with
     * the correct number of placeholders and bound values.
     */
    template <typename T, auto DefaultVal_ = NoDefaultT()>
    struct InsertScheme {

        static_assert(!FunctionTraitsNs::is_std_optional_v<T>,
                      "Use T directly; wrap in std::optional at the entity field level");

        using DefaultValueT = decltype(DefaultVal_);
        static constexpr DefaultValueT DefaultValue = DefaultVal_;
        [[nodiscard]] static constexpr bool hasDefaultValue() noexcept { return HasDefaultValue<DefaultValueT>; }
        [[nodiscard]] static constexpr bool isNullAsDefault() noexcept { return IsNullAsDefault<DefaultValueT>; }
        [[nodiscard]] static constexpr bool hasDefaultAndNotNull() noexcept
        { return hasDefaultValue() && !isNullAsDefault(); }

        InsertScheme() = default;

        template <typename NameStr>
        explicit InsertScheme(const NameStr &name, NoValueOption opt)
            : m_name{ConversionTypesNs::Qt_::toQString(name)}, m_noValOption{opt} {}

        template <typename NameStr>
        explicit InsertScheme(const NameStr &name, const T &val)
            : m_name{ConversionTypesNs::Qt_::toQString(name)}, m_val{val} {}

        template <typename NameStr>
        explicit InsertScheme(const NameStr &name, const std::optional<T> &val,
                              NoValueOption opt = NoValueOption::Default)
            : m_name{ConversionTypesNs::Qt_::toQString(name)}, m_val{val}, m_noValOption{opt} {}

        [[nodiscard]] const QString &name() const noexcept { return m_name; }

        [[nodiscard]] decltype(auto) value() const noexcept {
            if constexpr (DbTypeUtility::is_db_string_type_v<T>) {
                return (m_val.value().cText());
            } else if constexpr (std::is_enum_v<T>) {
                return static_cast<std::underlying_type_t<T>>(m_val.value());
            } else {
                return (m_val.value());
            }
        }

        [[nodiscard]] bool hasValue()          const noexcept { return m_val.has_value();  }
        [[nodiscard]] NoValueOption noValueOption() const noexcept { return m_noValOption;  }

        void setName(const QString &n)              noexcept { m_name = n;                  }
        void setValue(const T &v)                   noexcept { m_val  = std::optional<T>{v};}
        void setValue(const std::optional<T> &v)    noexcept { m_val  = v;                  }
        void setNoValueOption(NoValueOption opt)     noexcept { m_noValOption = opt;         }
        void resetValue()                           noexcept { m_val  = std::nullopt;        }
        void clear()                                noexcept { m_name.clear(); resetValue(); }

    private:
        QString          m_name;
        std::optional<T> m_val        = std::nullopt;
        NoValueOption    m_noValOption = NoValueOption::Default;
    };

    // ── Type traits for InsertScheme / EntryScheme ────────────

    namespace Utils {

        template <typename T> struct is_entry_scheme : std::false_type {};
        template <typename DbT, auto Dv>
        struct is_entry_scheme<EntryScheme<DbT, Dv>>    : std::true_type {};
        template <typename DbT, auto Dv>
        struct is_entry_scheme<PrimaryKeyScheme<DbT, Dv>>: std::true_type {};
        template <typename T>
        constexpr bool is_entry_scheme_v = is_entry_scheme<std::remove_cvref_t<T>>::value;

        template <typename T> struct is_insert_entry : std::false_type {};
        template <typename DbT, auto Dv>
        struct is_insert_entry<InsertScheme<DbT, Dv>> : std::true_type {};
        template <typename T>
        constexpr bool is_insert_entry_v = is_insert_entry<std::remove_cvref_t<T>>::value;

        template <typename T> struct is_tuple_of_insert_entries;
        template <typename ...Ts>
        struct is_tuple_of_insert_entries<std::tuple<Ts...>>
            : std::bool_constant<(is_insert_entry_v<Ts> && ...)> {};
        template <typename T>
        constexpr bool is_tuple_of_insert_entries_v =
            is_tuple_of_insert_entries<std::remove_cvref_t<T>>::value;

    } // namespace Utils

    // ── Factory helpers ───────────────────────────────────────

    namespace Factory {

        // insertScheme<Par>(entity)
        //   Creates an InsertScheme for Parameter Par by reading the
        //   corresponding member variable from entity via pointer-to-member.
        //   Handles optional fields: if the member is std::optional<T>
        //   the InsertScheme<T> is constructed from the optional directly.
        template <auto Par, typename RefClass>
            requires (std::is_enum_v<decltype(Par)>)
        [[nodiscard]] static auto insertScheme(const RefClass &ele) noexcept {
            constexpr auto MemberPtr = RefClass::template parameter<Par>();
            const auto    &field     = ele.*MemberPtr;
            using FieldT   = std::remove_cvref_t<decltype(field)>;
            using InnerT   = FunctionTraitsNs::optional_value_t<FieldT>;
            return DbEntry::InsertScheme<InnerT>{
                RefClass::template parameterToStr<Par>(), field};
        }

        template <typename RefClass, typename T>
        [[nodiscard]] static auto primaryKeyOpt() noexcept {
            return std::optional(
                DbEntry::PrimaryKeyScheme<T>{
                    RefClass::template parameterToStr<RefClass::g_PrimaryKey>()});
        }

    } // namespace Factory

} // namespace DbEntry
