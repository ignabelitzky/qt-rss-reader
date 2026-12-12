#include "htmldelegate.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QTextCursor>

namespace {
constexpr int CellPadding = 6;
constexpr int MaximumPreviewHeight = 160;

// Feed content must not load external images while a table cell is painted.
class PreviewDocument : public QTextDocument
{
protected:
    QVariant loadResource(int, const QUrl &) override { return {}; }
};

void prepareDocument(QTextDocument &document, const QStyleOptionViewItem &option,
                     const QModelIndex &index, int width)
{
    document.setDefaultFont(option.font);
    document.setDocumentMargin(0);
    if (index.column() == 1)
        document.setHtml(index.data().toString());
    else
        document.setPlainText(index.data().toString());

    // Inline feed colors can be unreadable on either the theme or selection.
    QTextCursor cursor(&document);
    cursor.select(QTextCursor::Document);
    QTextCharFormat format;
    const auto role = option.state & QStyle::State_Selected
        ? QPalette::HighlightedText : QPalette::Text;
    format.setForeground(option.palette.brush(role));
    format.setBackground(Qt::transparent);
    cursor.mergeCharFormat(format);
    document.setTextWidth(qMax(1, width - 2 * CellPadding));
}
}

HtmlDelegate::HtmlDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void HtmlDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                         const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    PreviewDocument document;
    prepareDocument(document, opt, index, opt.rect.width());
    opt.text.clear();
    const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    const QRect content = opt.rect.adjusted(CellPadding, CellPadding,
                                            -CellPadding, -CellPadding);
    painter->save();
    painter->setClipRect(content);
    painter->translate(content.topLeft());
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette = opt.palette;
    context.clip = QRectF(QPointF(0, 0), content.size());
    document.documentLayout()->draw(painter, context);
    painter->restore();
}

QSize HtmlDelegate::sizeHint(const QStyleOptionViewItem &option,
                            const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    PreviewDocument document;
    const int width = qMax(1, opt.rect.width());
    prepareDocument(document, opt, index, width);
    const int height = qCeil(document.size().height()) + 2 * CellPadding;
    return QSize(width, qBound(opt.fontMetrics.height() + 2 * CellPadding,
                              height, MaximumPreviewHeight));
}
