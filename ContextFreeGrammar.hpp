#pragma once
#include "MarkedChar.hpp"
#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include <ostream>

class ContextFreeGrammar {
public:
    using Symbol = std::variant<char, MarkedChar>;
    using Word = std::vector<Symbol>;
    using Rules = std::map<MarkedChar, std::set<Word>>;

private:
    Rules rules;
    MarkedChar start;
    std::vector<MarkedChar> appearanceOrder;

protected:
    static bool isNT(const Symbol& s) {
        return std::holds_alternative<MarkedChar>(s);
    }

    static MarkedChar nt(const Symbol& s) {
        return std::get<MarkedChar>(s);
    }

private:
    static bool isUnit(const Word& w) {
        return w.size() == 1 && isNT(w[0]);
    }

    static Word append(Word a, const Word& b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    }

protected:
    static std::string name(MarkedChar x) {
        std::string result(1, x.symbol);
        if (x.index != -1) result += "_" + std::to_string(x.index);
        return result;
    }

    static std::string wordText(const Word& w) {
        if (w.empty()) return "_";
        std::string result;
        for (const auto& x : w)
            result += isNT(x) ? name(nt(x)) : std::string(1, std::get<char>(x));
        return result;
    }

private:
    static Word parseWord(const std::string& s) {
        Word w;
        std::string compact;
        for (char c : s)
            if (!std::isspace(static_cast<unsigned char>(c))) compact += c;
        if (compact == "_") return w;
        if (compact.empty()) throw std::runtime_error("Empty right-hand side. Use _ for epsilon");

        for (size_t i = 0; i < compact.size(); ++i) {
            char c = compact[i];
            if (c >= 'A' && c <= 'Z') {
                int index = -1;
                if (i + 1 < compact.size() && compact[i + 1] == '_') {
                    i += 2;
                    if (i >= compact.size() || !std::isdigit(static_cast<unsigned char>(compact[i])))
                        throw std::runtime_error("Expected index after _");
                    index = 0;
                    while (i < compact.size() && std::isdigit(static_cast<unsigned char>(compact[i]))) {
                        index = index * 10 + (compact[i] - '0');
                        ++i;
                    }
                    --i;
                }
                w.push_back(MarkedChar(c, index));
            } else {
                if (c == '_' || std::isdigit(static_cast<unsigned char>(c)))
                    throw std::runtime_error("Invalid symbol in rule: " + compact);
                w.push_back(c);
            }
        }
        return w;
    }

protected:
    std::set<MarkedChar> nonterminals() const {
        std::set<MarkedChar> result = {start};
        for (const auto& [A, alternatives] : rules) {
            result.insert(A);
            for (const Word& w : alternatives)
                for (const Symbol& x : w)
                    if (isNT(x)) result.insert(nt(x));
        }
        return result;
    }

private:
    static MarkedChar fresh(const std::set<MarkedChar>& used);

    MarkedChar fresh() const {
        return fresh(nonterminals());
    }

    void rename(const std::map<MarkedChar, MarkedChar>& mapping) {
        Rules updated;
        for (const auto& [A, alternatives] : rules) {
            MarkedChar lhs = mapping.at(A);
            for (Word w : alternatives) {
                for (Symbol& x : w)
                    if (isNT(x)) x = mapping.at(nt(x));
                updated[lhs].insert(w);
            }
        }
        start = mapping.at(start);
        rules = std::move(updated);
    }

    void substituteLeading(MarkedChar A, MarkedChar B) {
        if (A == B || !rules.count(A)) return;
        auto source = rules[B];
        std::set<Word> updated;
        for (const Word& w : rules[A]) {
            if (!w.empty() && isNT(w[0]) && nt(w[0]) == B) {
                Word suffix(w.begin() + 1, w.end());
                for (const Word& rhs : source)
                    updated.insert(append(rhs, suffix));
            } else updated.insert(w);
        }
        rules[A] = std::move(updated);
    }

    void removeImmediateRecursion(MarkedChar A) {
        if (!rules.count(A)) return;
        std::set<Word> alphas, betas;
        for (const Word& w : rules[A]) {
            if (!w.empty() && isNT(w[0]) && nt(w[0]) == A) {
                Word tail(w.begin() + 1, w.end());
                if (!tail.empty()) alphas.insert(tail); // A -> A can be dropped
            } else betas.insert(w);
        }
        if (alphas.empty()) { rules[A] = betas; return; }
        if (betas.empty()) { rules[A].clear(); return; }

        // Special case discussed in class: A -> A alpha_i | alpha_i.
        bool terminalAlphas = true;
        for (const Word& alpha : alphas)
            for (const Symbol& x : alpha)
                if (isNT(x)) terminalAlphas = false;
        if (alphas == betas && terminalAlphas) {
            std::set<Word> result = betas;
            for (Word alpha : alphas) {
                alpha.push_back(A);
                result.insert(alpha);
            }
            rules[A] = std::move(result);
            return;
        }

        MarkedChar Z = fresh();
        std::set<Word> newA, newZ;
        for (const Word& beta : betas) {
            newA.insert(beta);
            Word w = beta;
            w.push_back(Z);
            newA.insert(w);
        }
        for (const Word& alpha : alphas) {
            newZ.insert(alpha);
            Word w = alpha;
            w.push_back(Z);
            newZ.insert(w);
        }
        rules[A] = std::move(newA);
        rules[Z] = std::move(newZ);
    }

    // When S occurs on a RHS, introduce a separate start symbol.
    void isolateStart() {
        bool occurs = false;
        for (const auto& [A, alternatives] : rules)
            for (const Word& w : alternatives)
                for (const Symbol& x : w)
                    if (isNT(x) && nt(x) == start) occurs = true;
        if (!occurs) return;
        MarkedChar old = start;
        start = fresh();
        rules[start].insert(Word{old});
        removeUnit();
    }

    void removeNonGenerating();
    void removeUnreachable();

    // Chomsky: replace all terminals in long rules; Greibach: keep the first.
    void replaceTerminalsInLongRules(bool keepFirstTerminal);

protected:
    void expandLeadingNonterminals();

public:
    explicit ContextFreeGrammar(MarkedChar startSymbol = MarkedChar('S'));

    // The only way to add productions: addRule('S', "aAB | zF").
    void addRule(MarkedChar A, const std::string& alternatives);

    const Rules& getRules() const;
    MarkedChar getStart() const;

    std::string toString() const;

    // Remove non-generating symbols, then unreachable symbols.
    void removeUseless();

    void removeEpsilon();

    void removeUnit();
    
    void mergeIdenticalNonterminals();

    void reduce();

    void removeLeftRecursion();

    void removeLongRules();

    void leftFactorization();

    // Number by first appearance during expansion of sentential forms.
    // Explore reachable productions breadth-first; break ties by the order
    // in which nonterminals were read from the input file.
    void numberNonterminals();

    // Renaming only: A_1, A_2, ... -> S, A, B, C, ...
    // Old names are intentionally not remembered.
    void restoreNonterminals();

    void toChomsky();

    // Procedure of Greibach: number, substitute lower/equal leading indices,
    // eliminate immediate recursion, expand leading nonterminals, restore letters.
    void toGreibach();

    bool isChomsky() const;

    bool isGreibach(size_t maxSuffix = static_cast<size_t>(-1)) const;
};
