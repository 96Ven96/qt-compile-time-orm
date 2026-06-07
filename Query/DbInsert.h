#pragma once

// std
#include <iterator>
#include <tuple>
#include <type_traits>
#include <utility>

// Qt
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QVariant>

// Core
#include "../Core/DbEntry.h"
#include "../Core/DbSql.h"
#include "../Core/DbGenericConcepts.h"

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

// ============================================================ //
//                    INSERT QUERY BUILDER                       //
// ============================================================ //

/*!
 * \file DbInsert.h
 * \brief Builds prepared INSERT statements from a container of entities.
 *
 * Two shapes are produced, chosen at compile time:
 *   - entities that declare `static asInsertTuple(const T&)` (the uniform pattern of every
 *     normal table) →  INSERT INTO t (c1, c2, …) VALUES (?, …), (?, …)  with bound values;
 *   - entities whose only column is the auto-increment primary key (no asInsertTuple) →
 *     INSERT INTO t DEFAULT VALUES, because SQLite rejects the empty "() VALUES ()" form.
 *
 * \note Slimmed for the portfolio: an absent optional cell is bound as NULL (one positional
 *       placeholder per column), rather than reproducing the full column-DEFAULT handling of
 *       the production builder. The compile-time strategy selection and the DEFAULT VALUES
 *       special case are the points of interest here.
 */
namespace DbInsert {

    //! Detects the codebase's uniform "static asInsertTuple(const T&)" pattern.
    template <typename T>
    concept HasAsInsertTuple = requires(const T & t) { T::asInsertTuple(t); };

    namespace Detail {
        //! Binds one InsertScheme cell: its value if present, otherwise SQL NULL.
        template <typename T, auto D>
        inline void bindCell(const DbEntry::InsertScheme<T, D> & scheme, int & index, QSqlQuery & query) noexcept {
            if (scheme.hasValue()) { query.bindValue(index++, QVariant::fromValue(scheme.value())); }
            else                   { query.bindValue(index++, QVariant{}); }   // -> NULL
        }
    } // namespace Detail

    /*!
     * \brief Builds an INSERT for a non-empty container of same-typed entities.
     *
     * \param items         the rows to insert (must not be empty)
     * \param returningCols optional comma-separated columns for a trailing RETURNING clause.
     *                      Only meaningful for a single row in the DEFAULT VALUES case (asserted).
     * \returns a prepared QSqlQuery (values already bound); execute it with QSqlQuery::exec().
     */
    template <typename Container>
    [[nodiscard]] inline QSqlQuery insertQuery(const Container & items,
                                               const QString & returningCols = {}) noexcept {
        using T = std::remove_cvref_t<typename Container::value_type>;
        static_assert(DbGenericConceptsNs::IsSqlTable<T>, "Container must hold an IsSqlTable entity");
        using KW = DbSql::KeyWord;

        Q_ASSERT_X(!items.empty(), Q_FUNC_INFO, "insertQuery called with an empty container");

        const QString table = ConversionTypesNs::Qt_::toQString(T::tableName());
        const int     rows  = static_cast<int>(items.size());

        if constexpr (!HasAsInsertTuple<T>) {
            // ── PK-only table → DEFAULT VALUES ────────────────────────────────────
            if (!returningCols.isEmpty()) {
                Q_ASSERT_X(rows == 1, Q_FUNC_INFO, "DEFAULT VALUES + RETURNING is single-row only");
                QSqlQuery query;
                query.prepare(QStringLiteral("%1 %2 %3 %4 %5 %6").arg(
                    DbSql::toQString(KW::InsertInto), table,
                    DbSql::toQString(KW::Default),    DbSql::toQString(KW::Values),
                    DbSql::toQString(KW::Returning),  returningCols));
                return query;
            }
            const QString one = QStringLiteral("%1 %2 %3 %4").arg(
                DbSql::toQString(KW::InsertInto), table,
                DbSql::toQString(KW::Default),    DbSql::toQString(KW::Values));
            if (rows == 1) {
                QSqlQuery query;
                query.prepare(one);
                return query;
            }
            // Multi-row DEFAULT VALUES needs separate statements (no single prepared form).
            QString sql = one;
            for (int i = 1; i < rows; ++i) { sql += QStringLiteral("; ") + one; }
            return QSqlQuery{sql};
        } else {
            // ── Normal path: columns + placeholders derived from asInsertTuple ────
            QStringList columns;
            std::apply([&](const auto &... field) { (columns.append(field.name()), ...); },
                       T::asInsertTuple(*std::begin(items)));

            QStringList cellPlaceholders;
            for (int i = 0; i < columns.size(); ++i) { cellPlaceholders << QStringLiteral("?"); }
            const QString oneRow = QStringLiteral("(%1)").arg(cellPlaceholders.join(QStringLiteral(", ")));

            QStringList rowBlocks;
            for (int r = 0; r < rows; ++r) { rowBlocks << oneRow; }

            QString sql = QStringLiteral("%1 %2 (%3) %4 %5").arg(
                DbSql::toQString(KW::InsertInto), table,
                columns.join(QStringLiteral(", ")),
                DbSql::toQString(KW::Values), rowBlocks.join(QStringLiteral(", ")));
            if (!returningCols.isEmpty()) { sql += QStringLiteral(" %1 %2").arg(DbSql::toQString(KW::Returning), returningCols); }

            QSqlQuery query;
            query.prepare(sql);
            int index = 0;
            for (const auto & item : items) {
                std::apply([&](const auto &... field) { (Detail::bindCell(field, index, query), ...); },
                           T::asInsertTuple(item));
            }
            return query;
        }
    }

} // namespace DbInsert
