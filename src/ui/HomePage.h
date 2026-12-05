#pragma once

#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QScrollArea;
class QToolButton;
class QVBoxLayout;
class QVariantAnimation;
class QFrame;
class QTimer;
class QAction;
class RecentChip;
class HomeHintCard;
class HeroPanel;
class ToolCard;

class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(QWidget *parent = nullptr);

    void focusSearch();
    void noteToolOpened(const QString &id);

signals:
    void toolActivated(const QString &id);
    void commandPaletteRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildUi();
    void buildFilterMenu();
    void rebuildRecent();
    void rebuildGrid(bool animate = false);
    void relayoutItems(bool animate);
    void updateStats();
    void loadSettings();
    void saveFavorites() const;
    void saveRecent() const;
    void applyCardOrder();
    void saveCardOrder() const;
    void beginCardDrag(ToolCard *card);
    void updateDragSlot();
    void finishCardDrag(bool accepted);
    void updateViewButtons();
    void selectCategory(const QString &category);
    void setFavoritesOnly(bool only);

    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QWidget *m_toolsHost = nullptr;
    QLineEdit *m_search = nullptr;
    QWidget *m_searchBox = nullptr;
    QLabel *m_countPill = nullptr;
    QLabel *m_toolsTitle = nullptr;
    QLabel *m_empty = nullptr;
    QToolButton *m_filterButton = nullptr;
    QToolButton *m_gridButton = nullptr;
    QToolButton *m_listButton = nullptr;
    QMenu *m_filterMenu = nullptr;
    QWidget *m_recentSection = nullptr;
    QHBoxLayout *m_recentLayout = nullptr;
    HeroPanel *m_heroPanel = nullptr;
    QLabel *m_footerCount = nullptr;
    QVector<QAction *> m_categoryActions;
    QAction *m_favoriteAction = nullptr;

    QVector<ToolCard *> m_cards;
    QVector<RecentChip *> m_recentChips;
    QVector<HomeHintCard *> m_hints;
    QVector<QWidget *> m_layoutItems;
    QVector<ToolCard *> m_dragOriginalCards;
    ToolCard *m_draggedCard = nullptr;
    QFrame *m_dragPlaceholder = nullptr;
    QVariantAnimation *m_layoutAnimation = nullptr;
    QTimer *m_dragTimer = nullptr;
    int m_layoutColumns = 1;
    int m_layoutCardWidth = 0;
    int m_layoutRowHeight = 0;
    int m_layoutGap = 11;
    int m_toolSlotCount = 0;
    QStringList m_recent;
    QSet<QString> m_favorites;

    QString m_activeCategory = QStringLiteral("全部");
    QString m_query;
    bool m_favoritesOnly = false;
    bool m_listMode = false;
    bool m_resizeRelayoutQueued = false;
};
