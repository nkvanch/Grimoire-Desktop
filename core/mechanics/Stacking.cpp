#include "core/mechanics/Stacking.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace grimoire::mechanics {

double combine(const std::vector<Modifier>& modifiers) {
    double base = 0, addSum = 0, product = 1;
    bool hasSet = false, hasMultiply = false;
    for (const Modifier& m : modifiers) {
        if (!m.value) continue;
        if (m.operation == "set") {
            if (!hasSet || *m.value > base) base = *m.value;
            hasSet = true;
        } else if (m.operation == "add") {
            addSum += *m.value;
        } else if (m.operation == "multiply") {
            product *= *m.value;
            hasMultiply = true;
        }
    }
    const double withAdditive = base + addSum;
    return hasMultiply ? withAdditive * product : withAdditive;
}

double scaleFactor(const std::vector<Modifier>& modifiers) {
    double factor = 1;
    for (const Modifier& m : modifiers) {
        if (m.operation == "scale" && m.value) factor *= *m.value;
    }
    return factor;
}

double scaled(double value, double factor) { return factor == 1 ? value : std::floor(value * factor); }

double stat(double base, const std::vector<Modifier>& modifiers, bool setIsFinal) {
    std::vector<Modifier> floors, relevant;
    for (const Modifier& m : modifiers) {
        if (m.atLeast && m.operation == "set" && m.value) floors.push_back(m);
        else relevant.push_back(m);
    }
    double result = base;
    if (!relevant.empty()) {
        bool hasSet = false;
        for (const Modifier& m : relevant) hasSet = hasSet || m.operation == "set";
        double resolved;
        if (hasSet && setIsFinal) {
            resolved = 0;   // a set that says nothing sets nothing, as it always has
            bool any = false;
            for (const Modifier& m : relevant) {
                if (m.operation == "set" && m.value && (!any || *m.value > resolved)) {
                    resolved = *m.value;
                    any = true;
                }
            }
        } else {
            resolved = combine(relevant);
        }
        result = scaled(hasSet ? resolved : base + resolved, scaleFactor(relevant));
    }
    for (const Modifier& f : floors) result = std::max(result, *f.value);
    return result;
}

double highest(const std::vector<Modifier>& modifiers) {
    if (modifiers.empty()) return 0;
    double best = -INFINITY;
    for (const Modifier& m : modifiers) best = std::max(best, m.value.value_or(0));
    return best;
}

double bestPerSource(const std::vector<Modifier>& modifiers) {
    std::map<std::string, std::vector<const Modifier*>> bySource;
    for (const Modifier& m : modifiers) bySource[m.source].push_back(&m);
    double total = 0;
    for (auto& [source, group] : bySource) {
        (void)source;
        const Modifier* winner = group.front();
        auto potency = [](const Modifier* m) { return (m->operation == "add" || m->operation == "set") ? m->value.value_or(0) : 0.0; };
        for (const Modifier* m : group) {
            const double a = potency(m), b = potency(winner);
            if (a > b || (a == b && m->appliedAt > winner->appliedAt)) winner = m;
        }
        total += winner->value.value_or(0);
    }
    return total;
}

int leaning(const std::vector<Modifier>& modifiers, const std::string& positive, const std::string& negative) {
    bool up = false, down = false;
    for (const Modifier& m : modifiers) {
        if (m.operation == positive) up = true;
        if (m.operation == negative) down = true;
    }
    if (up && down) return 0;
    return up ? 1 : (down ? -1 : 0);
}

} // namespace grimoire::mechanics
