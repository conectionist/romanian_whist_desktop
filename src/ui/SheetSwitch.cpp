#include "SheetSwitch.h"

#include "paint/Fonts.h"
#include "paint/Paths.h"

#include <QBoxLayout>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{

constexpr int labelPixels = 17;
constexpr int paddingX = 22;
constexpr int paddingY = 6;

// The pill's gold edge, and the gap between it and the chosen option inside.
constexpr qreal edge = 1.0;
constexpr int inset = 3;

QFont labelFont()
{
    QFont font = fonts::body();
    font.setPixelSize(labelPixels);
    font.setWeight(QFont::Medium);
    return font;
}

}

// ---- SheetSwitchOption ----

SheetSwitchOption::SheetSwitchOption(const QString& text, QWidget* parent)
    : LitButton(text, parent), colours(Theme::dark().table)
{
    setCheckable(true);
    setAutoExclusive(true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void SheetSwitchOption::setColours(const Theme::TablePalette& palette)
{
    colours = palette;
    update();
}

QSize SheetSwitchOption::sizeHint() const
{
    const QFontMetricsF metrics(labelFont());

    return QSize(static_cast<int>(std::ceil(metrics.horizontalAdvance(text()) + 2 * paddingX)),
                 static_cast<int>(std::ceil(metrics.lineSpacing() + 2 * paddingY)));
}

QSize SheetSwitchOption::minimumSizeHint() const
{
    return sizeHint();
}

void SheetSwitchOption::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF box(rect());
    const qreal radius = box.height() / 2.0;

    QColor label = colours.muted;

    if(isChecked())
    {
        QLinearGradient green(box.topLeft(), box.bottomLeft());
        green.setColorAt(0.0, colours.buttonTop);
        green.setColorAt(1.0, colours.buttonBottom);
        painter.fillPath(paths::rounded(box, radius), green);

        const QRectF inner = box.adjusted(edge, edge, -edge, -edge);
        painter.fillPath(paths::roundedBand(box, radius, inner, radius - edge),
                         isLit() ? colours.goldBright : colours.gold);

        label = colours.cream;
    }

    if(isLit())
        label = colours.goldBright;

    const QFont font = labelFont();
    const QFontMetricsF metrics(font);
    const qreal line = metrics.lineSpacing();

    painter.setFont(font);
    painter.setPen(label);
    painter.drawText(QPointF((box.width() - metrics.horizontalAdvance(text())) / 2.0,
                             fonts::baselineIn(metrics, (box.height() - line) / 2.0, line)),
                     text());
}

// ---- SheetSwitch ----

SheetSwitch::SheetSwitch(const QStringList& choices, QWidget* parent)
    : QWidget(parent), colours(Theme::dark().table)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    QHBoxLayout* row = new QHBoxLayout(this);
    row->setContentsMargins(inset, inset, inset, inset);
    row->setSpacing(0);

    for(const QString& choice : choices)
    {
        SheetSwitchOption* option = new SheetSwitchOption(choice, this);
        const int index = static_cast<int>(options.size());

        option->installEventFilter(this);
        row->addWidget(option);
        options.push_back(option);

        connect(option, &QPushButton::clicked, this, [this, index] { setCurrent(index); });
    }

    if(!options.empty())
        options.front()->setChecked(true);
}

SheetSwitchOption* SheetSwitch::option(int index) const
{
    if(index < 0 || std::cmp_greater_equal(index, options.size()))
        return nullptr;

    return options[static_cast<std::size_t>(index)];
}

void SheetSwitch::setCurrent(int index)
{
    SheetSwitchOption* target = option(index);

    if(target == nullptr)
        return;

    target->setChecked(true);

    if(index == chosen)
        return;

    chosen = index;
    emit currentChanged(index);
}

void SheetSwitch::setColours(const Theme::TablePalette& palette)
{
    colours = palette;

    for(SheetSwitchOption* option : options)
        option->setColours(palette);

    update();
}

void SheetSwitch::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF box(rect());
    const qreal radius = box.height() / 2.0;
    const QRectF inner = box.adjusted(edge, edge, -edge, -edge);

    painter.fillPath(paths::rounded(box, radius), colours.panelBottom);
    painter.fillPath(paths::roundedBand(box, radius, inner, radius - edge), colours.buttonBorder);
}

bool SheetSwitch::eventFilter(QObject* watched, QEvent* event)
{
    // Left and Right choose the neighbouring option and take the keyboard there, as
    // arrows move along a row of tabs.
    if(event->type() == QEvent::KeyPress)
    {
        const int key = static_cast<QKeyEvent*>(event)->key();
        int step = 0;

        if(key == Qt::Key_Left)
            step = -1;
        else if(key == Qt::Key_Right)
            step = 1;

        const auto at = std::ranges::find(options, watched);

        if(step != 0 && at != options.end())
        {
            const int next = static_cast<int>(at - options.begin()) + step;

            if(SheetSwitchOption* target = option(next))
            {
                setCurrent(next);
                target->setFocus(Qt::TabFocusReason);
            }

            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}
