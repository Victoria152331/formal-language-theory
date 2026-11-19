#include "ContextFreeGrammar.hpp"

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
        std::set<MarkedChar> generating;
        bool changed;
        do {
            changed = false;
            for (const auto& [A, alternatives] : rules) {
                for (const Word& w : alternatives) {
                    bool good = true;
                    for (const Symbol& x : w)
                        if (isNT(x) && !generating.count(nt(x))) good = false;
                    if (good && generating.insert(A).second) changed = true;
                }
            }
        } while (changed);

        if (!generating.count(start)) { rules.clear(); return; }
        Rules valid;
        for (const auto& [A, alternatives] : rules) {
            if (!generating.count(A)) continue;
            for (const Word& w : alternatives) {
                bool good = true;
                for (const Symbol& x : w)
                    if (isNT(x) && !generating.count(nt(x))) good = false;
                if (good) valid[A].insert(w);
            }
        }
        rules = std::move(valid);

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

void ContextFreeGrammar::removeLongRules() {
        auto used = nonterminals();
        auto nextName = [&]() -> MarkedChar {
            for (char c = 'A'; c <= 'Z'; ++c)
                if (used.insert(MarkedChar(c)).second) return MarkedChar(c);
            for (int i = 1; ; ++i)
                if (used.insert(MarkedChar('A', i)).second)
                    return MarkedChar('A', i);
        };
        Rules updated;
        for (const auto& [A, alternatives] : rules)
            for (const Word& w : alternatives) {
                if (w.size() <= 2) { updated[A].insert(w); continue; }
                MarkedChar current = A;
                for (size_t i = 0; i + 2 < w.size(); ++i) {
                    MarkedChar next = nextName();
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

void ContextFreeGrammar::toChomsky() {
        reduce();
        isolateStart();
        std::map<char, MarkedChar> helpers;
        Rules source = rules;
        for (const auto& [A, alternatives] : source) {
            std::set<Word> replaced;
            for (Word w : alternatives) {
                if (w.size() >= 2) {
                    for (Symbol& x : w) {
                        if (!isNT(x)) {
                            char terminal = std::get<char>(x);
                            if (!helpers.count(terminal)) {
                                MarkedChar helper = fresh();
                                helpers[terminal] = helper;
                                rules[helper].insert(Word{terminal});
                            }
                            x = helpers[terminal];
                        }
                    }
                }
                replaced.insert(w);
            }
            rules[A] = std::move(replaced);
        }
        removeLongRules();
    }

void ContextFreeGrammar::toGreibach() {
        reduce();
        isolateStart();
        numberNonterminals();
        std::vector<MarkedChar> order;
        for (MarkedChar A : nonterminals()) order.push_back(A);
        std::sort(order.begin(), order.end());
        for (size_t i = 0; i < order.size(); ++i) {
            for (size_t j = 0; j < i; ++j)
                substituteLeading(order[i], order[j]);
            removeImmediateRecursion(order[i]);
        }
        removeUnit();
        removeUseless();

        std::map<MarkedChar, int> state;
        std::map<MarkedChar, std::set<Word>> memo;
        std::function<std::set<Word>(MarkedChar)> expand = [&](MarkedChar A) {
            if (state[A] == 2) return memo[A];
            if (state[A] == 1)
                throw std::runtime_error("Leading recursion remains in Greibach procedure");
            state[A] = 1;
            std::set<Word> result;
            for (const Word& w : rules[A]) {
                if (w.empty() || !isNT(w[0])) result.insert(w);
                else {
                    Word tail(w.begin() + 1, w.end());
                    for (const Word& prefix : expand(nt(w[0])))
                        if (!prefix.empty()) result.insert(append(prefix, tail));
                }
            }
            state[A] = 2;
            return memo[A] = result;
        };
        Rules expanded;
        for (const auto& [A, alternatives] : rules) expanded[A] = expand(A);
        rules = std::move(expanded);

        // After the first terminal, only nonterminals may remain.
        std::map<char, MarkedChar> helpers;
        Rules source = rules;
        for (const auto& [A, alternatives] : source) {
            std::set<Word> replaced;
            for (Word w : alternatives) {
                for (size_t i = 1; i < w.size(); ++i) {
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
                replaced.insert(w);
            }
            rules[A] = std::move(replaced);
        }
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
