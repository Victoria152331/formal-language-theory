#include "ContextFreeGrammar.hpp"
#include <iterator>

ContextFreeGrammar::ContextFreeGrammar(MarkedChar startSymbol)
    : start(startSymbol) {
    if (start.symbol < 'A' || start.symbol > 'Z')
        throw std::runtime_error("Start must be an uppercase Latin letter");
}

void ContextFreeGrammar::addRule(MarkedChar A, const std::string& alternatives) {
    if (A.symbol < 'A' || A.symbol > 'Z')
        throw std::runtime_error("LHS must be an uppercase Latin letter");
    if (std::find(appearanceOrder.begin(), appearanceOrder.end(), A) == appearanceOrder.end())
        appearanceOrder.push_back(A);
    std::stringstream ss(alternatives);
    std::string rhs;
    while (std::getline(ss, rhs, '|')) {
        Word w = parseWord(rhs);
        for (const Symbol& x : w)
            if (isNT(x) && std::find(appearanceOrder.begin(), appearanceOrder.end(), nt(x)) == appearanceOrder.end())
                appearanceOrder.push_back(nt(x));
        rules[A].insert(w);
    }
}

const ContextFreeGrammar::Rules& ContextFreeGrammar::getRules() const { return rules; }

MarkedChar ContextFreeGrammar::getStart() const { return start; }

std::string ContextFreeGrammar::toString() const {
    std::ostringstream out;
    out << "Start: " << name(start) << "\n";
    for (const auto& [A, alternatives] : rules) {
        out << name(A) << " -> ";
        bool first = true;
        for (const Word& w : alternatives) {
            if (!first) out << " | ";
            out << wordText(w);
            first = false;
        }
        if (alternatives.empty()) out << "(none)";
        out << '\n';
    }
    return out.str();
}

void ContextFreeGrammar::removeUseless() {
    removeNonGenerating();
    // If the start symbol is non-generating, the grammar is already empty.
    if (!rules.empty()) removeUnreachable();
}

void ContextFreeGrammar::removeNonGenerating() {
    std::set<MarkedChar> generating;
    auto isGenerating = [&](const Word& w) {
        return std::all_of(w.begin(), w.end(), [&](const Symbol& x) {
            return !isNT(x) || generating.count(nt(x));
        });
    };
    bool changed;
    do {
        changed = false;
        for (const auto& [A, alternatives] : rules) {
            for (const Word& w : alternatives) {
                if (isGenerating(w) && generating.insert(A).second) changed = true;
            }
        }
    } while (changed);

    if (!generating.count(start)) { rules.clear(); return; }
    Rules valid;
    for (const auto& [A, alternatives] : rules) {
        if (!generating.count(A)) continue;
        for (const Word& w : alternatives) {
            if (isGenerating(w)) valid[A].insert(w);
        }
    }
    rules = std::move(valid);
}

void ContextFreeGrammar::removeUnreachable() {
    std::set<MarkedChar> reachable = {start};
    std::queue<MarkedChar> q;
    q.push(start);
    while (!q.empty()) {
        MarkedChar A = q.front(); q.pop();
        for (const Word& w : rules[A])
            for (const Symbol& x : w)
                if (isNT(x) && reachable.insert(nt(x)).second) q.push(nt(x));
    }
    for (auto it = rules.begin(); it != rules.end();) {
        if (!reachable.count(it->first)) it = rules.erase(it);
        else ++it;
    }
}

void ContextFreeGrammar::removeEpsilon() {
    std::set<MarkedChar> nullable;
    bool changed;
    do {
        changed = false;
        for (const auto& [A, alternatives] : rules) {
            for (const Word& w : alternatives) {
                bool good = true;
                for (const Symbol& x : w)
                    if (!isNT(x) || !nullable.count(nt(x))) good = false;
                if (good && nullable.insert(A).second) changed = true;
            }
        }
    } while (changed);
    bool keepEmpty = nullable.count(start);
    if (keepEmpty) isolateStart();

    Rules updated;
    for (const auto& [A, alternatives] : rules) {
        for (const Word& w : alternatives) {
            std::set<Word> variants = {Word{}};
            for (const Symbol& x : w) {
                std::set<Word> next;
                for (Word v : variants) {
                    Word with = v;
                    with.push_back(x);
                    next.insert(with);
                    if (isNT(x) && nullable.count(nt(x))) next.insert(v);
                }
                variants = std::move(next);
            }
            for (const Word& v : variants)
                if (!v.empty() || (A == start && keepEmpty)) updated[A].insert(v);
        }
    }
    if (keepEmpty) updated[start].insert({});
    rules = std::move(updated);
}

void ContextFreeGrammar::removeUnit() {
    Rules updated;
    auto all = nonterminals();
    for (MarkedChar A : all) {
        std::set<MarkedChar> closure = {A};
        std::queue<MarkedChar> q;
        q.push(A);
        while (!q.empty()) {
            MarkedChar B = q.front(); q.pop();
            for (const Word& w : rules[B])
                if (isUnit(w) && closure.insert(nt(w[0])).second) q.push(nt(w[0]));
        }
        for (MarkedChar B : closure)
            for (const Word& w : rules[B])
                if (!isUnit(w)) updated[A].insert(w);
    }
    rules = std::move(updated);
}

void ContextFreeGrammar::mergeIdenticalNonterminals() {
    bool changed;

    do {
        changed = false;

        std::map<MarkedChar, MarkedChar> mapping;
        std::map<std::set<Word>, MarkedChar> representatives;

        for (MarkedChar A : nonterminals())
            mapping[A] = A;

        // Preserve the start symbol
        if (rules.count(start))
            representatives[rules.at(start)] = start;

        for (const auto& [A, alternatives] : rules) {
            auto [it, inserted] =
                representatives.emplace(alternatives, A);

            if (!inserted && !(A == it->second)) {
                mapping[A] = it->second;
                changed = true;
            }
        }

        if (changed)
            rename(mapping);

    } while (changed);
}

void ContextFreeGrammar::reduce() {
    removeUseless();
    removeEpsilon();
    removeUnit();
    removeUseless();
}

void ContextFreeGrammar::removeLeftRecursion() {
    std::vector<MarkedChar> order;
    order.push_back(start);
    for (MarkedChar A : nonterminals()) if (!(A == start)) order.push_back(A);
    for (size_t i = 0; i < order.size(); ++i) {
        for (size_t j = 0; j < i; ++j)
            substituteLeading(order[i], order[j]);
        removeImmediateRecursion(order[i]);
    }
}

MarkedChar ContextFreeGrammar::fresh(const std::set<MarkedChar>& used) {
    for (char c = 'A'; c <= 'Z'; ++c)
        if (!used.count(MarkedChar(c))) return MarkedChar(c);
    for (int i = 1; ; ++i)
        if (!used.count(MarkedChar('A', i))) return MarkedChar('A', i);
}

void ContextFreeGrammar::removeLongRules() {
    auto used = nonterminals();
    Rules updated;
    for (const auto& [A, alternatives] : rules)
        for (const Word& w : alternatives) {
            if (w.size() <= 2) { updated[A].insert(w); continue; }
            MarkedChar current = A;
            for (size_t i = 0; i + 2 < w.size(); ++i) {
                MarkedChar next = fresh(used);
                used.insert(next);
                updated[current].insert(Word{w[i], next});
                current = next;
            }
            updated[current].insert(Word{w[w.size()-2], w.back()});
        }
    rules = std::move(updated);
}

void ContextFreeGrammar::numberNonterminals() {
    auto all = nonterminals();
    std::vector<MarkedChar> order;
    std::set<MarkedChar> seen;
    std::queue<MarkedChar> q;
    seen.insert(start);
    order.push_back(start);
    q.push(start);
    while (!q.empty()) {
        MarkedChar A = q.front(); q.pop();
        std::vector<Word> alts(rules[A].begin(), rules[A].end());
        std::stable_sort(alts.begin(), alts.end(), [&](const Word& a, const Word& b) {
            auto priority = [&](const Word& w) {
                size_t rank = appearanceOrder.size();
                for (const Symbol& x : w) {
                    if (!isNT(x)) continue;
                    auto it = std::find(appearanceOrder.begin(), appearanceOrder.end(), nt(x));
                    if (it != appearanceOrder.end())
                        rank = std::min(rank, size_t(it - appearanceOrder.begin()));
                }
                return rank;
            };
            return priority(a) < priority(b);
        });
        for (const Word& w : alts)
            for (const Symbol& x : w)
                if (isNT(x) && seen.insert(nt(x)).second) {
                    order.push_back(nt(x));
                    q.push(nt(x));
                }
    }
    for (MarkedChar A : appearanceOrder)
        if (all.count(A) && seen.insert(A).second) order.push_back(A);
    for (MarkedChar A : all)
        if (seen.insert(A).second) order.push_back(A);
    std::map<MarkedChar, MarkedChar> mapping;
    for (size_t i = 0; i < order.size(); ++i)
        mapping[order[i]] = MarkedChar('A', int(i) + 1);
    rename(mapping);
    appearanceOrder.clear();
    for (size_t i = 0; i < order.size(); ++i)
        appearanceOrder.push_back(MarkedChar('A', int(i) + 1));
}

void ContextFreeGrammar::restoreNonterminals() {
    auto all = nonterminals();
    if (all.size() > 26)
        throw std::runtime_error("Not enough uppercase letters to restore names");
    std::map<MarkedChar, MarkedChar> mapping;
    mapping[start] = MarkedChar('S');
    std::vector<MarkedChar> order;
    for (MarkedChar A : all)
        if (!(A == start)) order.push_back(A);
    // Numbered names first, by index; helpers created during conversion last.
    std::sort(order.begin(), order.end(), [](MarkedChar a, MarkedChar b) {
        if ((a.index >= 0) != (b.index >= 0)) return a.index >= 0;
        if (a.index != b.index) return a.index < b.index;
        return a.symbol < b.symbol;
    });
    char c = 'A';
    for (MarkedChar A : order) {
        if (c == 'S') ++c;
        mapping[A] = MarkedChar(c++);
    }
    rename(mapping);
}

void ContextFreeGrammar::replaceTerminalsInLongRules(bool keepFirstTerminal) {
    std::map<char, MarkedChar> helpers;
    Rules source = rules;
    for (const auto& [A, alternatives] : source) {
        std::set<Word> replaced;
        for (Word w : alternatives) {
            if (w.size() >= 2) {
                for (size_t i = keepFirstTerminal ? 1 : 0; i < w.size(); ++i) {
                    if (!isNT(w[i])) {
                        char terminal = std::get<char>(w[i]);
                        if (!helpers.count(terminal)) {
                            MarkedChar helper = fresh();
                            helpers[terminal] = helper;
                            rules[helper].insert(Word{terminal});
                        }
                        w[i] = helpers[terminal];
                    }
                }
            }
            replaced.insert(w);
        }
        rules[A] = std::move(replaced);
    }
}

void ContextFreeGrammar::expandLeadingNonterminals() {
    Rules expanded;
    std::set<MarkedChar> visiting;

    std::function<std::set<Word>(MarkedChar)> expand = [&](MarkedChar A) {
        if (expanded.count(A))
            return expanded[A];
        if (visiting.count(A))
            throw std::runtime_error("Leading recursion remains in Greibach procedure");
        visiting.insert(A);
        std::set<Word> result;
        for (const Word& w : rules[A]) {
            if (w.empty() || !isNT(w[0])) {
                result.insert(w);
            } else {
                Word tail(w.begin() + 1, w.end());
                for (const Word& prefix : expand(nt(w[0])))
                    if (!prefix.empty())
                        result.insert(append(prefix, tail));
            }
        }
        visiting.erase(A);
        expanded[A] = result;
        return result;
    };

    for (const auto& [A, alternatives] : rules) expand(A);
    rules = std::move(expanded);
}

void ContextFreeGrammar::leftFactorization() {
    bool changed;
    do {
        changed = false;
        for (auto& [A, alternatives] : rules) {
            Word prefix;
            for (auto i = alternatives.begin(); i != alternatives.end(); ++i) {
                for (auto j = std::next(i); j != alternatives.end(); ++j) {
                    auto mismatch = std::mismatch(
                        i->begin(), i->end(),
                        j->begin(), j->end()
                    );
                    Word common(i->begin(), mismatch.first);
                    if (common.size() > prefix.size())
                        prefix = common;
                }
            }
            if (prefix.empty()) continue;
            MarkedChar B = fresh();
            std::set<Word> remaining, suffixes;

            for (const Word& w : alternatives) {
                if (w.size() >= prefix.size() &&
                    std::equal(prefix.begin(), prefix.end(), w.begin())) {

                    suffixes.insert(
                        Word(w.begin() + prefix.size(), w.end())
                    );
                } else {
                    remaining.insert(w);
                }
            }
            prefix.push_back(B);
            remaining.insert(prefix);
            rules[A] = std::move(remaining);
            rules[B] = std::move(suffixes);
            changed = true;
        }
    } while (changed);
}

void ContextFreeGrammar::toChomsky() {
    reduce();
    isolateStart();
    replaceTerminalsInLongRules(/*keepFirstTerminal=*/false);
    removeLongRules();
}

void ContextFreeGrammar::toGreibach() {
    reduce();
    isolateStart();
    numberNonterminals();
    // The start is now A_1, so start-first order is also numerical order.
    removeLeftRecursion();
    removeUnit();
    removeUseless();
    expandLeadingNonterminals();
    replaceTerminalsInLongRules(/*keepFirstTerminal=*/true);
    removeUseless();
    restoreNonterminals();
    if (!isGreibach())
        throw std::runtime_error("Could not obtain Greibach normal form");
}

bool ContextFreeGrammar::isChomsky() const {
    for (const auto& [A, alternatives] : rules)
        for (const Word& w : alternatives) {
            if (w.empty()) { if (!(A == start)) return false; }
            else if (w.size() == 1) { if (isNT(w[0])) return false; }
            else if (w.size() == 2) { if (!isNT(w[0]) || !isNT(w[1])) return false; }
            else return false;
            for (const Symbol& x : w)
                if (isNT(x) && nt(x) == start) return false;
        }
    return true;
}

bool ContextFreeGrammar::isGreibach(size_t maxSuffix) const {
    for (const auto& [A, alternatives] : rules)
        for (const Word& w : alternatives) {
            if (w.empty()) { if (!(A == start)) return false; }
            else {
                if (isNT(w[0]) || w.size() - 1 > maxSuffix) return false;
                for (size_t i = 1; i < w.size(); ++i)
                    if (!isNT(w[i])) return false;
            }
            for (const Symbol& x : w)
                if (isNT(x) && nt(x) == start) return false;
        }
    return true;
}
