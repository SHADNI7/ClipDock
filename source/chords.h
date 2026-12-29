#pragma once
#include <QJsonArray>
#include <QJsonValue>
#include <QString>
#include <functional>
#include <map>
#include <vector>
class QKeyEvent;

// Windows virtual-key chords, recorded only via the dock's focused UI.
// The runtime samples only the union of explicitly assigned virtual keys.
class ChordEngine {
public:
    using Chord = std::vector<int>;
    static int keyFromEvent(const QKeyEvent& event);
    static Chord modifiersFromEvent(const QKeyEvent& event);
    static Chord canonical(Chord keys);
    static bool valid(const Chord& keys);
    static bool conflicts(const Chord& a, const Chord& b);
    static QString text(const Chord& keys);
    static QJsonArray toJson(const Chord& keys);
    static Chord fromJson(const QJsonValue& value);
    bool assign(int action, Chord keys); // Empty clears; invalid/conflicting leaves existing binding intact.
    Chord binding(int action) const;
    std::vector<int> poll(bool suppressed = false);
    std::vector<int> sample(const std::function<bool(int)>& down, bool suppressed = false);
private:
    struct State { Chord keys; bool armed = false; };
    std::map<int,State> bindings_;
};
