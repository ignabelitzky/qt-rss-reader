#include <QtTest>
#include <QAbstractItemModelTester>
#include <QFile>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSqlQuery>
#include <QStatusBar>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTableView>
#include <QTemporaryDir>
#include "src/core/rssparser.h"
#include "src/db/databasemanager.h"
#include "src/delegates/htmldelegate.h"
#include "src/ui/mainwindow.h"
#include "src/ui/dialogs/addfeeddialog.h"

class ReaderTests : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_directory;
    QString m_originalDirectory;
    QTcpServer m_server;
    int m_requests = 0;
    QByteArray m_response = R"(<rss><channel><item><title>Article &amp; news</title>
        <link>https://example.com/article?a=1&amp;b=2</link>
        <description><![CDATA[<p>A <b>formatted</b> article preview.</p>]]></description>
        <pubDate>Wed, 02 Oct 2002 13:00:00 GMT</pubDate></item></channel></rss>)";

    Feed feed(const QString &name) const
    {
        Feed result;
        result.name = name;
        result.url = QString("http://127.0.0.1:%1/feed").arg(m_server.serverPort());
        return result;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        m_originalDirectory = QDir::currentPath();
        QVERIFY(QDir::setCurrent(m_directory.path()));
        QVERIFY(DatabaseManager::initialize());
        QVERIFY(m_server.listen(QHostAddress::LocalHost));
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (auto *socket = m_server.nextPendingConnection())
            {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    const auto request = socket->readAll();
                    if (!request.contains("GET "))
                        return;
                    ++m_requests;
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/xml\r\nContent-Length: "
                                  + QByteArray::number(m_response.size()) + "\r\nConnection: close\r\n\r\n" + m_response);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        QFile stylesheet(":/styles/style.qss");
        QVERIFY(stylesheet.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(stylesheet.readAll()));
    }

    void init()
    {
        QSqlQuery query(DatabaseManager::database());
        QVERIFY(query.exec("DROP TRIGGER IF EXISTS reject_update"));
        QVERIFY(query.exec("DROP TRIGGER IF EXISTS reject_delete"));
        QVERIFY(query.exec("DELETE FROM feeds"));
    }

    void rssContentPriorityAndNestedMetadata()
    {
        QString error;
        const auto items = RssParser::parse(R"(<rss xmlns:content="http://purl.org/rss/1.0/modules/content/">
            <channel><item><title>Title</title><link>https://example.com</link>
            <source><title>Wrong title</title><link>https://wrong.example.com</link></source>
            <content:encoded><![CDATA[<p>Full content</p>]]></content:encoded>
            <description>Summary</description></item></channel></rss>)", &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().title(), QString("Title"));
        QCOMPARE(items.first().link(), QString("https://example.com"));
        QCOMPARE(items.first().description(), QString("<p>Full content</p>"));
    }

    void atomContentAndPublishedDate()
    {
        const auto items = RssParser::parse(R"(<feed xmlns="http://www.w3.org/2005/Atom"><entry>
            <title>Atom title</title><link href="https://example.com/article"/>
            <link rel="self" href="https://example.com/api"/>
            <published>2026-01-01T00:00:00Z</published><updated>2026-02-01T00:00:00Z</updated>
            <content type="xhtml"><div xmlns="http://www.w3.org/1999/xhtml"><p>First</p><p>Second</p></div></content>
            </entry></feed>)");
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().pubDate().date(), QDate(2026, 1, 1));
        QVERIFY(items.first().description().contains("<p>Second</p>"));
        QCOMPARE(items.first().link(), QString("https://example.com/article"));
    }

    void malformedAndNonFeedResponses()
    {
        for (const auto &xml : {QByteArray("<rss><channel>"), QByteArray("<html><body>Error</body></html>"), QByteArray()})
        {
            QString error;
            QVERIFY(RssParser::parse(xml, &error).isEmpty());
            QVERIFY(!error.isEmpty());
        }
    }

    void filteredInsertAndModelContract()
    {
        FeedRepository repository;
        FeedTableModel model(&repository);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QVERIFY(model.addFeed(feed("Zebra")));
        QVERIFY(model.addFeed(feed("Alpha")));
        model.setSearchTerm("Alpha");
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(model.addFeed(feed("Beta")));
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(model.addFeed(feed("Alpha two")));
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.feedAt(0).name, QString("Alpha"));
        QVERIFY(model.removeFeed(0));
        QCOMPARE(model.feedAt(0).name, QString("Alpha two"));
        QCOMPARE(model.rowCount(model.index(0, 0)), 0);
    }

    void failedWritesPreserveModel()
    {
        FeedRepository repository;
        FeedTableModel model(&repository);
        QVERIFY(model.addFeed(feed("Original")));
        QSqlQuery query(DatabaseManager::database());
        QVERIFY(query.exec("CREATE TRIGGER reject_update BEFORE UPDATE ON feeds BEGIN SELECT RAISE(FAIL, 'test failure'); END"));
        QTest::ignoreMessage(QtCriticalMsg, R"(FeedRepository::update failed: "test failure Unable to fetch row")");
        QVERIFY(!model.setData(model.index(0, Name), "Changed", Qt::EditRole));
        QCOMPARE(model.feedAt(0).name, QString("Original"));
        QVERIFY(query.exec("CREATE TRIGGER reject_delete BEFORE DELETE ON feeds BEGIN SELECT RAISE(FAIL, 'test failure'); END"));
        QTest::ignoreMessage(QtCriticalMsg, R"(FeedRepository::remove failed: "test failure Unable to fetch row")");
        QVERIFY(!model.removeFeed(0));
        QCOMPARE(model.rowCount(), 1);
    }

    void previewHeightAndPalette()
    {
        RssModel model;
        model.setItems({RssItem("Title", "https://example.com?a=1&b=2",
            QString("<p style='color:black;background:white'>Long article</p>").repeated(100), {})});
        HtmlDelegate delegate;
        QStyleOptionViewItem option;
        option.rect = QRect(0, 0, 200, 160);
        option.font = qApp->font();
        option.fontMetrics = QFontMetrics(option.font);
        option.palette.setColor(QPalette::Text, Qt::red);
        option.palette.setColor(QPalette::HighlightedText, Qt::green);
        QCOMPARE(delegate.sizeHint(option, model.index(0, 1)).height(), 160);
        for (bool selected : {false, true})
        {
            option.state = QStyle::State_Enabled | (selected ? QStyle::State_Selected : QStyle::State_None);
            QImage rendered(option.rect.size(), QImage::Format_ARGB32);
            rendered.fill(Qt::transparent);
            QPainter painter(&rendered);
            delegate.paint(&painter, option, model.index(0, 1)); // Also exercises a null widget.
            painter.end();
            bool foundText = false;
            for (int y = 6; y < 30; ++y)
                for (int x = 6; x < 180; ++x)
                {
                    const QColor pixel = rendered.pixelColor(x, y);
                    foundText |= selected ? (pixel.green() > pixel.red() + 60 && pixel.green() > pixel.blue() + 60)
                                          : (pixel.red() > pixel.green() + 60 && pixel.red() > pixel.blue() + 60);
                }
            QVERIFY(foundText);
        }
    }

    void dialogValidatesAndTrims()
    {
        AddFeedDialog dialog;
        auto *url = dialog.findChild<QLineEdit *>("urlLineEdit");
        url->setText("file:///tmp/feed.xml");
        QTimer::singleShot(0, []() {
            if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                message->accept();
        });
        dialog.accept();
        QCOMPARE(dialog.result(), 0);
        url->setText("  https://example.com/rss  ");
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QCOMPARE(dialog.getFeed().url, QString("https://example.com/rss"));
        QCOMPARE(dialog.getFeed().name, QString("example.com"));
    }

    void refreshFilterSelectionAndResponsiveLayout()
    {
        FeedRepository repository;
        QVERIFY(repository.add(feed("Example feed")));
        MainWindow window;
        window.show();
        auto *feeds = window.findChild<QTableView *>("feedTableView");
        auto *articles = window.findChild<QTableView *>("rssTableView");
        auto *model = qobject_cast<FeedTableModel *>(feeds->model());
        auto *search = window.findChild<QLineEdit *>("searchLineEdit");
        feeds->setCurrentIndex(model->index(0, Name));
        QTRY_COMPARE(articles->model()->rowCount(), 1);
        const int requests = m_requests;
        model->load();
        QVERIFY(feeds->currentIndex().isValid());
        QCOMPARE(articles->model()->rowCount(), 1);
        QCOMPARE(m_requests, requests);
        window.findChild<QPushButton *>("refreshButton")->click();
        QTRY_COMPARE(m_requests, requests + 1);
        QTRY_COMPARE(articles->model()->rowCount(), 1);

        for (const QSize size : {QSize(800, 600), QSize(1440, 900)})
        {
            window.resize(size);
            QTest::qWait(30);
            QCOMPARE(articles->horizontalScrollBar()->maximum(), 0);
            QVERIFY(articles->rowHeight(0) <= 160);
            QVERIFY(articles->columnWidth(1) > 90);
            QVERIFY(window.grab().save(m_directory.filePath(QString("window-%1.png").arg(size.width()))));
            if (const auto output = qEnvironmentVariable("RSS_TEST_SCREENSHOT"); !output.isEmpty())
                QVERIFY(window.grab().save(output + QString("-%1.png").arg(size.width())));
        }
        // Optional local screenshots for reviewing the actual Widgets rendering.
        if (const auto output = qEnvironmentVariable("RSS_TEST_SCREENSHOT"); !output.isEmpty())
            QVERIFY(window.grab().save(output));
        search->setText("missing feed");
        QTRY_COMPARE(model->rowCount(), 0);
        QCOMPARE(articles->model()->rowCount(), 0);
        QVERIFY(!window.findChild<QPushButton *>("removeButton")->isEnabled());
        search->clear();
        QTRY_COMPARE(model->rowCount(), 1);
        feeds->setCurrentIndex(model->index(0, Name));
        QTRY_COMPARE(articles->model()->rowCount(), 1);
        QVERIFY(model->setData(model->index(0, Enabled), false, Qt::EditRole));
        QCOMPARE(articles->model()->rowCount(), 0);
        QVERIFY(model->setData(model->index(0, Enabled), true, Qt::EditRole));
        QTRY_COMPARE(articles->model()->rowCount(), 1);
        QVERIFY(model->removeFeed(0));
        QCOMPARE(articles->model()->rowCount(), 0);
        QVERIFY(!window.findChild<QPushButton *>("removeButton")->isEnabled());
    }

    void fetcherReportsInvalidXmlAndIgnoresSupersededRequests()
    {
        RssFetcher fetcher;
        QSignalSpy ready(&fetcher, &RssFetcher::feedReady);
        QSignalSpy errors(&fetcher, &RssFetcher::errorOcurred);
        const QUrl url(feed("test").url);
        fetcher.fetch(1, url);
        fetcher.fetch(2, url);
        QTRY_COMPARE(ready.count(), 1);
        QCOMPARE(ready.first().at(0).toInt(), 2);
        QCOMPARE(errors.count(), 0);
        const auto previousResponse = m_response;
        m_response = "<rss><channel>";
        fetcher.fetch(3, url);
        QTRY_COMPARE(errors.count(), 1);
        QCOMPARE(errors.first().at(0).toInt(), 3);
        QCOMPARE(ready.count(), 1);
        m_response = previousResponse;
    }

    void cleanupTestCase()
    {
        QDir::setCurrent(m_originalDirectory);
    }
};

QTEST_MAIN(ReaderTests)
#include "tst_rssreader.moc"
