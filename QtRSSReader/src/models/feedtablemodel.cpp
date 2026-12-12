#include "feedtablemodel.h"

FeedTableModel::FeedTableModel(FeedRepository* repo, QObject *parent)
    : QAbstractTableModel{parent}
    , m_repo(repo)
{
    load();
}

int FeedTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_feeds.size();
}

int FeedTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant FeedTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || !checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};

    const Feed& feed = m_feeds.at(index.row());

    if (role == Qt::DisplayRole)
    {
        switch (index.column())
        {
        case Id:
            return feed.id;
        case Name:
            return feed.name;
        case Url:
            return feed.url;
        case Enabled:
            return feed.enabled ? "Yes" : "No";
        case LastFetched:
            return feed.lastFetched.isValid()
                       ? feed.lastFetched.toString()
                       : "Never";
        }
    }

    if (role == Qt::EditRole)
    {
        switch (index.column())
        {
        case Name:
            return feed.name;
        case Url:
            return feed.url;
        case Enabled:
            return feed.enabled;
        case LastFetched:
            return feed.lastFetched;
        }
    }

    return {};
}

QVariant FeedTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};

    if (orientation == Qt::Horizontal)
    {
        switch (section)
        {
        case Id:
            return "ID";
        case Name:
            return "Name";
        case Url:
            return "URL";
        case Enabled:
            return "Enabled";
        case LastFetched:
            return "Last Fetched";
        }
    }

    return {};
}

Qt::ItemFlags FeedTableModel::flags(const QModelIndex& index) const
{
    if (!index.isValid() || !checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return Qt::NoItemFlags;
    }

    Qt::ItemFlags flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled;

    // Editable columns
    if (index.column() == Name ||
        index.column() == Url ||
        index.column() == Enabled)
    {
        flags |= Qt::ItemIsEditable;
    }

    return flags;
}

bool FeedTableModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (!index.isValid() || !checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid) || role != Qt::EditRole)
    {
        return false;
    }

    Feed feed = m_feeds.at(index.row());

    switch (index.column())
    {
    case Name:
        feed.name = value.toString();
        break;
    case Url:
        feed.url = value.toString();
        break;
    case Enabled:
        feed.enabled = value.toBool();
        break;
    default:
        return false;
    }

    if (!m_repo->update(feed))
    {
        return false;
    }

    m_feeds[index.row()] = feed;
    emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
    return true;
}

void FeedTableModel::setSearchTerm(const QString &searchTerm)
{
    QString normalized = searchTerm.trimmed();

    if (m_searchTerm == normalized)
        return;

    m_searchTerm = normalized;
    load();
}

void FeedTableModel::load()
{
    beginResetModel();
    m_feeds.clear();
    if (m_repo)
    {
        m_feeds = m_repo->getAllBySearchTerm(m_searchTerm);
    }
    endResetModel();
}

bool FeedTableModel::addFeed(const Feed& feed)
{
    if (!m_repo || !m_repo->add(feed))
        return false;

    // The repository sorts and filters rows; insertion may change every index.
    load();
    return true;
}

bool FeedTableModel::removeFeed(int row)
{
    if (row < 0 || row >= m_feeds.size() || !m_repo || !m_repo->remove(m_feeds.at(row).id))
        return false;

    beginRemoveRows(QModelIndex(), row, row);
    m_feeds.removeAt(row);
    endRemoveRows();
    return true;
}

const Feed& FeedTableModel::feedAt(int row) const
{
    return m_feeds.at(row);
}
