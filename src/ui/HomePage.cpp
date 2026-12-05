#include "ui/HomePage.h"

#include "core/ToolRegistry.h"
#include "ui/IconFactory.h"
#include "ui/SmoothScrollArea.h"
#include "ui/ToolCard.h"
#include "core/AnimProbe.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLinearGradient>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSettings>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <functional>

namespace {

constexpr int kHomeOrderVersion = 2;

QColor toneForCategory(const QString &category)
{
    if (category == QStringLiteral("文本"))
        return QColor(QStringLiteral("#8ab4f8"));
    if (category == QStringLiteral("编码"))
        return QColor(QStringLiteral("#b49cff"));
    if (category == QStringLiteral("时间"))
        return QColor(QStringLiteral("#6fd3e8"));
    if (category == QStringLiteral("开发"))
        return QColor(QStringLiteral("#7f9cf5"));
    if (category == QStringLiteral("文件"))
        return QColor(QStringLiteral("#9aafc7"));
    if (category == QStringLiteral("效率"))
        return QColor(QStringLiteral("#e3a6c8"));
    if (category == QStringLiteral("硬件"))
        return QColor(QStringLiteral("#4cc2ff"));
    if (category == QStringLiteral("网络"))
        return QColor(QStringLiteral("#9ab8ff"));
    return QColor(QStringLiteral("#8ab4f8"));
}

void repolish(QWidget *widget)
{
    if (!widget)
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

class DragPlaceholder : public QFrame {
public:
    using QFrame::QFrame;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF card = QRectF(rect()).adjusted(3.5, 3.5, -3.5, -3.5);
        const qreal radius = 12.5;

        // Soft elevation so the empty slot reads as a floating surface.
        for (int i = 4; i >= 1; --i) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(54, 122, 190, 7));
            painter.drawRoundedRect(
                card.adjusted(-i * 0.7, 4.0 - i * 0.3, i * 0.7, 4.0 + i * 0.7),
                radius + i, radius + i);
        }

        QLinearGradient fill(card.topLeft(), card.bottomLeft());
        fill.setColorAt(0.0, QColor(127, 178, 240, 30));
        fill.setColorAt(1.0, QColor(127, 178, 240, 7));
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(card, radius, radius);

        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(127, 178, 240, 20), 3.6));
        painter.drawRoundedRect(card.adjusted(0.7, 0.7, -0.7, -0.7),
                               radius, radius);
        painter.setPen(QPen(QColor(127, 178, 240, 96), 1.15));
        painter.drawRoundedRect(card, radius, radius);

        QPen dash(QColor(127, 178, 240, 68), 1.1, Qt::CustomDashLine);
        dash.setDashPattern({2.6, 4.2});
        dash.setCapStyle(Qt::RoundCap);
        painter.setPen(dash);
        painter.drawRoundedRect(card.adjusted(5.5, 5.5, -5.5, -5.5),
                                radius - 3.0, radius - 3.0);

        painter.save();
        QPainterPath clip;
        clip.addRoundedRect(card, radius, radius);
        painter.setClipPath(clip);
        painter.setPen(QPen(QColor(255, 255, 255, 20), 1.0));
        painter.drawLine(QPointF(card.left() + 16, card.top() + 1.2),
                         QPointF(card.right() - 16, card.top() + 1.2));
        painter.restore();
    }
};

class HeroPanel : public QWidget {
public:
    explicit HeroPanel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(300, 122);

        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(10, 0, 0, 9);
        layout->setSpacing(18);
        layout->setAlignment(Qt::AlignBottom | Qt::AlignRight);
        layout->addStretch(1);

        auto addStat = [this, layout](QLabel **valueLabel, const QString &unit) {
            auto *box = new QVBoxLayout;
            box->setContentsMargins(0, 0, 0, 0);
            box->setSpacing(3);
            auto *value = new QLabel(QStringLiteral("0"), this);
            value->setObjectName(QStringLiteral("HomeStatValue"));
            value->setAlignment(Qt::AlignRight);
            auto *label = new QLabel(unit, this);
            label->setObjectName(QStringLiteral("HomeStatLabel"));
            label->setAlignment(Qt::AlignRight);
            box->addWidget(value);
            box->addWidget(label);
            layout->addLayout(box);
            *valueLabel = value;
        };

        addStat(&m_tools, QStringLiteral("TOOLS"));
        addStat(&m_groups, QStringLiteral("GROUPS"));
        addStat(&m_recent, QStringLiteral("RECENT"));
    }

    void setStats(int tools, int groups, int recent)
    {
        m_tools->setText(QString::number(tools));
        m_groups->setText(QString::number(groups));
        m_recent->setText(QString::number(recent).rightJustified(2, QLatin1Char('0')));
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPointF center(width() - 49.0, 59.0);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(255, 255, 255, 16), 1));
        painter.drawEllipse(center, 78, 78);
        painter.setPen(QPen(QColor(138, 180, 248, 28), 1));
        painter.drawEllipse(center, 52, 52);

        QRadialGradient glow(center + QPointF(-7, -7), 43);
        glow.setColorAt(0.0, QColor(138, 180, 248, 42));
        glow.setColorAt(0.55, QColor(138, 180, 248, 8));
        glow.setColorAt(1.0, QColor(138, 180, 248, 0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(glow);
        painter.drawEllipse(center + QPointF(-7, -7), 43, 43);

        const QPixmap icon(QStringLiteral(":/icon.png"));
        if (!icon.isNull()) {
            painter.setOpacity(0.16);
            const QPixmap scaled = icon.scaled(82, 82, Qt::KeepAspectRatio,
                                               Qt::SmoothTransformation);
            painter.drawPixmap(center.x() - scaled.width() / 2,
                               center.y() - scaled.height() / 2 - 3, scaled);
            painter.setOpacity(1.0);
        }
    }

private:
    QLabel *m_tools = nullptr;
    QLabel *m_groups = nullptr;
    QLabel *m_recent = nullptr;
};

class RecentChip : public QFrame {
public:
    RecentChip(const ToolInfo &info, QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("HomeRecentChip"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFixedHeight(48);
        setMinimumWidth(162);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);

        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(9, 0, 10, 0);
        layout->setSpacing(8);

        const QColor tone = toneForCategory(info.category);
        auto *glyph = new QLabel(this);
        glyph->setObjectName(QStringLiteral("HomeRecentGlyph"));
        glyph->setAlignment(Qt::AlignCenter);
        glyph->setFixedSize(28, 28);
        glyph->setPixmap(IconFactory::pixmap(
            info.icon.isEmpty() ? QStringLiteral("grid") : info.icon,
            tone.lighter(112), 14, devicePixelRatioF()));
        glyph->setStyleSheet(
            QStringLiteral("background: rgba(%1,%2,%3,0.12); border-radius: 7px;")
                .arg(tone.red()).arg(tone.green()).arg(tone.blue()));
        glyph->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *texts = new QVBoxLayout;
        texts->setContentsMargins(0, 0, 0, 0);
        texts->setSpacing(1);
        auto *name = new QLabel(info.name, this);
        name->setObjectName(QStringLiteral("HomeRecentName"));
        auto *category = new QLabel(info.category, this);
        category->setObjectName(QStringLiteral("HomeRecentCategory"));
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        category->setAttribute(Qt::WA_TransparentForMouseEvents);
        texts->addWidget(name);
        texts->addWidget(category);

        layout->addWidget(glyph);
        layout->addLayout(texts);
    }

    std::function<void()> clicked;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            if (clicked)
                clicked();
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }
};

class HomeHintCard : public QFrame {
public:
    HomeHintCard(const QString &icon, const QString &title, const QString &desc,
                 const QString &key, bool clickable, QWidget *parent = nullptr)
        : QFrame(parent)
        , m_clickable(clickable)
    {
        setObjectName(QStringLiteral("HomeHintCard"));
        setAttribute(Qt::WA_StyledBackground, true);
        setMinimumHeight(124);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        if (clickable)
            setCursor(Qt::PointingHandCursor);

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 11, 12, 10);
        layout->setSpacing(0);

        auto *iconLabel = new QLabel(this);
        iconLabel->setObjectName(QStringLiteral("HomeHintIcon"));
        iconLabel->setFixedSize(28, 28);
        iconLabel->setAlignment(Qt::AlignCenter);
        iconLabel->setPixmap(IconFactory::pixmap(icon, QColor(QStringLiteral("#8ab4f8")),
                                                15, devicePixelRatioF()));
        layout->addWidget(iconLabel);
        layout->addSpacing(7);

        auto *titleLabel = new QLabel(title, this);
        titleLabel->setObjectName(QStringLiteral("HomeHintTitle"));
        layout->addWidget(titleLabel);

        auto *descLabel = new QLabel(desc, this);
        descLabel->setObjectName(QStringLiteral("HomeHintDesc"));
        descLabel->setWordWrap(true);
        descLabel->setMinimumHeight(26);
        layout->addWidget(descLabel);
        layout->addStretch(1);

        auto *keyLabel = new QLabel(key, this);
        keyLabel->setObjectName(QStringLiteral("HomeHintKey"));
        keyLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        layout->addWidget(keyLabel);

        for (QLabel *label : {iconLabel, titleLabel, descLabel, keyLabel})
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    std::function<void()> clicked;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (m_clickable && event->button() == Qt::LeftButton
            && rect().contains(event->position().toPoint())) {
            if (clicked)
                clicked();
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }

private:
    bool m_clickable = false;
};

HomePage::HomePage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("HomeWindow"));
    setAttribute(Qt::WA_StyledBackground, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    buildUi();
    loadSettings();
    applyCardOrder();

    for (ToolCard *card : m_cards)
        card->setFavorite(m_favorites.contains(card->toolId()));

    rebuildRecent();
    updateStats();
    rebuildGrid();
    updateViewButtons();

    QTimer::singleShot(0, this, [this] {
        relayoutItems(false);
    });
}

void HomePage::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_scroll = new SmoothScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("HomeScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(m_scroll, 1);

    m_content = new QWidget;
    m_content->setObjectName(QStringLiteral("HomeContent"));
    auto *content = new QVBoxLayout(m_content);
    content->setContentsMargins(24, 18, 24, 10);
    content->setSpacing(0);

    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(0, 0, 0, 12);
    searchRow->setSpacing(10);

    m_searchBox = new QFrame(m_content);
    m_searchBox->setObjectName(QStringLiteral("HomeSearchBox"));
    m_searchBox->setAttribute(Qt::WA_StyledBackground, true);
    m_searchBox->setFixedHeight(44);
    auto *searchLayout = new QHBoxLayout(m_searchBox);
    searchLayout->setContentsMargins(12, 0, 10, 0);
    searchLayout->setSpacing(8);

    auto *searchIcon = new QLabel(m_searchBox);
    searchIcon->setObjectName(QStringLiteral("HomeSearchIcon"));
    searchIcon->setFixedSize(15, 15);
    searchIcon->setPixmap(IconFactory::pixmap(QStringLiteral("search"),
                                              QColor(QStringLiteral("#6d7c76")),
                                              14, devicePixelRatioF()));
    m_search = new QLineEdit(m_searchBox);
    m_search->setObjectName(QStringLiteral("HomeSearch"));
    m_search->setPlaceholderText(QStringLiteral("搜索工具、分类或功能…"));
    m_search->setClearButtonEnabled(false);
    m_search->installEventFilter(this);
    auto *kbd = new QLabel(QStringLiteral("Ctrl K"), m_searchBox);
    kbd->setObjectName(QStringLiteral("HomeSearchKbd"));

    searchLayout->addWidget(searchIcon);
    searchLayout->addWidget(m_search, 1);
    searchLayout->addWidget(kbd);
    searchRow->addWidget(m_searchBox, 1);

    m_filterButton = new QToolButton(m_content);
    m_filterButton->setObjectName(QStringLiteral("HomeFilterButton"));
    m_filterButton->setIcon(IconFactory::icon(QStringLiteral("sliders"),
                                               QColor(QStringLiteral("#8d9b95")), 15));
    m_filterButton->setIconSize(QSize(15, 15));
    m_filterButton->setToolTip(QStringLiteral("筛选分类 / 收藏"));
    m_filterButton->setCursor(Qt::PointingHandCursor);
    m_filterButton->setFixedSize(40, 40);
    m_filterButton->setPopupMode(QToolButton::InstantPopup);
    searchRow->addWidget(m_filterButton);

    auto *viewFrame = new QFrame(m_content);
    viewFrame->setObjectName(QStringLiteral("HomeViewToggle"));
    viewFrame->setAttribute(Qt::WA_StyledBackground, true);
    auto *viewLayout = new QHBoxLayout(viewFrame);
    viewLayout->setContentsMargins(3, 3, 3, 3);
    viewLayout->setSpacing(2);
    m_gridButton = new QToolButton(viewFrame);
    m_gridButton->setObjectName(QStringLiteral("HomeViewButton"));
    m_gridButton->setIcon(IconFactory::icon(QStringLiteral("grid"),
                                             QColor(QStringLiteral("#8d9b95")), 15));
    m_gridButton->setIconSize(QSize(15, 15));
    m_gridButton->setCheckable(true);
    m_gridButton->setToolTip(QStringLiteral("网格视图"));
    m_gridButton->setCursor(Qt::PointingHandCursor);
    m_gridButton->setFixedSize(30, 30);
    m_listButton = new QToolButton(viewFrame);
    m_listButton->setObjectName(QStringLiteral("HomeViewButton"));
    m_listButton->setIcon(IconFactory::icon(QStringLiteral("list"),
                                             QColor(QStringLiteral("#8d9b95")), 15));
    m_listButton->setIconSize(QSize(15, 15));
    m_listButton->setCheckable(true);
    m_listButton->setToolTip(QStringLiteral("列表视图"));
    m_listButton->setCursor(Qt::PointingHandCursor);
    m_listButton->setFixedSize(30, 30);
    viewLayout->addWidget(m_gridButton);
    viewLayout->addWidget(m_listButton);
    searchRow->addWidget(viewFrame);
    content->addLayout(searchRow);

    auto *viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    viewGroup->addButton(m_gridButton);
    viewGroup->addButton(m_listButton);
    m_gridButton->setChecked(true);
    connect(m_listButton, &QToolButton::toggled, this, [this](bool checked) {
        if (!checked)
            return;
        m_listMode = true;
        updateViewButtons();
        rebuildGrid();
    });
    connect(m_gridButton, &QToolButton::toggled, this, [this](bool checked) {
        if (!checked)
            return;
        m_listMode = false;
        updateViewButtons();
        rebuildGrid();
    });

    m_recentSection = new QWidget(m_content);
    m_recentSection->setObjectName(QStringLiteral("HomeRecentSection"));
    auto *recentLayout = new QVBoxLayout(m_recentSection);
    recentLayout->setContentsMargins(0, 0, 0, 12);
    recentLayout->setSpacing(8);
    auto *recentLabel = new QLabel(QStringLiteral("最近使用"), m_recentSection);
    recentLabel->setObjectName(QStringLiteral("HomeSectionLabel"));
    m_recentLayout = new QHBoxLayout;
    m_recentLayout->setContentsMargins(0, 0, 0, 0);
    m_recentLayout->setSpacing(8);
    recentLayout->addWidget(recentLabel);
    recentLayout->addLayout(m_recentLayout);
    content->addWidget(m_recentSection);

    auto *toolsHead = new QHBoxLayout;
    toolsHead->setContentsMargins(0, 0, 0, 10);
    toolsHead->setSpacing(8);
    m_toolsTitle = new QLabel(QStringLiteral("全部工具"), m_content);
    m_toolsTitle->setObjectName(QStringLiteral("HomeToolsTitle"));
    m_countPill = new QLabel(QStringLiteral("10"), m_content);
    m_countPill->setObjectName(QStringLiteral("HomeCountPill"));
    auto *toolsHint = new QLabel(QStringLiteral("单击打开 · 星标收藏"), m_content);
    toolsHint->setObjectName(QStringLiteral("HomeToolsHint"));
    toolsHead->addWidget(m_toolsTitle);
    toolsHead->addWidget(m_countPill);
    toolsHead->addStretch(1);
    toolsHead->addWidget(toolsHint);
    content->addLayout(toolsHead);

    m_toolsHost = new QWidget(m_content);
    m_toolsHost->setObjectName(QStringLiteral("HomeToolsHost"));
    m_toolsHost->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_toolsHost->setAcceptDrops(true);
    m_toolsHost->installEventFilter(this);
    content->addWidget(m_toolsHost);

    m_dragPlaceholder = new DragPlaceholder(m_toolsHost);
    m_dragPlaceholder->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_dragPlaceholder->hide();

    m_dragTimer = new QTimer(this);
    m_dragTimer->setInterval(28);
    connect(m_dragTimer, &QTimer::timeout, this, &HomePage::updateDragSlot);

    m_empty = new QLabel(QStringLiteral("没有找到匹配的工具\n换个关键词或分类试试。"), m_content);
    m_empty->setObjectName(QStringLiteral("HomeEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setMinimumHeight(180);
    m_empty->hide();
    content->addWidget(m_empty);
    content->addStretch(1);

    for (const ToolInfo &info : ToolRegistry::instance().tools()) {
        auto *card = new ToolCard(info, m_toolsHost);
        connect(card, &ToolCard::activated, this, &HomePage::toolActivated);
        connect(card, &ToolCard::favoriteToggled, this,
                [this](const QString &id, bool favorite) {
                    if (favorite)
                        m_favorites.insert(id);
                    else
                        m_favorites.remove(id);
                    saveFavorites();
                    if (m_favoritesOnly)
                        rebuildGrid();
                });
        connect(card, &ToolCard::dragStarted, this, &HomePage::beginCardDrag);
        connect(card, &ToolCard::dragFinished, this, &HomePage::finishCardDrag);
        m_cards.append(card);
    }

    auto *commandHint = new HomeHintCard(
        QStringLiteral("command"), QStringLiteral("命令面板"),
        QStringLiteral("搜索工具、文件或运行命令，不用离开键盘。"),
        QStringLiteral("Ctrl K"), true, m_toolsHost);
    commandHint->clicked = [this] { emit commandPaletteRequested(); };
    m_hints.append(commandHint);

    auto *dragHint = new HomeHintCard(
        QStringLiteral("split-h"), QStringLiteral("拖拽即用"),
        QStringLiteral("把文件拖到终端或资源管理器，路径自动录入。"),
        QStringLiteral("拖放文件"), false, m_toolsHost);
    m_hints.append(dragHint);

    m_scroll->setWidget(m_content);

    auto *footer = new QWidget(this);
    footer->setObjectName(QStringLiteral("HomeFooter"));
    footer->setAttribute(Qt::WA_StyledBackground, true);
    footer->setFixedHeight(38);
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(14, 0, 14, 0);
    footerLayout->setSpacing(15);
    auto *brand = new QLabel(QStringLiteral("mTools %1").arg(QApplication::applicationVersion()), footer);
    brand->setObjectName(QStringLiteral("HomeFooterBrand"));
    auto *local = new QLabel(QStringLiteral("●  本地工作区"), footer);
    local->setObjectName(QStringLiteral("HomeFooterLocal"));
    m_footerCount = new QLabel(footer);
    m_footerCount->setObjectName(QStringLiteral("HomeFooterText"));
    auto *shortcut = new QLabel(QStringLiteral("Ctrl K  搜索"), footer);
    shortcut->setObjectName(QStringLiteral("HomeFooterText"));
    footerLayout->addWidget(brand);
    footerLayout->addWidget(local);
    footerLayout->addStretch(1);
    footerLayout->addWidget(m_footerCount);
    footerLayout->addWidget(shortcut);
    outer->addWidget(footer);

    buildFilterMenu();
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_query = text.trimmed();
        rebuildGrid();
    });
}

void HomePage::buildFilterMenu()
{
    m_filterMenu = new QMenu(this);
    auto *group = new QActionGroup(m_filterMenu);
    group->setExclusive(true);

    auto addCategory = [this, group](const QString &category, const QString &label) {
        QAction *action = m_filterMenu->addAction(label);
        action->setCheckable(true);
        action->setData(category);
        group->addAction(action);
        m_categoryActions.append(action);
        connect(action, &QAction::triggered, this, [this, category] {
            m_favoritesOnly = false;
            if (m_favoriteAction)
                m_favoriteAction->setChecked(false);
            selectCategory(category);
        });
    };

    addCategory(QStringLiteral("全部"), QStringLiteral("全部工具"));
    for (const QString &category : ToolRegistry::instance().categories())
        addCategory(category, category);
    m_categoryActions.first()->setChecked(true);

    m_filterMenu->addSeparator();
    m_favoriteAction = m_filterMenu->addAction(QStringLiteral("只看收藏"));
    m_favoriteAction->setCheckable(true);
    connect(m_favoriteAction, &QAction::triggered, this, [this](bool checked) {
        if (checked) {
            for (QAction *action : m_categoryActions)
                action->setChecked(false);
            setFavoritesOnly(true);
        } else {
            m_categoryActions.first()->setChecked(true);
            setFavoritesOnly(false);
        }
    });

    m_filterButton->setMenu(m_filterMenu);
}

void HomePage::loadSettings()
{
    QSettings settings;
    if (settings.contains(QStringLiteral("home/favorites"))) {
        for (const QString &id : settings.value(QStringLiteral("home/favorites")).toStringList())
            m_favorites.insert(id);
    } else {
        m_favorites = {QStringLiteral("json"), QStringLiteral("uuid"),
                       QStringLiteral("calc"), QStringLiteral("terminal"),
                       QStringLiteral("browser")};
    }

    if (settings.contains(QStringLiteral("home/recent"))) {
        for (const QString &id : settings.value(QStringLiteral("home/recent")).toStringList()) {
            if (ToolRegistry::instance().find(id) && !m_recent.contains(id))
                m_recent.append(id);
        }
    } else {
        m_recent = {QStringLiteral("browser"), QStringLiteral("terminal"),
                    QStringLiteral("calc")};
    }
    while (m_recent.size() > 3)
        m_recent.removeLast();
}

void HomePage::saveFavorites() const
{
    QSettings settings;
    QStringList favorites = m_favorites.values();
    favorites.sort();
    settings.setValue(QStringLiteral("home/favorites"), favorites);
}

void HomePage::saveRecent() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("home/recent"), m_recent);
}

void HomePage::applyCardOrder()
{
    QSettings settings;
    const int version = settings.value(QStringLiteral("home/orderVersion"), 0).toInt();
    if (version < kHomeOrderVersion) {
        // The old order predates the new default tool order. Reset it once so
        // Terminal / SSH / Serial / Clipboard lead the grid; future drags save
        // the current version and are preserved.
        settings.remove(QStringLiteral("home/order"));
        settings.setValue(QStringLiteral("home/orderVersion"), kHomeOrderVersion);
        return;
    }

    const QStringList order = settings.value(QStringLiteral("home/order")).toStringList();
    if (order.isEmpty())
        return;

    QHash<QString, ToolCard *> byId;
    for (ToolCard *card : m_cards)
        byId.insert(card->toolId(), card);

    QVector<ToolCard *> sorted;
    sorted.reserve(m_cards.size());
    QSet<QString> placed;
    for (const QString &id : order) {
        auto it = byId.constFind(id);
        if (it != byId.constEnd() && !placed.contains(id)) {
            sorted.append(it.value());
            placed.insert(id);
        }
    }
    for (ToolCard *card : m_cards) {
        if (!placed.contains(card->toolId()))
            sorted.append(card);
    }
    m_cards = sorted;
}

void HomePage::saveCardOrder() const
{
    QSettings settings;
    QStringList order;
    order.reserve(m_cards.size());
    for (ToolCard *card : m_cards)
        order.append(card->toolId());
    settings.setValue(QStringLiteral("home/order"), order);
    settings.setValue(QStringLiteral("home/orderVersion"), kHomeOrderVersion);
}

void HomePage::beginCardDrag(ToolCard *card)
{
    if (!card || m_draggedCard)
        return;

    m_draggedCard = card;
    m_dragOriginalCards = m_cards;
    for (ToolCard *other : m_cards)
        other->setDragActive(true);
    rebuildGrid(false);
    if (m_dragTimer)
        m_dragTimer->start();
}

void HomePage::updateDragSlot()
{
    if (!m_draggedCard || !m_toolsHost || m_toolSlotCount <= 0)
        return;
    if (m_layoutCardWidth <= 0 || m_layoutRowHeight <= 0)
        return;

    const QPoint local = m_toolsHost->mapFromGlobal(QCursor::pos());
    if (!m_toolsHost->rect().contains(local))
        return;

    const int strideX = m_layoutCardWidth + m_layoutGap;
    const int strideY = m_layoutRowHeight + m_layoutGap;
    int column = qBound(0, local.x() / qMax(1, strideX), m_layoutColumns - 1);
    int row = qMax(0, local.y() / qMax(1, strideY));
    int slot = row * m_layoutColumns + column;
    slot = qBound(0, slot, m_toolSlotCount - 1);

    const int current = m_cards.indexOf(m_draggedCard);
    if (current < 0 || current == slot)
        return;

    ToolCard *source = m_cards.takeAt(current);
    m_cards.insert(qBound(0, slot, m_cards.size()), source);
    rebuildGrid(true);
}

void HomePage::finishCardDrag(bool accepted)
{
    if (!m_draggedCard)
        return;

    if (m_dragTimer)
        m_dragTimer->stop();

    m_draggedCard = nullptr;
    if (!accepted)
        m_cards = m_dragOriginalCards;
    m_dragOriginalCards.clear();
    for (ToolCard *other : m_cards)
        other->setDragActive(false);

    rebuildGrid(false);
    if (accepted)
        saveCardOrder();
}

void HomePage::noteToolOpened(const QString &id)
{
    if (!ToolRegistry::instance().find(id))
        return;
    m_recent.removeAll(id);
    m_recent.prepend(id);
    while (m_recent.size() > 3)
        m_recent.removeLast();
    saveRecent();
    rebuildRecent();
    updateStats();
}

void HomePage::focusSearch()
{
    m_search->setFocus(Qt::OtherFocusReason);
    m_search->selectAll();
}

void HomePage::rebuildRecent()
{
    while (QLayoutItem *item = m_recentLayout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        delete item;
    }
    m_recentChips.clear();

    for (const QString &id : m_recent) {
        const ToolInfo *info = ToolRegistry::instance().find(id);
        if (!info)
            continue;
        auto *chip = new RecentChip(*info, m_recentSection);
        chip->clicked = [this, id] { emit toolActivated(id); };
        m_recentLayout->addWidget(chip);
        m_recentChips.append(chip);
    }
    m_recentLayout->addStretch(1);
    if (m_recentSection)
        m_recentSection->setVisible(!m_recent.isEmpty());
}

void HomePage::relayoutItems(bool animate)
{
    if (!m_toolsHost || !m_dragPlaceholder)
        return;

    if (m_layoutAnimation) {
        m_layoutAnimation->stop();
        m_layoutAnimation->deleteLater();
        m_layoutAnimation = nullptr;
    }

    const int gap = 11;
    int available = m_toolsHost->width();
    if (available <= 0)
        available = qMax(0, width() - 56);
    if (available <= 0)
        return;

    int columns = 1;
    int cardWidth = available;
    if (!m_listMode) {
        columns = qBound(1, (available + gap) / (ToolCard::CardWidth + gap), 4);
        while (columns > 1
               && (available - (columns - 1) * gap) / columns < ToolCard::CardWidth) {
            --columns;
        }
        cardWidth = (available - (columns - 1) * gap) / columns;
    }
    const int rowHeight = m_listMode ? ToolCard::ListHeight : ToolCard::CardHeight;

    m_layoutColumns = columns;
    m_layoutCardWidth = cardWidth;
    m_layoutRowHeight = rowHeight;
    m_layoutGap = gap;

    const int count = m_layoutItems.size();
    const int rows = count > 0 ? (count + columns - 1) / columns : 0;

    QVector<QWidget *> items = m_layoutItems;
    QVector<QRect> targets;
    targets.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int row = i / columns;
        const int column = i % columns;
        targets.append(QRect(column * (cardWidth + gap), row * (rowHeight + gap),
                             cardWidth, rowHeight));
    }

    const int totalHeight = rows > 0 ? rows * rowHeight + (rows - 1) * gap : 0;
    m_toolsHost->setFixedHeight(totalHeight);

    QRect placeholderTarget;
    bool hasPlaceholder = false;
    if (m_draggedCard) {
        for (int i = 0; i < items.size(); ++i) {
            if (items[i] == m_draggedCard) {
                placeholderTarget = targets[i];
                hasPlaceholder = true;
                break;
            }
        }
    }

    if (!animate) {
        for (int i = 0; i < items.size(); ++i)
            items[i]->setGeometry(targets[i]);
        if (hasPlaceholder) {
            m_draggedCard->setGeometry(placeholderTarget);
            m_dragPlaceholder->setGeometry(placeholderTarget);
            m_dragPlaceholder->show();
            m_dragPlaceholder->raise();
        } else {
            m_dragPlaceholder->hide();
        }
        return;
    }

    QVector<QRect> starts;
    starts.reserve(items.size());
    for (QWidget *item : items)
        starts.append(item->geometry());

    const QRect placeholderStart = m_dragPlaceholder->geometry();
    const QRect placeholderEnd = placeholderTarget;
    if (hasPlaceholder) {
        m_draggedCard->setGeometry(placeholderTarget);
        m_dragPlaceholder->show();
        m_dragPlaceholder->raise();
    } else {
        m_dragPlaceholder->hide();
    }

    auto *animation = new QVariantAnimation(this);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setDuration(190);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(animation, &QVariantAnimation::valueChanged, this,
            [this, items, starts, targets, placeholderStart, placeholderEnd,
             hasPlaceholder](const QVariant &value) {
                AnimProbe::mark("home-relayout");
                const qreal t = value.toDouble();
                for (int i = 0; i < items.size(); ++i) {
                    const QRect &a = starts[i];
                    const QRect &b = targets[i];
                    items[i]->setGeometry(QRect(
                        qRound(a.x() + (b.x() - a.x()) * t),
                        qRound(a.y() + (b.y() - a.y()) * t),
                        qRound(a.width() + (b.width() - a.width()) * t),
                        qRound(a.height() + (b.height() - a.height()) * t)));
                }
                if (hasPlaceholder && m_dragPlaceholder) {
                    const QRect &a = placeholderStart;
                    const QRect &b = placeholderEnd;
                    m_dragPlaceholder->setGeometry(QRect(
                        qRound(a.x() + (b.x() - a.x()) * t),
                        qRound(a.y() + (b.y() - a.y()) * t),
                        qRound(a.width() + (b.width() - a.width()) * t),
                        qRound(a.height() + (b.height() - a.height()) * t)));
                }
            });
    connect(animation, &QVariantAnimation::finished, this, [this, animation] {
        if (m_layoutAnimation == animation)
            m_layoutAnimation = nullptr;
        animation->deleteLater();
    });
    m_layoutAnimation = animation;
    animation->start();
}

void HomePage::rebuildGrid(bool animate)
{
    if (!m_toolsHost)
        return;

    const bool canReorder = m_query.isEmpty() && !m_favoritesOnly
        && m_activeCategory == QStringLiteral("全部");

    QVector<ToolCard *> visible;
    for (ToolCard *card : m_cards) {
        const bool matchesCategory = m_activeCategory == QStringLiteral("全部")
            || card->category() == m_activeCategory;
        const bool matchesFavorite = !m_favoritesOnly || card->isFavorite();
        const bool matchesQuery = m_query.isEmpty()
            || card->toolName().contains(m_query, Qt::CaseInsensitive)
            || card->toolId().contains(m_query, Qt::CaseInsensitive)
            || card->toolDescription().contains(m_query, Qt::CaseInsensitive)
            || card->category().contains(m_query, Qt::CaseInsensitive);
        const bool match = matchesCategory && matchesFavorite && matchesQuery;
        card->setListMode(m_listMode);
        card->setReorderEnabled(canReorder);
        card->setVisible(match && card != m_draggedCard);
        if (match)
            visible.append(card);
    }

    const bool showHints = !m_listMode && !visible.isEmpty()
        && m_activeCategory == QStringLiteral("全部") && !m_favoritesOnly
        && m_query.isEmpty();

    m_layoutItems.clear();
    m_layoutItems.reserve(visible.size() + m_hints.size());
    for (ToolCard *card : visible)
        m_layoutItems.append(card);
    for (HomeHintCard *hint : m_hints) {
        hint->setVisible(showHints);
        if (showHints)
            m_layoutItems.append(hint);
    }

    m_toolsHost->setVisible(!m_layoutItems.isEmpty());
    m_empty->setVisible(m_layoutItems.isEmpty());
    m_toolSlotCount = visible.size();

    const int count = visible.size();
    m_countPill->setText(QString::number(count));
    if (m_favoritesOnly)
        m_toolsTitle->setText(QStringLiteral("收藏工具"));
    else if (m_activeCategory == QStringLiteral("全部"))
        m_toolsTitle->setText(QStringLiteral("全部工具"));
    else
        m_toolsTitle->setText(m_activeCategory + QStringLiteral("工具"));

    relayoutItems(animate);
}

void HomePage::selectCategory(const QString &category)
{
    m_activeCategory = category;
    m_favoritesOnly = false;
    m_filterButton->setProperty("filtered", category != QStringLiteral("全部"));
    repolish(m_filterButton);
    rebuildGrid();
}

void HomePage::setFavoritesOnly(bool only)
{
    m_favoritesOnly = only;
    if (only)
        m_activeCategory = QStringLiteral("全部");
    m_filterButton->setProperty("filtered", only || m_activeCategory != QStringLiteral("全部"));
    repolish(m_filterButton);
    rebuildGrid();
}

void HomePage::updateStats()
{
    const int groups = ToolRegistry::instance().categories().size();
    const int tools = static_cast<int>(ToolRegistry::instance().tools().size());
    if (m_heroPanel)
        m_heroPanel->setStats(tools, groups, m_recent.size());
    if (m_footerCount) {
        m_footerCount->setText(QStringLiteral("%1 个工具 · %2 个分类")
                                   .arg(tools).arg(groups));
    }
}

void HomePage::updateViewButtons()
{
    if (m_gridButton)
        m_gridButton->setChecked(!m_listMode);
    if (m_listButton)
        m_listButton->setChecked(m_listMode);
}

void HomePage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayoutItems(false);

    // The scroll viewport and tool host may still carry the previous width
    // inside this resize event. Lay out once more after the layout pass so an
    // instant split / close always ends with cards fitted to the new pane.
    if (!m_resizeRelayoutQueued) {
        m_resizeRelayoutQueued = true;
        QTimer::singleShot(0, this, [this] {
            m_resizeRelayoutQueued = false;
            relayoutItems(false);
        });
    }

    if (m_heroPanel)
        m_heroPanel->setVisible(width() >= 960);
}

bool HomePage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_toolsHost) {
        const QString mimeType = QString::fromLatin1(kToolCardMimeType);
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
            auto *dragEvent = static_cast<QDragMoveEvent *>(event);
            if (dragEvent->mimeData()->hasFormat(mimeType)) {
                dragEvent->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::Drop) {
            auto *dropEvent = static_cast<QDropEvent *>(event);
            if (dropEvent->mimeData()->hasFormat(mimeType)) {
                dropEvent->acceptProposedAction();
                return true;
            }
        }
    }

    if (watched == m_search) {
        if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut) {
            if (m_searchBox) {
                m_searchBox->setProperty("focused", event->type() == QEvent::FocusIn);
                repolish(m_searchBox);
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}
