#pragma once
//
// ArrowComboBox — a QComboBox that always paints an accent-coloured down-arrow
// on the right edge.
//
// Our global QSS styles QComboBox::drop-down (border:none; width:20px), which
// makes Qt's style stop drawing its native arrow and leaves no replacement, so
// a plain combo looks like an ordinary field. This subclass repaints a small
// triangle in the drop-down zone so the control visibly reads as a dropdown.
//
// No Q_OBJECT: it adds no signals/slots/properties, only overrides paintEvent,
// so it needs no moc. Inherited QComboBox signals (currentIndexChanged, …) work
// as usual.
//
#include <QComboBox>
#include <QPainter>
#include <QPolygonF>
#include <QAbstractItemView>
#include <QStyledItemDelegate>
#include "Theme.h"

// Paints combo-popup items ourselves so the highlighted / hovered item is always
// clearly marked (the app-wide "QComboBox QAbstractItemView" QSS and the view's
// own stylesheet aren't reliably honored by the Fusion combo popup delegate).
class ComboItemDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *p, const QStyleOptionViewItem &opt,
               const QModelIndex &index) const override
    {
        const bool highlighted =
            (opt.state & QStyle::State_Selected) || (opt.state & QStyle::State_MouseOver);
        if (!highlighted) {
            QStyledItemDelegate::paint(p, opt, index);  // normal item look
            return;
        }
        // Match the tree-view selection: darker body + lighter edge, white text.
        p->save();
        p->fillRect(opt.rect, Theme::treeSelBody());
        p->setPen(QPen(Theme::treeSelEdge(), 1));
        p->drawRect(QRectF(opt.rect).adjusted(0.5, 0.5, -0.5, -0.5));
        p->setPen(Qt::white);
        p->drawText(opt.rect.adjusted(8, 0, -8, 0),
                    Qt::AlignVCenter | Qt::AlignLeft,
                    index.data(Qt::DisplayRole).toString());
        p->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(opt, index);
        s.setHeight(qMax(s.height(), 24));
        return s;
    }
};

class ArrowComboBox : public QComboBox
{
public:
    explicit ArrowComboBox(QWidget *parent = nullptr) : QComboBox(parent)
    {
        setItemDelegate(new ComboItemDelegate(this));
    }

    void showPopup() override
    {
        // The item under the mouse must report State_MouseOver for the delegate to
        // highlight it on hover.
        if (QAbstractItemView *v = view()) {
            v->setMouseTracking(true);
            if (v->viewport()) v->viewport()->setMouseTracking(true);
        }
        QComboBox::showPopup();
    }

protected:
    void paintEvent(QPaintEvent *e) override
    {
        QComboBox::paintEvent(e);   // frame, current text, (blank) drop-down

        // Drop-down zone width matches Theme's "QComboBox::drop-down { width:20px }".
        constexpr int   zoneW = 20;
        constexpr qreal aw    = 9.0;   // arrow width
        constexpr qreal ah    = 5.0;   // arrow height

        const qreal cx = width() - zoneW / 2.0;
        const qreal cy = height() / 2.0;

        QPolygonF tri;
        tri << QPointF(cx - aw / 2.0, cy - ah / 2.0)
            << QPointF(cx + aw / 2.0, cy - ah / 2.0)
            << QPointF(cx,            cy + ah / 2.0);

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(isEnabled() ? Theme::accentColor() : Theme::subtleText());
        p.drawPolygon(tri);
    }
};
