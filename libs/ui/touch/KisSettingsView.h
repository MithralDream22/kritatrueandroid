/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SETTINGS_VIEW_H
#define KIS_SETTINGS_VIEW_H

#include <functional>

#include <QHash>
#include <QPointer>
#include <QVariant>
#include <QVector>
#include <QWidget>

class QBoxLayout;
class QButtonGroup;
class QLabel;
class QLineEdit;
class QScrollArea;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

/**
 * The settings, sorted by what they are about and with a search.
 *
 * It doesn't own any setting: it takes the controls out of the pages of the
 * preferences dialog and shows them in other places, under other names if
 * that makes them easier to understand. Loading and saving stays with the
 * pages. The search also knows the old names and places.
 */
class KisSettingsView : public QWidget
{
    Q_OBJECT
public:
    explicit KisSettingsView(QWidget *parent = nullptr);

    /**
     * Makes a page known, so that settings can be taken from it.
     * @p createDefaults makes another instance of the page that shows the
     * defaults; it is used to find out what the user changed.
     */
    void addSource(QWidget *page, const QString &name, std::function<QWidget *()> createDefaults);

    /// A heading in the list of sections, for the ones that follow.
    void beginChapter(const QString &title);
    void beginSection(const QString &title, const QString &iconName);
    /// @p rare groups start folded.
    void beginGroup(const QString &title, bool rare = false);

    /// Takes the control with that object name and what belongs to it. An empty @p label keeps its text.
    void take(QWidget *page, const char *name, const QString &label = QString());
    /// Takes what nobody has taken from a tab of a page, so that no setting gets lost.
    void takeRest(QWidget *tab, const QString &title);
    /// A page that stays in one piece.
    void takeWhole(QWidget *page, const QString &keywords, int minimumHeight, std::function<void()> restoreDefaults);
    /// A second control for a setting that lives elsewhere.
    void mirror(QWidget *page, const char *name, const QString &label);
    void addLink(const QString &label, const QString &buttonText, std::function<void()> callback);
    void addRow(const QString &label, QWidget *control);
    void addNote(const QString &text);
    /// All choices side by side, for settings with two or three.
    void addChoice(const QString &label, const QStringList &choices, int current, std::function<void(int)> callback);

    /// Call when all settings are in their places.
    void finish();

    /// Opens the section with that control, or with what was on that page before.
    bool showSetting(QWidget *widget);

    QString currentSection() const;
    void setCurrentSection(const QString &title);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private Q_SLOTS:
    void updateSearch();
    void showChanged();
    void restoreSectionDefaults();

private:
    struct Source {
        QWidget *page;
        QString name;
        std::function<QWidget *()> createDefaults;
        bool defaultsLoaded {false};
        QHash<QString, QVariant> defaults;
    };
    struct Section {
        QString title;
        QString icon;
        QScrollArea *area;
        QVBoxLayout *layout;
        QList<std::function<void()>> restoreDefaults;
    };
    struct Entry {
        QString text;
        QString place;
        QString oldNames;
        QPointer<QWidget> widget;
        int section;
    };

    void showTitle(const QString &title, const QString &icon, const QString &note);
    /// Marks the sections with changes. Loads the defaults one page at a time, that takes a moment.
    void countChanges();
    void loadDefaults(Source &source);
    /// The controls of @p source that differ from their defaults, only those in @p section if it isn't -1.
    QList<QWidget *> changedControls(Source &source, int section);
    int sectionOf(QWidget *widget) const;
    int sourceOf(QWidget *widget) const;
    QString describe(QWidget *widget) const;
    void insertUnit(QWidget *label, QWidget *widget, QLayout *layout);
    void goTo(QWidget *widget);
    void addResult(QVBoxLayout *layout, const QString &text, const QString &place, QWidget *widget, bool withReset);
    void polishControls(QWidget *widget);

private:
    QVector<Source> m_sources;
    QVector<Section> m_sections;
    QVector<Entry> m_entries;
    QHash<QWidget *, int> m_controlSource; ///< every control with a value -> its source
    QHash<QWidget *, QString> m_oldNames;
    QHash<QWidget *, QPointer<QWidget>> m_firstTaken; ///< old page or tab -> something that was on it

    QLineEdit *m_search;
    QVBoxLayout *m_sectionButtons;
    QButtonGroup *m_sectionGroup;
    QToolButton *m_changedButton;
    QStackedWidget *m_stack;
    QWidget *m_side;
    QLabel *m_icon;
    QLabel *m_title;
    QLabel *m_note;
    QList<QPointer<QBoxLayout>> m_unitRows; ///< a label and its control, below each other when it is narrow
    bool m_narrow {false};
    QToolButton *m_defaultsButton;
    QVBoxLayout *m_group {nullptr};
    QString m_groupTitle;
    QHash<QWidget *, QString> m_groupTitles;
    QHash<QWidget *, QToolButton *> m_foldButtons;
    QScrollArea *m_resultArea;
    QVBoxLayout *m_results;
};

/**
 * What each touch gesture on the canvas does, in the current canvas input
 * profile. Changes are kept in the profile and saved with it.
 */
class KisGestureTable : public QWidget
{
    Q_OBJECT
public:
    explicit KisGestureTable(QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();

private:
    void setGesture(int gesture, const QString &actionId, int mode);
};

#endif
