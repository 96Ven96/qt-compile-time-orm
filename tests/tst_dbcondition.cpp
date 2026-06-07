// QtTest
#include <QtTest>

// Unit under test
#include "Core/DbCondition.h"

// ============================================================ //
//   Tests for DbCondition — fluent WHERE builder               //
//                                                              //
//   These are the highest-value tests: DbCondition produces    //
//   raw SQL fragments, and subtle bugs there (operator         //
//   precedence, range bounds) generate silently wrong queries. //
// ============================================================ //

class TestDbCondition : public QObject {
    Q_OBJECT

private slots:

    // ── Single comparison: string + value separated ───────────
    void basicComparison() {
        auto c = DbCondition::basicCondition(QString("price"), DbSql::CompareOperation::Greater, 10);
        QCOMPARE(c.condition(), QString("price > ?"));
        QCOMPARE(c.values().size(), 1);
        QCOMPARE(c.values().at(0).toInt(), 10);
    }

    // ── AND of two conditions, same operator → no extra parens ─
    void andChainNoParens() {
        auto a = DbCondition::basicCondition(QString("a"), DbSql::CompareOperation::Equal, 1);
        auto b = DbCondition::basicCondition(QString("b"), DbSql::CompareOperation::Equal, 2);
        auto c = a && b;
        QCOMPARE(c.condition(), QString("a = ? AND b = ?"));
        QCOMPARE(c.values().size(), 2);
    }

    // ── Mixed operators → correct parenthesisation ────────────
    // (a OR b) AND c : the OR sub-expression must be wrapped so
    // SQL precedence does not silently turn it into a OR (b AND c).
    void mixedOperatorPrecedence() {
        auto a = DbCondition::basicCondition(QString("a"), DbSql::CompareOperation::Equal, 1);
        auto b = DbCondition::basicCondition(QString("b"), DbSql::CompareOperation::Equal, 2);
        auto cc = DbCondition::basicCondition(QString("c"), DbSql::CompareOperation::Equal, 3);
        auto expr = (a || b) && cc;
        QCOMPARE(expr.condition(), QString("(a = ? OR b = ?) AND c = ?"));
        QCOMPARE(expr.values().size(), 3);
    }

    // ── NOT wraps; double NOT cancels out ─────────────────────
    void notAndDoubleNot() {
        auto a = DbCondition::basicCondition(QString("a"), DbSql::CompareOperation::Equal, 1);
        QCOMPARE((!a).condition(),  QString("NOT (a = ?)"));
        QCOMPARE((!!a).condition(), QString("a = ?"));
    }

    // ── Empty condition is the identity element of && / || ─────
    void emptyIsIdentity() {
        DbCondition empty;
        auto a = DbCondition::basicCondition(QString("a"), DbSql::CompareOperation::Equal, 1);
        QCOMPARE((empty && a).condition(), a.condition());
        QCOMPARE((a && empty).condition(), a.condition());
    }

    // ── Range overload: lower AND upper bound ─────────────────
    // Regression guard: a copy-paste bug once emitted the lower
    // operator for BOTH bounds ("x > ? AND x > ?").
    void rangeUsesBothBounds() {
        auto c = DbCondition::basicCondition(0, DbSql::CompareOperation::Greater, QString("x"), DbSql::CompareOperation::Lesser, 10);
        QCOMPARE(c.condition(), QString("x > ? AND x < ?"));
        QCOMPARE(c.values().size(), 2);
        QCOMPARE(c.values().at(0).toInt(), 0);
        QCOMPARE(c.values().at(1).toInt(), 10);
    }

    // ── IN (...) membership from a set ────────────────────────
    void inMembership() {
        QSet<int> ids{1, 2, 3};
        auto c = DbCondition::basicCondition(QString("id"), ids);
        // QSet iteration order is unspecified → assert shape, not value order.
        QCOMPARE(c.condition(), QString("id IN (?, ?, ?)"));
        QCOMPARE(c.values().size(), 3);
    }

    // ── NULL / NOT NULL ───────────────────────────────────────
    void nullConditions() {
        QCOMPARE(DbCondition::nullCondition(QString("x"), true).condition(),
                 QString("x IS NULL"));
        QCOMPARE(DbCondition::nullCondition(QString("x"), false).condition(),
                 QString("x IS NOT NULL"));
    }

    // ── Optional value absent → empty condition (dropped) ─────
    void optionalAbsentYieldsEmpty() {
        std::optional<int> none;
        auto c = DbCondition::basicCondition(QString("x"), DbSql::CompareOperation::Equal, none);
        QVERIFY(c.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestDbCondition)
#include "tst_dbcondition.moc"
