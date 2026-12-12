#include "rssparser.h"
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace {
QString readText(QXmlStreamReader &xml, bool atom)
{
    if (!atom || xml.attributes().value("type") != "xhtml")
        return xml.readElementText(QXmlStreamReader::IncludeChildElements);

    // Preserve paragraph and inline markup in Atom XHTML content.
    QString result;
    QXmlStreamWriter writer(&result);
    int depth = 1;
    while (!xml.atEnd() && depth > 0)
    {
        xml.readNext();
        if (xml.isStartElement())
            ++depth;
        else if (xml.isEndElement())
            --depth;
        if (depth > 0)
            writer.writeCurrentToken(xml);
    }
    return result;
}
}

QVector<RssItem> RssParser::parse(const QByteArray& data, QString *error)
{
    if (error)
        error->clear();
    QVector<RssItem> items;
    QXmlStreamReader xml(data);
    if (xml.readNextStartElement())
    {
        const auto root = xml.name();
        if (root != "rss" && root != "feed" && root != "RDF")
            xml.raiseError(QStringLiteral("The response is not an RSS or Atom feed."));
    }

    while (!xml.atEnd())
    {
        xml.readNext();
        if (!xml.isStartElement() || (xml.name() != "item" && xml.name() != "entry"))
            continue;

        const bool atom = xml.name() == "entry";
        RssItem item;
        QString summary;
        QString content;
        QDateTime updated;
        while (xml.readNextStartElement())
        {
            const auto name = xml.name();
            if (name == "title")
                item.setTitle(xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed());
            else if (name == "link")
            {
                if (atom)
                {
                    const auto rel = xml.attributes().value("rel");
                    if (rel.isEmpty() || rel == "alternate")
                        item.setLink(xml.attributes().value("href").toString().trimmed());
                    xml.skipCurrentElement();
                }
                else
                    item.setLink(xml.readElementText().trimmed());
            }
            else if (name == "description" || (atom && name == "summary"))
                summary = readText(xml, atom);
            else if ((atom && name == "content") ||
                     (name == "encoded" && xml.namespaceUri() == "http://purl.org/rss/1.0/modules/content/"))
                content = readText(xml, atom);
            else if (name == "pubDate" || (atom && name == "published"))
                item.setPubDate(parseDate(xml.readElementText().trimmed()));
            else if (atom && name == "updated")
                updated = parseDate(xml.readElementText().trimmed());
            else
                xml.skipCurrentElement();
        }
        item.setDescription(content.isEmpty() ? summary : content);
        if (!item.pubDate().isValid())
            item.setPubDate(updated);
        if (item.isValid())
            items.append(item);
    }

    if (xml.hasError())
    {
        if (error)
            *error = xml.errorString();
        return {};
    }
    return items;
}

QDateTime RssParser::parseDate(const QString& dateString)
{
    QDateTime date = QDateTime::fromString(dateString, Qt::RFC2822Date);
    if (!date.isValid())
        date = QDateTime::fromString(dateString, Qt::ISODate);
    if (!date.isValid())
        date = QDateTime::fromString(dateString, "ddd, dd MMM yyyy HH:mm:ss t");
    return date;
}
