// QtTest
#include <QtTest>

// Unit under test
#include "Core/DbSql.h"

// ============================================================ //
//   Tests for DbSql — keyword strings and enum conversion      //
// ============================================================ //

class TestDbSql : public QObject {
    Q_OBJECT

private slots:

    // ── toString() produces the expected SQL keywords ─────────
    void keywordStrings() {
        QCOMPARE(QString(DbSql::toString(DbSql::KeyWord::Select).data()), QString("SELECT"));
        QCOMPARE(QString(DbSql::toString(DbSql::KeyWord::From).data()),   QString("FROM"));
        QCOMPARE(QString(DbSql::toString(DbSql::KeyWord::Where).data()),  QString("WHERE"));
        QCOMPARE(QString(DbSql::toString(DbSql::KeyWord::Equal).data()),  QString("="));
    }

    // ── Domain enums route through KeyWord correctly ──────────
    void joinTypeStrings() {
        QCOMPARE(DbSql::toQString(DbSql::JoinType::Inner), QString("INNER JOIN"));
        QCOMPARE(DbSql::toQString(DbSql::JoinType::Left),  QString("LEFT JOIN"));
        // Regression: this previously returned "INNER JOIN" by copy-paste mistake.
        QCOMPARE(DbSql::toQString(DbSql::JoinType::Cross), QString("CROSS JOIN"));
    }

    void compareOperatorStrings() {
        QCOMPARE(DbSql::toQString(DbSql::CompareOperation::Greater),          QString(">"));
        QCOMPARE(DbSql::toQString(DbSql::CompareOperation::GreaterEquivalent),QString(">="));
        QCOMPARE(DbSql::toQString(DbSql::CompareOperation::NotEqual),         QString("<>"));
        QCOMPARE(DbSql::toQString(DbSql::CompareOperation::Like),             QString("LIKE"));
    }

    // ── Bidirectional convert<From,To>() round-trips ──────────
    void enumConversionRoundTrip() {
        // JoinType -> KeyWord -> JoinType
        constexpr auto kwInner = DbSql::convert<DbSql::JoinType, DbSql::KeyWord>(DbSql::JoinType::Inner);
        static_assert(DbSql::convert<DbSql::KeyWord, DbSql::JoinType>(kwInner) == DbSql::JoinType::Inner);
        QCOMPARE(static_cast<int>(DbSql::convert<DbSql::KeyWord, DbSql::JoinType>(kwInner)),
                 static_cast<int>(DbSql::JoinType::Inner));

        // Operation -> KeyWord -> Operation
        constexpr auto kwSel = DbSql::convert<DbSql::Operation, DbSql::KeyWord>(DbSql::Operation::Select);
        static_assert(DbSql::convert<DbSql::KeyWord, DbSql::Operation>(kwSel) == DbSql::Operation::Select);
        QVERIFY(true);
    }

    // ── convert/toString are usable in constexpr context ──────
    void constexprUsable() {
        static_assert(DbSql::toString(DbSql::KeyWord::And) == std::string_view{"AND"});
        QVERIFY(true);
    }
};

QTEST_APPLESS_MAIN(TestDbSql)
#include "tst_dbsql.moc"
