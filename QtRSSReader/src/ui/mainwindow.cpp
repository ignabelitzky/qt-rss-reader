#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QHeaderView>
#include <QSignalBlocker>
#include "dialogs/addfeeddialog.h"
#include "src/delegates/htmldelegate.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    resize(1100, 760);
    ui->verticalLayout->setStretch(1, 1);
    ui->verticalLayout->setStretch(3, 2);
    setWindowTitle("Qt RSS Reader");

    ui->searchLineEdit->setAlignment(Qt::AlignLeft);
    ui->searchLineEdit->setPlaceholderText(tr("Search feeds…"));
    ui->addFeedAction->setShortcut(QKeySequence(tr("Ctrl+N")));
    ui->exitAction->setShortcut(QKeySequence::Quit);

    m_searchTimer = new QTimer(this);
    m_searchTimer->setInterval(150);
    m_searchTimer->setSingleShot(true);

    HtmlDelegate *delegate = new HtmlDelegate(this);
    ui->rssTableView->setItemDelegate(delegate);

    m_feedModel = new FeedTableModel(&m_repo, this);
    m_fetcher = new RssFetcher(this);
    m_rssModel = new RssModel(this);

    ui->feedTableView->setModel(m_feedModel);
    ui->feedTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->feedTableView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->feedTableView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    ui->feedTableView->hideColumn(Id);
    ui->feedTableView->verticalHeader()->hide();
    ui->feedTableView->setAlternatingRowColors(true);
    auto *feedHeader = ui->feedTableView->horizontalHeader();
    feedHeader->setSectionResizeMode(Name, QHeaderView::Stretch);
    feedHeader->setSectionResizeMode(Url, QHeaderView::Stretch);
    feedHeader->setSectionResizeMode(Enabled, QHeaderView::ResizeToContents);
    feedHeader->setSectionResizeMode(LastFetched, QHeaderView::ResizeToContents);

    ui->rssTableView->setModel(m_rssModel);
    ui->rssTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->rssTableView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->rssTableView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    ui->rssTableView->verticalHeader()->hide();
    ui->rssTableView->setAlternatingRowColors(true);
    ui->rssTableView->setWordWrap(true);
    auto *articleHeader = ui->rssTableView->horizontalHeader();
    articleHeader->setMinimumSectionSize(90);
    articleHeader->setSectionResizeMode(0, QHeaderView::Stretch);
    articleHeader->setSectionResizeMode(1, QHeaderView::Stretch);
    articleHeader->setSectionResizeMode(2, QHeaderView::Stretch);
    articleHeader->setSectionResizeMode(3, QHeaderView::Interactive);
    ui->rssTableView->setColumnWidth(3, 180);
    ui->removeButton->setEnabled(false);
    ui->statusbar->showMessage(tr("Add or select a feed to read articles."));

    setupConnections();
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::onRefresh()
{
    m_searchTimer->stop();
    {
        const QSignalBlocker blocker(ui->searchLineEdit);
        ui->searchLineEdit->clear();
    }
    m_feedModel->setSearchTerm({});
    m_feedModel->load();
    onFeedSelected(ui->feedTableView->currentIndex(), {});
    ui->searchLineEdit->setFocus();
}

void MainWindow::onAddFeed()
{
    AddFeedDialog dialog(this);

    if (dialog.exec() == QDialog::Accepted)
    {
        Feed feed = dialog.getFeed();

        if (feed.url.isEmpty())
            return;

        if (!m_feedModel->addFeed(feed))
            QMessageBox::warning(this, tr("Add Feed"), tr("The feed could not be saved."));
    }
}

void MainWindow::onRemoveFeed()
{
    QModelIndex index = ui->feedTableView->currentIndex();

    if (!index.isValid())
    {
        QMessageBox::warning(this, "Remove Feed", "No feed selected.");
        return;
    }

    int row = index.row();
    auto reply = QMessageBox::question(
        this,
        "Remove Feed",
        "Are you sure you want to remove the selected feed?",
        QMessageBox::Yes | QMessageBox::No
        );

    if (reply != QMessageBox::Yes)
        return;

    if (!m_feedModel->removeFeed(row))
        QMessageBox::warning(this, tr("Remove Feed"), tr("The feed could not be removed."));
}

void MainWindow::onFeedSelected(const QModelIndex& current, const QModelIndex& previous)
{
    Q_UNUSED(previous);
    ui->removeButton->setEnabled(current.isValid());
    m_currentFeedId = -1;
    m_rssModel->setItems({});
    if (!current.isValid())
    {
        ui->statusbar->showMessage(tr("Add or select a feed to read articles."));
        return;
    }

    Feed feed = m_feedModel->feedAt(current.row());

    if (!feed.enabled || feed.url.isEmpty())
    {
        ui->statusbar->showMessage(tr("This feed is disabled or has no URL."));
        return;
    }

    m_currentFeedId = feed.id;

    ui->statusbar->showMessage(tr("Loading %1…").arg(feed.name));
    m_fetcher->fetch(feed.id, QUrl(feed.url));
}

void MainWindow::onContactActionTriggered()
{
    QMessageBox msgBox(this);
    msgBox.setWindowTitle("Contact");

    msgBox.setTextFormat(Qt::RichText);
    msgBox.setTextInteractionFlags(Qt::TextBrowserInteraction);

    msgBox.setText(
        "<h3>Qt RSS Reader</h3>"
        "<p>A simple desktop RSS reader built with Qt.</p>"
        "<p><b>Author:</b> Ignacio Belitzky</p>"
        "<p><b>GitHub:</b> "
        "<a href='https://github.com/ignabelitzky/qt-rss-reader'>"
        "Project Repository</a></p>"
    );

    msgBox.setStandardButtons(QMessageBox::Ok);

    msgBox.exec();
}

void MainWindow::setupConnections()
{
    connect(ui->rssTableView->horizontalHeader(), &QHeaderView::sectionResized,
            ui->rssTableView, &QTableView::resizeRowsToContents);

    // Resets invalidate row indexes. Restore by database ID without refetching.
    connect(m_feedModel, &QAbstractItemModel::modelAboutToBeReset, this, [this]() {
        const auto index = ui->feedTableView->currentIndex();
        m_selectedFeedId = index.isValid() ? m_feedModel->feedAt(index.row()).id : -1;
    });
    connect(m_feedModel, &QAbstractItemModel::modelReset, this, [this]() {
        auto *selection = ui->feedTableView->selectionModel();
        const QSignalBlocker blocker(selection);
        for (int row = 0; row < m_feedModel->rowCount(); ++row)
        {
            if (m_feedModel->feedAt(row).id == m_selectedFeedId)
            {
                selection->setCurrentIndex(m_feedModel->index(row, 0),
                    QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                ui->removeButton->setEnabled(true);
                return;
            }
        }
        onFeedSelected({}, {});
    });
    connect(m_feedModel, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &first, const QModelIndex &last) {
                const auto current = ui->feedTableView->currentIndex();
                if (current.row() == first.row() && first.column() <= Enabled && last.column() >= Url)
                    onFeedSelected(current, {});
            });

    connect(ui->refreshButton, &QPushButton::clicked, this, &MainWindow::onRefresh);
    connect(ui->addButton, &QPushButton::clicked, this, &MainWindow::onAddFeed);
    connect(ui->removeButton, &QPushButton::clicked, this, &MainWindow::onRemoveFeed);

    connect(ui->feedTableView->selectionModel(),
            &QItemSelectionModel::currentRowChanged,
            this, &MainWindow::onFeedSelected);

    connect(m_fetcher, &RssFetcher::feedReady,
            this, [this](int feedId, const QVector<RssItem>& items) {

                if (feedId != m_currentFeedId)
                    return;

                m_rssModel->setItems(items);
                ui->rssTableView->resizeRowsToContents();

                ui->statusbar->showMessage(items.size() == 1 ? tr("1 article loaded.")
                    : tr("%1 articles loaded.").arg(items.size()));
                Feed feed = m_repo.getById(feedId);
                feed.lastFetched = QDateTime::currentDateTime();
                m_repo.update(feed);

                m_feedModel->load();
            });

    connect(m_fetcher, &RssFetcher::errorOcurred,
            this, [this](int feedId, const QString& err) {
                if (feedId == m_currentFeedId)
                    ui->statusbar->showMessage(tr("Could not load feed: %1").arg(err));
            });

    connect(ui->rssTableView, &QTableView::doubleClicked,
            this, [this](const QModelIndex& index) {
                if (!index.isValid())
                    return;

                const RssItem& item = m_rssModel->itemAt(index.row());
                const QUrl url(item.link());
                if (url.isValid() && (url.scheme() == "http" || url.scheme() == "https"))
                    QDesktopServices::openUrl(url);
            });

    connect(m_searchTimer, &QTimer::timeout,
            this, [this]() {
                const QString searchTerm = ui->searchLineEdit->text();
                m_feedModel->setSearchTerm(searchTerm);
            });

    connect(ui->searchLineEdit, &QLineEdit::textChanged, m_searchTimer, qOverload<>(&QTimer::start));

    connect(ui->addFeedAction, &QAction::triggered, this, &MainWindow::onAddFeed);
    connect(ui->exitAction, &QAction::triggered, this, &QApplication::quit);
    connect(ui->contactAction, &QAction::triggered, this, &MainWindow::onContactActionTriggered);
}
