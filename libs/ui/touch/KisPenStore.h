/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PEN_STORE_H
#define KIS_PEN_STORE_H

#include <QMap>
#include <QObject>
#include <QStringList>

#include <kis_types.h>
#include <kritaui_export.h>

/**
 * The user's own choice of pens, in their order, and the variants of a pen:
 * brush presets that belong together because they are the same pen with
 * different settings.
 *
 * Pens are brush presets and are named by the preset's name. The first
 * variant of a pen is the pen itself.
 */
class KRITAUI_EXPORT KisPenStore : public QObject
{
    Q_OBJECT
public:
    KisPenStore();
    static KisPenStore *instance();

    QStringList pens() const;
    void setPens(const QStringList &pens);
    bool isEmpty() const { return m_pens.isEmpty(); }
    void addPen(const QString &name);
    void removePen(const QString &name);
    void movePen(const QString &name, int offset);

    /// The pen @p name is a variant of; the name itself when it stands alone.
    QString penOf(const QString &name) const;

    /// All variants including the pen itself, so never empty.
    QStringList variants(const QString &name) const;
    void addVariant(const QString &pen, const QString &variant);
    void removeVariant(const QString &variant);
    /// The variant's preset has another name now.
    void renameVariant(const QString &from, const QString &to);
    /// Puts back what removeVariant() took out. @p index counts like variants().
    void insertVariant(const QString &pen, const QString &variant, int index);
    /// Whether the preset was made as a variant and is nothing else.
    bool isOwnVariant(const QString &variant) const;

    /// The variant of the pen that was used last.
    QString lastVariant(const QString &pen) const;
    void setUsed(const QString &variant);

    /// A free preset name for a variant called @p label.
    static QString variantName(const QString &pen, const QString &label);
    QString variantLabel(const QString &variant) const;

    /// The preset's name without the letters and underscores Krita sorts its presets with.
    static QString displayName(const QString &name);

    static KisPaintOpPresetSP preset(const QString &name);

Q_SIGNALS:
    void sigChanged();

private:
    void save();

private:
    QStringList m_pens;
    QMap<QString, QStringList> m_variants; ///< pen -> its other variants
    QMap<QString, QString> m_last;
};

#endif
