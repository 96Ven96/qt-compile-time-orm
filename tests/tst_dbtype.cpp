// QtTest
#include <QtTest>

// Unit under test
#include "Core/DbType.h"

// ============================================================ //
//   Tests for DbType — C++ → SQL type and value mapping        //
// ============================================================ //

class TestDbType : public QObject {
    Q_OBJECT

private slots:

    // ── toString<T>() → SQL type names ────────────────────────
    void sqlTypeNames() {
        QCOMPARE(DbType::toString<int>(),        QString("INTEGER"));
        QCOMPARE(DbType::toString<qint64>(),     QString("BIGINT"));
        QCOMPARE(DbType::toString<bool>(),       QString("BOOLEAN"));
        QCOMPARE(DbType::toString<QByteArray>(), QString("BLOB"));
        QCOMPARE(DbType::toString<QString>(),    QString("VARCHAR(255)"));
        QCOMPARE(DbType::toString<LongText>(),   QString("TEXT"));
        QCOMPARE(DbType::toString<VarChar<50>>(),QString("VARCHAR(50)"));
        QCOMPARE(DbType::toString<qreal>(),      QString("REAL"));
    }

    // ── toDbValue() → SQL literal representation ──────────────
    void integerLiteral() {
        QCOMPARE(DbType::toDbValue(42),   QString("42"));
        QCOMPARE(DbType::toDbValue(-7),   QString("-7"));
    }

    void boolLiteral() {
        QCOMPARE(DbType::toDbValue(true),  QString("1"));
        QCOMPARE(DbType::toDbValue(false), QString("0"));
    }

    void stringLiteralIsQuotedAndEscaped() {
        QCOMPARE(DbType::toDbValue(QString("hello")), QString("'hello'"));
        // single quotes must be doubled to be SQL-safe
        QCOMPARE(DbType::toDbValue(QString("d'Angelo")), QString("'d''Angelo'"));
    }

    void realLiteralTrimsTrailingZeros() {
        QCOMPARE(DbType::toDbValue(3.5),  QString("3.5"));
        QCOMPARE(DbType::toDbValue(10.0), QString("10"));
    }

    void byteArrayLiteralIsHexBlob() {
        QByteArray ba = QByteArray::fromHex("deadbeef");
        QCOMPARE(DbType::toDbValue(ba), QString("X'deadbeef'"));
    }

    void nullptrLiteral() {
        QCOMPARE(DbType::toDbValue(nullptr), QString("NULL"));
    }

    // ── VarChar<N> length is part of the type ─────────────────
    void varCharCarriesLength() {
        static_assert(VarChar<64>::length == 64);
        VarChar<10> v{QString("abc")};
        QVERIFY(!v.isEmpty());
        QCOMPARE(v.cText(), QString("abc"));
    }

    // ── fromVariant round-trips through QVariant ──────────────
    void fromVariantBasic() {
        QCOMPARE(DbType::fromVariant<int>(QVariant(99)), 99);
        QCOMPARE(DbType::fromVariant<QString>(QVariant(QString("x"))), QString("x"));
        auto lt = DbType::fromVariant<LongText>(QVariant(QString("body")));
        QCOMPARE(lt.cText(), QString("body"));
    }
};

QTEST_APPLESS_MAIN(TestDbType)
#include "tst_dbtype.moc"
