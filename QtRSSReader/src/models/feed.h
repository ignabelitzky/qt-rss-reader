#pragma once

#include <QString>
#include <QDateTime>

struct Feed {
    int id = -1;
    QString url;
    QString name;
    bool enabled = true;
    QDateTime lastFetched;
};
