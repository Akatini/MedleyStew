#pragma once

#include <QJsonArray>
#include <QList>

class StyleOrder final {
public:
    static QList<int> apply(const QList<int>& preferred, QList<int> available)
    {
        QList<int> result;
        for (int id : preferred) {
            if (available.removeOne(id)) result.append(id);
        }
        result.append(available);
        return result;
    }

    static QJsonArray encode(const QList<int>& ids)
    {
        QJsonArray result;
        for (int id : ids) result.append(id);
        return result;
    }

    static QList<int> decode(const QJsonArray& values)
    {
        QList<int> result;
        if (values.size() > 512) return result;
        for (const auto& value : values) {
            const int id = value.toInt(-1);
            if (id >= 0 && !result.contains(id)) result.append(id);
        }
        return result;
    }
};
