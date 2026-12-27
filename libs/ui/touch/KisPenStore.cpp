/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPenStore.h"

#include <QGlobalStatic>
#include <QRegularExpression>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include <KoResourceServer.h>
#include <brushengine/kis_paintop_preset.h>

#include "KisResourceServerProvider.h"

Q_GLOBAL_STATIC(KisPenStore, s_instance)

namespace
{
const char configGroup[] = "TouchPens";
const QString separator = QStringLiteral(" · ");
}

KisPenStore::KisPenStore()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    m_pens = group.readEntry("Pens", QStringList());
    Q_FOREACH (const QString &pen, group.readEntry("PensWithVariants", QStringList())) {
        m_variants[pen] = group.readEntry("Variants_" + pen, QStringList());
        m_last[pen] = group.readEntry("Last_" + pen, pen);
    }
}

KisPenStore *KisPenStore::instance()
{
    return s_instance;
}

void KisPenStore::save()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    group.deleteGroup();
    group.writeEntry("Pens", m_pens);
    group.writeEntry("PensWithVariants", QStringList(m_variants.keys()));
    for (auto it = m_variants.begin(); it != m_variants.end(); ++it) {
        group.writeEntry("Variants_" + it.key(), it.value());
        group.writeEntry("Last_" + it.key(), m_last.value(it.key(), it.key()));
    }
    Q_EMIT sigChanged();
}

QStringList KisPenStore::pens() const
{
    return m_pens;
}

void KisPenStore::setPens(const QStringList &pens)
{
    if (m_pens != pens) {
        m_pens = pens;
        m_pens.removeDuplicates();
        save();
    }
}

void KisPenStore::addPen(const QString &name)
{
    if (!name.isEmpty() && !m_pens.contains(name)) {
        m_pens << name;
        save();
    }
}

void KisPenStore::removePen(const QString &name)
{
    if (m_pens.removeAll(name) > 0) {
        save();
    }
}

void KisPenStore::movePen(const QString &name, int offset)
{
    const int from = m_pens.indexOf(name);
    const int to = qBound(0, from + offset, m_pens.size() - 1);
    if (from >= 0 && from != to) {
        m_pens.move(from, to);
        save();
    }
}

QString KisPenStore::penOf(const QString &name) const
{
    for (auto it = m_variants.begin(); it != m_variants.end(); ++it) {
        if (it.value().contains(name)) {
            return it.key();
        }
    }
    return name;
}

QStringList KisPenStore::variants(const QString &name) const
{
    const QString pen = penOf(name);
    QStringList result {pen};
    Q_FOREACH (const QString &variant, m_variants.value(pen)) {
        // The preset may have been deleted in the meantime.
        if (preset(variant)) {
            result << variant;
        }
    }
    return result;
}

void KisPenStore::addVariant(const QString &pen, const QString &variant)
{
    const QString owner = penOf(pen);
    if (variant.isEmpty() || owner == variant || m_variants.value(owner).contains(variant)) {
        return;
    }
    // A pen that becomes a variant brings its own variants along.
    QStringList moved {variant};
    moved += m_variants.take(variant);
    m_last.remove(variant);
    for (auto it = m_variants.begin(); it != m_variants.end(); ++it) {
        it.value().removeAll(variant);
    }
    m_variants[owner] += moved;
    if (m_pens.contains(variant)) {
        if (!m_pens.contains(owner)) {
            m_pens[m_pens.indexOf(variant)] = owner;
        } else {
            m_pens.removeAll(variant);
        }
    }
    save();
}

void KisPenStore::removeVariant(const QString &variant)
{
    const QString pen = penOf(variant);
    if (pen == variant) {
        return;
    }
    m_variants[pen].removeAll(variant);
    if (m_variants[pen].isEmpty()) {
        m_variants.remove(pen);
        m_last.remove(pen);
    } else if (m_last.value(pen) == variant) {
        m_last[pen] = pen;
    }
    save();
}

void KisPenStore::renameVariant(const QString &from, const QString &to)
{
    const QString pen = penOf(from);
    const int index = m_variants.value(pen).indexOf(from);
    if (index < 0 || from == to) {
        return;
    }
    m_variants[pen][index] = to;
    if (m_last.value(pen) == from) {
        m_last[pen] = to;
    }
    save();
}

void KisPenStore::insertVariant(const QString &pen, const QString &variant, int index)
{
    if (penOf(variant) != variant) {
        return;
    }
    QStringList &others = m_variants[pen];
    others.insert(qBound(0, index - 1, others.size()), variant);
    save();
}

bool KisPenStore::isOwnVariant(const QString &variant) const
{
    const QString pen = penOf(variant);
    return pen != variant && variant.startsWith(pen + separator);
}

QString KisPenStore::lastVariant(const QString &pen) const
{
    const QString last = m_last.value(pen, pen);
    return preset(last) ? last : pen;
}

void KisPenStore::setUsed(const QString &variant)
{
    const QString pen = penOf(variant);
    if (m_variants.contains(pen) && m_last.value(pen) != variant) {
        m_last[pen] = variant;
        save();
    }
}

QString KisPenStore::variantName(const QString &pen, const QString &label)
{
    const QString base = pen + separator + label;
    QString name = base;
    for (int number = 2; preset(name); number++) {
        name = base + QLatin1Char(' ') + QString::number(number);
    }
    return name;
}

QString KisPenStore::variantLabel(const QString &variant) const
{
    const QString pen = penOf(variant);
    if (pen == variant) {
        return i18nc("The pen itself in the list of its variants", "Original");
    }
    if (variant.startsWith(pen + separator)) {
        return variant.mid(pen.size() + separator.size());
    }
    return displayName(variant);
}

QString KisPenStore::displayName(const QString &name)
{
    static const QRegularExpression sortingPrefix(QStringLiteral("^[a-z]{1,2}\\)[_ ]?"));
    QString result = name;
    result.remove(sortingPrefix);
    return result.replace(QLatin1Char('_'), QLatin1Char(' ')).trimmed();
}

KisPaintOpPresetSP KisPenStore::preset(const QString &name)
{
    return KisResourceServerProvider::instance()->paintOpPresetServer()->resource("", "", name);
}
