#pragma once

// std
#include <optional>

// Qt
#include <QRegularExpression>
#include <QSet>
#include <QVariantList>

// Core
#include "DbSql.h"
#include "DbType.h"

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

// ============================================================ //
//                 FLUENT QUERY CONDITION BUILDER               //
// ============================================================ //

/*!
 * \brief Composable, type-safe SQL WHERE condition.
 *
 * DbCondition stores a SQL fragment string and its bound parameter values
 * separately, mirroring Qt's prepared-statement model (?-placeholder).
 *
 * Composition:
 *   Conditions combine with &&, ||, and ! operators, which produce new
 *   DbCondition objects with correct SQL parenthesisation automatically.
 *   This prevents operator-precedence bugs that are common when building
 *   SQL strings by hand.
 *
 * Factory functions (all [[nodiscard]] static):
 *   - basicCondition(name, op, value)          — simple comparison
 *   - basicCondition(lo, op1, name, op2, hi)   — range check (val BETWEEN lo AND hi)
 *   - basicCondition(name, QSet<T>)            — IN (...) membership
 *   - nullCondition(name, isNull)              — IS NULL / IS NOT NULL
 *   - isNaNCondition(name, isNaN)              — NaN detection for REAL columns
 *   - emptyStringCondition(name, isEmpty)      — empty string check
 *   - parameterComparisonCondition(a, op, b)   — column-to-column comparison (JOIN ON)
 *
 * Example:
 * \code
 *   using Cmp = DbSql::CompareOperation;
 *   auto cond = DbCondition::basicCondition("price", Cmp::GreaterEquivalent, 10.0)
 *            && DbCondition::basicCondition("category", Cmp::Equal, QString("books"))
 *            && !DbCondition::nullCondition("deleted_at", true);
 *   // → "price >= ? AND category = ? AND NOT (deleted_at IS NULL)"
 * \endcode
 */
class DbCondition {

public:

    using Logic   = DbSql::LogicalOperation;
    using Compare = DbSql::CompareOperation;

    // ── Factory functions ────────────────────────────────────

    template <typename Str>
    [[nodiscard]] static DbCondition isNaNCondition(Str &&parName, bool isNaN = false) noexcept;

    template <typename ...StrArgs>
    [[nodiscard]] static DbCondition allNanCondition(bool isNaN, StrArgs &&...names) noexcept;

    template <typename Str>
    [[nodiscard]] static DbCondition nullCondition(Str &&parName, bool isNull) noexcept;

    template <typename ...StrArgs>
    [[nodiscard]] static DbCondition allNullCondition(bool isNull, StrArgs &&...names) noexcept;

    template <typename Str>
    [[nodiscard]] static DbCondition emptyStringCondition(Str &&parName, bool isEmpty) noexcept;

    template <typename ...Args>
    [[nodiscard]] static DbCondition atLeastOneNullable(bool isNull, Args &&...names) noexcept;

    template <typename Str, typename T>
    [[nodiscard]] static DbCondition basicCondition(Str &&parName, Compare operation, T &&val) noexcept;

    // Range overload: leftVal op1 column op2 rightVal
    template <typename Str, typename T>
    [[nodiscard]] static DbCondition basicCondition(
        T &&leftVal, Compare leftOp, Str &&parName, Compare rightOp, T &&rightVal) noexcept;

    // Column-to-column comparison (used to build JOIN ON clauses)
    template <typename FirstPar, typename SecondPar>
    [[nodiscard]] static DbCondition parameterComparisonCondition(
        FirstPar &&firstPar, Compare operation, SecondPar &&secondPar) noexcept;

    // IN (...) membership from a QSet
    template <typename Str, typename T>
    [[nodiscard]] static DbCondition basicCondition(Str &&parName, const QSet<T> &constraintSet) noexcept;

    // Builds an AND/OR chain from (name, accessor) pairs applied to an object
    template <typename Obj, typename ...KeyGetFns>
    [[nodiscard]] static DbCondition basicConditionFromDbKeyGetFunctions(
        Obj &&obj, Logic logic, KeyGetFns &&...keyGetFns) noexcept;

    // ── Constructors / rule-of-five ──────────────────────────

    DbCondition() = default;

    explicit DbCondition(const QString &condition, const QVariantList &values = {})
        : m_condition(condition), m_values(values) {}

    explicit DbCondition(const QString &condition, const QVariant &value)
        : m_condition(condition), m_values{value} {}

    DbCondition(const DbCondition &)            = default;
    DbCondition(DbCondition &&) noexcept        = default;
    DbCondition &operator=(const DbCondition &) = default;
    DbCondition &operator=(DbCondition &&) noexcept = default;
    ~DbCondition()                              = default;

    // ── Accessors ────────────────────────────────────────────

    [[nodiscard]] const QString     &condition() const noexcept { return m_condition; }
    [[nodiscard]] const QVariantList &values()    const noexcept { return m_values; }

    // Returns the condition string with ? replaced by their literal values.
    // Useful for debugging; T is the expected column type for formatting.
    template <typename T>
    [[nodiscard]] QString conditionWithoutPlaceHolder() const noexcept;

    void setCondition(const QString &condition) noexcept { m_condition = condition; }
    void setValues(const QVariantList &values)  noexcept { m_values    = values;    }

    // ── Boolean logic operators ──────────────────────────────

    [[nodiscard]] DbCondition operator&&(const DbCondition &other) const noexcept
    { return joinCondition(*this, Logic::And, other); }

    [[nodiscard]] DbCondition operator||(const DbCondition &other) const noexcept
    { return joinCondition(*this, Logic::Or, other); }

    // NOT: recognises and cancels double negation automatically.
    [[nodiscard]] DbCondition operator!() const noexcept
    { return DbCondition(negateCondition(m_condition), m_values); }

    [[nodiscard]] bool operator==(const DbCondition &other) const noexcept
    { return m_condition == other.m_condition && m_values == other.m_values; }

    [[nodiscard]] bool operator!=(const DbCondition &other) const noexcept
    { return !(*this == other); }

    // ── Query state ──────────────────────────────────────────

    [[nodiscard]] bool isEmpty()  const noexcept { return m_condition.isEmpty(); }
    [[nodiscard]] bool isValid()  const noexcept { return !m_condition.isEmpty(); }

private:

    QString      m_condition;
    QVariantList m_values;

    [[nodiscard]] static QString wrapCondition(const QString &condition) noexcept
    { return QLatin1String{"(%1)"}.arg(condition); }

    template <typename Str>
    [[nodiscard]] static QString toCondition(Str &&name, Compare operation) noexcept;

    [[nodiscard]] static constexpr bool isRangeOperator(Compare op) noexcept {
        constexpr auto RangeOps = std::make_tuple(
            Compare::Greater, Compare::GreaterEquivalent,
            Compare::Lesser,  Compare::LesserEquivalent);
        return std::apply([=](auto ...e) { return ((op == e) || ...); }, RangeOps);
    }

    [[nodiscard]] static QString negateCondition(const QString &cond) {
        static QRegularExpression notRegex(
            DbSql::toQString(Logic::Not) + R"(\s*\((.*)\))",
            QRegularExpression::CaseInsensitiveOption);
        auto match = notRegex.match(cond.trimmed());
        if (match.hasMatch()) { return match.captured(1).trimmed(); } // double NOT → strip outer NOT(…)
        return QLatin1String("%1 %2").arg(DbSql::toQString(Logic::Not), wrapCondition(cond));
    }

    [[nodiscard]] static DbCondition joinCondition(
        const DbCondition &first, Logic op, const DbCondition &second) noexcept
    {
        if (first.isEmpty())  { return second; }
        if (second.isEmpty()) { return first; }
        if (first == second)  { return first; }
        Q_ASSERT_X(op != Logic::Not, Q_FUNC_INFO, "NOT is unary, not a join operator");

        auto firstLogic  = findFirstTopLevelLogicOp(first.m_condition);
        auto secondLogic = findFirstTopLevelLogicOp(second.m_condition);

        QString lhs = first.m_condition;
        QString rhs = second.m_condition;
        // Wrap sub-expressions with a different top-level operator so SQL
        // precedence is correctly expressed via parentheses, not implicit rules.
        if (firstLogic.has_value()  && firstLogic.value()  != op) { lhs = wrapCondition(lhs); }
        if (secondLogic.has_value() && secondLogic.value() != op) { rhs = wrapCondition(rhs); }

        QVariantList newValues = first.m_values;
        newValues.append(second.m_values);
        return DbCondition{
            QLatin1String("%1 %2 %3").arg(lhs, DbSql::toQString(op), rhs),
            newValues
        };
    }

    [[nodiscard]] static std::optional<Logic> findFirstTopLevelLogicOp(const QString &cond) {
        static QLatin1String AndStr{DbSql::toString(Logic::And)};
        static QLatin1String OrStr {DbSql::toString(Logic::Or)};
        static QRegularExpression re(
            QLatin1String(R"(\s+(%1|%2)\s+)").arg(
                QRegularExpression::escape(AndStr),
                QRegularExpression::escape(OrStr)),
            QRegularExpression::CaseInsensitiveOption);

        auto m = re.match(cond);
        if (!m.hasMatch()) { return std::nullopt; }

        QString tok = m.captured(1);
        if (tok.compare(AndStr, Qt::CaseInsensitive) == 0) { return Logic::And; }
        if (tok.compare(OrStr,  Qt::CaseInsensitive) == 0) { return Logic::Or; }
        return std::nullopt;
    }
};

// ============================================================ //
//             DbConditionT — typed condition wrapper            //
// ============================================================ //

// Carries the column type T so conditionWithoutPlaceHolder() can be called
// without re-specifying the type at the call site.
template <typename T>
class DbConditionT : public DbCondition {
public:
    using MyType = T;
    [[nodiscard]] QString conditionWithoutPlaceHolderT() noexcept {
        if constexpr (std::is_same_v<T, void>) { return condition(); }
        else { return conditionWithoutPlaceHolder<T>(); }
    }
};

namespace DbConditionUtils {
    template <typename T>
    concept IsDbCondition = std::is_same_v<std::decay_t<T>, DbCondition>;

    template <typename T> struct is_dbConditionT : std::false_type {};
    template <typename T> struct is_dbConditionT<DbConditionT<T>> : std::true_type {};
    template <typename T>
    constexpr bool is_dbConditionT_v = is_dbConditionT<T>::value;
}

// ============================================================ //
//              Factory function implementations                 //
// ============================================================ //

template <typename Str, typename T>
inline DbCondition DbCondition::basicCondition(Str &&parName, Compare operation, T &&val) noexcept
{
    using DecayT = std::decay_t<T>;
    if constexpr (FunctionTraitsNs::is_std_optional_v<DecayT>) {
        if (!val.has_value()) { return DbCondition{}; }
        return basicCondition(std::forward<Str>(parName), operation, val.value());
    } else if constexpr (DbTypeUtility::is_var_char_v<DecayT> || std::is_same_v<LongText, DecayT>) {
        return DbCondition{toCondition(std::forward<Str>(parName), operation),
                           {QVariant::fromValue(val.cText())}};
    } else if constexpr (std::is_enum_v<DecayT>) {
        using Underlying = std::underlying_type_t<DecayT>;
        return basicCondition(std::forward<Str>(parName), operation, static_cast<Underlying>(val));
    } else {
        Q_ASSERT_X(QMetaType::isRegistered(qMetaTypeId<DecayT>()),
                   Q_FUNC_INFO, "Type must be registered with Qt's meta-type system");
        return DbCondition{toCondition(std::forward<Str>(parName), operation),
                           {QVariant::fromValue(std::forward<T>(val))}};
    }
}

template <typename Str, typename T>
inline DbCondition DbCondition::basicCondition(
    T &&leftVal, Compare leftOp, Str &&parName, Compare rightOp, T &&rightVal) noexcept
{
    Q_ASSERT_X(isRangeOperator(leftOp) && isRangeOperator(rightOp),
               Q_FUNC_INFO, "Range conditions require > / >= / < / <=");

    if constexpr (FunctionTraitsNs::is_std_optional_v<std::decay_t<T>>) {
        if (!leftVal.has_value() && !rightVal.has_value()) { return DbCondition{}; }
        QString name = ConversionTypesNs::Qt_::toQString(std::forward<Str>(parName));
        if (leftVal.has_value() && rightVal.has_value()) { return basicCondition(leftVal.value(), leftOp, name, rightOp, rightVal.value()); }
        if (leftVal.has_value()) { return basicCondition(name, leftOp,  leftVal.value()); }
        return basicCondition(name, rightOp, rightVal.value());
    } else {
        Q_ASSERT_X(leftVal < rightVal, Q_FUNC_INFO, "Range: leftVal must be < rightVal");
        QString name = ConversionTypesNs::Qt_::toQString(std::forward<Str>(parName));
        auto pattern = QLatin1String("%1 %2 %3").arg(
            toCondition(name, leftOp),
            DbSql::toQString(DbSql::KeyWord::And),
            toCondition(name, rightOp));
        return DbCondition{pattern, QVariantList{std::forward<T>(leftVal), std::forward<T>(rightVal)}};
    }
}

template <typename Str>
inline QString DbCondition::toCondition(Str &&name, Compare operation) noexcept
{
    QString nameStr = ConversionTypesNs::Qt_::toQString(std::forward<Str>(name));
    return QLatin1String("%1 %2 %3").arg(
        nameStr, DbSql::toQString(operation), QLatin1String{DbSql::g_GenericPlaceHolder});
}

template <typename T>
inline QString DbCondition::conditionWithoutPlaceHolder() const noexcept
{
    static_assert(DbSql::g_GenericPlaceHolder == std::string_view{"?"},
                  "Update this function if the placeholder character changes");
    static QRegularExpression regex(R"(\?)");
    QRegularExpressionMatchIterator it = regex.globalMatch(m_condition);

    QString result;
    int lastIndex = 0;
    int count     = 0;

    while (it.hasNext()) {
        auto match = it.next();
        if (count >= m_values.size()) {
            Q_ASSERT_X(false, Q_FUNC_INFO, "Unbalanced placeholders");
            return {};
        }
        result += m_condition.mid(lastIndex, match.capturedStart() - lastIndex);
        result += DbType::toDbValue(DbType::fromVariant<T>(m_values.at(count)));
        lastIndex = match.capturedEnd();
        ++count;
    }
    result += m_condition.mid(lastIndex);

    if (count != m_values.size()) {
        Q_ASSERT_X(false, Q_FUNC_INFO, "Unbalanced placeholders");
        return {};
    }
    return result;
}

template <typename Str, typename T>
inline DbCondition DbCondition::basicCondition(Str &&parName, const QSet<T> &constraintSet) noexcept
{
    using DecayT = std::decay_t<T>;
    QVariantList values;
    values.reserve(constraintSet.size());

    for (const auto &val : constraintSet) {
        if constexpr (FunctionTraitsNs::is_std_optional_v<DecayT>) {
            if (val.has_value()) { values.append(val.value()); }
        } else if constexpr (DbTypeUtility::is_var_char_v<DecayT> || std::is_same_v<DecayT, LongText>) {
            values.append(val.cText());
        } else if constexpr (std::is_enum_v<DecayT>) {
            values.append(static_cast<std::underlying_type_t<DecayT>>(val));
        } else {
            values.append(val);
        }
    }

    if constexpr (FunctionTraitsNs::is_std_optional_v<DecayT>) {
        if (values.isEmpty()) { return DbCondition{}; }
    }

    QVector<QString> placeholders(constraintSet.size(), QLatin1String{DbSql::g_GenericPlaceHolder});
    auto pattern = QLatin1String("%1 %2 (%3)").arg(
        ConversionTypesNs::Qt_::toQString(parName),
        DbSql::toQString(DbSql::KeyWord::In),
        placeholders.toList().join(", "));
    return DbCondition{pattern, values};
}

template <typename Obj, typename ...KeyGetFns>
inline DbCondition DbCondition::basicConditionFromDbKeyGetFunctions(
    Obj &&obj, Logic logic, KeyGetFns &&...keyGetFns) noexcept
{
    static_assert(
        (std::is_invocable_v<decltype(keyGetFns.getValFn), std::decay_t<Obj>> && ...),
        "Each KeyGetFn must be invocable with the object type");

    DbCondition condition;
    ((condition = joinCondition(
          condition, logic,
          basicCondition(keyGetFns.name, Compare::Equal,
                         std::invoke(keyGetFns.getValFn, obj)))), ...);
    return condition;
}

template <typename Str>
inline DbCondition DbCondition::nullCondition(Str &&parName, bool isNull) noexcept
{
    QString cond = QLatin1String("%1 %2 %3").arg(
        ConversionTypesNs::Qt_::toQString(std::forward<Str>(parName)),
        DbSql::toString(DbSql::KeyWord::Is),
        DbSql::toString(isNull ? DbSql::KeyWord::Null : DbSql::KeyWord::NotNull));
    return DbCondition{cond};
}

template <typename ...Args>
inline DbCondition DbCondition::atLeastOneNullable(bool isNull, Args &&...names) noexcept
{
    DbCondition condition;
    (void)std::initializer_list<int>{
        (condition = condition || nullCondition(names, isNull), 0)...
    };
    return condition;
}

template <typename Str>
inline DbCondition DbCondition::isNaNCondition(Str &&parName, bool isNaN) noexcept
{
    namespace Conv = ConversionTypesNs::Qt_;
    QString name = Conv::toQString(std::forward<Str>(parName));
    QString cond = QLatin1String("%1 %2 %3").arg(
        name,
        DbSql::toString(isNaN ? DbSql::KeyWord::NotEqual : DbSql::KeyWord::Equal),
        name);
    return DbCondition{cond};
}

template <typename FirstPar, typename SecondPar>
inline DbCondition DbCondition::parameterComparisonCondition(
    FirstPar &&firstPar, Compare operation, SecondPar &&secondPar) noexcept
{
    namespace Conv = ConversionTypesNs::Qt_;
    QString cond = QLatin1String("%1 %2 %3").arg(
        Conv::toQString(std::forward<FirstPar>(firstPar)),
        DbSql::toQString(operation),
        Conv::toQString(std::forward<SecondPar>(secondPar)));
    return DbCondition{cond};
}

template <typename Str>
inline DbCondition DbCondition::emptyStringCondition(Str &&parName, bool isEmpty) noexcept
{
    namespace Conv = ConversionTypesNs::Qt_;
    QString cond = QLatin1String("%1 %2 ''").arg(
        Conv::toQString(std::forward<Str>(parName)),
        isEmpty ? DbSql::toQString(DbSql::KeyWord::Equal)
                : DbSql::toQString(DbSql::KeyWord::NotEqual));
    return DbCondition{cond};
}

template <typename ...StrArgs>
inline DbCondition DbCondition::allNanCondition(bool isNaN, StrArgs &&...names) noexcept
{
    DbCondition condition;
    ((condition = condition && DbCondition::isNaNCondition(std::forward<StrArgs>(names), isNaN)), ...);
    return condition;
}

template <typename ...StrArgs>
inline DbCondition DbCondition::allNullCondition(bool isNull, StrArgs &&...names) noexcept
{
    DbCondition condition;
    ((condition = condition && DbCondition::nullCondition(std::forward<StrArgs>(names), isNull)), ...);
    return condition;
}
