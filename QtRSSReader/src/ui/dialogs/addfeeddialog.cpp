#include "addfeeddialog.h"
#include "ui_addfeeddialog.h"
#include <QMessageBox>
#include <QUrl>

AddFeedDialog::AddFeedDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::AddFeedDialog)
{
    ui->setupUi(this);
    setWindowTitle("Add Feed");

    ui->enabledCheckBox->setChecked(true);

    ui->nameLineEdit->setAlignment(Qt::AlignLeft);
    ui->urlLineEdit->setAlignment(Qt::AlignLeft);
}

Feed AddFeedDialog::getFeed() const
{
    Feed feed;
    feed.url = ui->urlLineEdit->text().trimmed();
    feed.name = ui->nameLineEdit->text().trimmed();
    feed.enabled = ui->enabledCheckBox->isChecked();
    return feed;
}

AddFeedDialog::~AddFeedDialog()
{
    delete ui;
}

void AddFeedDialog::accept()
{
    const Feed feed = getFeed();
    const QUrl url(feed.url);
    if (!url.isValid() || url.host().isEmpty()
        || (url.scheme() != "http" && url.scheme() != "https"))
    {
        QMessageBox::warning(this, tr("Invalid feed URL"),
                             tr("Enter a valid HTTP or HTTPS feed URL."));
        ui->urlLineEdit->setFocus();
        return;
    }
    if (feed.name.isEmpty())
        ui->nameLineEdit->setText(url.host());
    QDialog::accept();
}
