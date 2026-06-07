// QtTest
#include <QtTest>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

// Qt
#include <QList>
#include <QString>

// Units under test
#include "Query/DbInsert.h"
#include "ORM/ExampleOrderItemEntity.h"   // normal entity (has asInsertTuple)
#include "ORM/ExampleTagEntity.h"         // PK-only entity (no asInsertTuple)

// ============================================================ //
//   Tests for DbInsert — INSERT generation                      //
//                                                               //
//   Verifies both the generated SQL string and end-to-end       //
//   execution against an in-memory SQLite database, for the two //
//   strategies: a normal entity vs a PK-only table that must    //
//   fall back to "DEFAULT VALUES".                              //
// ============================================================ //

class TestDbInsert : public QObject {
    Q_OBJECT

    static OrderItemEntity makeItem(int order, int product, int qty) {
        OrderItemEntity e;
        e.orderId = order; e.productId = product; e.quantity = qty;
        return e;
    }

private slots:

    void initTestCase() {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(":memory:");
        QVERIFY2(db.open(), "Could not open in-memory SQLite database");

        QSqlQuery ddl;
        // Tables exist up-front so that prepare() succeeds in the string-only tests too.
        QVERIFY(ddl.exec("CREATE TABLE order_items ("
                         "id INTEGER PRIMARY KEY, order_id INTEGER, "
                         "product_id INTEGER, quantity INTEGER)"));
        QVERIFY(ddl.exec("CREATE TABLE tags (id INTEGER PRIMARY KEY AUTOINCREMENT)"));
    }

    void cleanupTestCase() {
        QSqlDatabase::database().close();
        QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
    }

    // ── Compile-time strategy selection ───────────────────────
    void hasAsInsertTupleConcept() {
        static_assert(DbInsert::HasAsInsertTuple<OrderItemEntity>);
        static_assert(!DbInsert::HasAsInsertTuple<TagEntity>);
        QVERIFY(true);
    }

    // ── Normal entity → "INSERT INTO t (cols) VALUES (?, …)" ──
    void normalInsertSql() {
        const QList<OrderItemEntity> items{ makeItem(42, 100, 3) };
        QSqlQuery q = DbInsert::insertQuery(items);
        QCOMPARE(q.lastQuery(),
                 QString("INSERT INTO order_items (order_id, product_id, quantity) VALUES (?, ?, ?)"));
    }

    // ── Multi-row repeats the value block ─────────────────────
    void normalInsertMultiRowSql() {
        const QList<OrderItemEntity> items{ makeItem(42, 100, 3), makeItem(42, 101, 1) };
        QSqlQuery q = DbInsert::insertQuery(items);
        QCOMPARE(q.lastQuery(),
                 QString("INSERT INTO order_items (order_id, product_id, quantity) "
                         "VALUES (?, ?, ?), (?, ?, ?)"));
    }

    // ── PK-only entity → DEFAULT VALUES (the special case) ────
    void defaultValuesSql() {
        const QList<TagEntity> items{ TagEntity{} };
        QSqlQuery q = DbInsert::insertQuery(items);
        QCOMPARE(q.lastQuery(), QString("INSERT INTO tags DEFAULT VALUES"));
    }

    // ── PK-only entity + RETURNING ────────────────────────────
    void defaultValuesWithReturningSql() {
        const QList<TagEntity> items{ TagEntity{} };
        QSqlQuery q = DbInsert::insertQuery(items, QStringLiteral("id"));
        QCOMPARE(q.lastQuery(), QString("INSERT INTO tags DEFAULT VALUES RETURNING id"));
    }

    // ── End-to-end: a normal multi-row insert really writes rows ──
    void endToEndNormalInsert() {
        QSqlQuery clean; QVERIFY(clean.exec("DELETE FROM order_items"));

        const QList<OrderItemEntity> items{ makeItem(42, 100, 3), makeItem(42, 101, 1) };
        QSqlQuery q = DbInsert::insertQuery(items);
        QVERIFY2(q.exec(), qPrintable(q.lastError().text()));

        QSqlQuery check;
        QVERIFY(check.exec("SELECT product_id, quantity FROM order_items ORDER BY product_id"));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 100);
        QCOMPARE(check.value(1).toInt(), 3);
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 101);
        QCOMPARE(check.value(1).toInt(), 1);
        QVERIFY(!check.next());          // exactly two rows
    }

    // ── End-to-end: DEFAULT VALUES really creates a row ───────
    void endToEndDefaultValues() {
        QSqlQuery clean; QVERIFY(clean.exec("DELETE FROM tags"));

        const QList<TagEntity> items{ TagEntity{} };
        QSqlQuery q = DbInsert::insertQuery(items);
        QVERIFY2(q.exec(), qPrintable(q.lastError().text()));

        QSqlQuery check;
        QVERIFY(check.exec("SELECT COUNT(*) FROM tags"));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 1);
    }
};

QTEST_GUILESS_MAIN(TestDbInsert)
#include "tst_dbinsert.moc"
