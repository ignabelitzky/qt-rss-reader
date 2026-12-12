#include "rssfetcher.h"
#include "rssparser.h"
#include <QNetworkReply>
#include <QNetworkRequest>

RssFetcher::RssFetcher(QObject *parent)
    : QObject{parent}
{
    connect(&m_manager, &QNetworkAccessManager::finished,
            this, &RssFetcher::onReplyFinished);
}

void RssFetcher::fetch(int feedId, const QUrl& url)
{
    if (m_reply)
    {
        auto previous = m_reply;
        m_reply.clear();
        previous->abort();
    }
    if (!url.isValid() || url.host().isEmpty()
        || (url.scheme() != "http" && url.scheme() != "https"))
    {
        emit errorOcurred(feedId, "Invalid URL");
        return;
    }

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "QtRSSReader/1.0");

    request.setTransferTimeout(30000);
    QNetworkReply* reply = m_manager.get(request);
    m_reply = reply;
    reply->setProperty("feedId", feedId);
}

void RssFetcher::onReplyFinished(QNetworkReply* reply)
{
    if (reply != m_reply)
    {
        reply->deleteLater();
        return;
    }
    m_reply.clear();
    int feedId = reply->property("feedId").toInt();

    if (reply->error() != QNetworkReply::NoError)
    {
        emit errorOcurred(feedId, reply->errorString());
        reply->deleteLater();
        return;
    }

    const QByteArray data = reply->readAll();
    QString error;
    const QVector<RssItem> items = RssParser::parse(data, &error);
    if (error.isEmpty())
        emit feedReady(feedId, items);
    else
        emit errorOcurred(feedId, error);

    reply->deleteLater();
}
