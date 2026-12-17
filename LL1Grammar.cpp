#include "LL1Grammar.hpp"
#include <fstream>

LL1Grammar::LL1Grammar(const ContextFreeGrammar& grammar)
    : ContextFreeGrammar(grammar) {
    computeFirst();
    computeFollow();

    if (!isLL1()) {
        toLL1();
        computeFirst();
        computeFollow();
    }

    if (!isLL1())
        throw std::runtime_error("Could not obtain LL(1) grammar");
}

const LL1Grammar::SymbolSets& LL1Grammar::getFirst() const {
    return first;
}

const LL1Grammar::SymbolSets& LL1Grammar::getFollow() const {
    return follow;
}

LL1Grammar::LookaheadSet LL1Grammar::firstOfWord(const Word& w) const {
    LookaheadSet result;

    for (const Symbol& x : w) {
        if (!isNT(x)) {
            result.insert(std::get<char>(x));
            return result;
        }

        const auto& symbols = first.at(nt(x));
        for (const auto& a : symbols)
            if (a.has_value()) result.insert(a);

        if (!symbols.count(std::nullopt)) return result;
    }

    result.insert(std::nullopt);
    return result;
}

void LL1Grammar::computeFirst() {
    first.clear();
    for (MarkedChar A : nonterminals()) first[A];

    bool changed;
    do {
        changed = false;
        for (const auto& [A, alternatives] : getRules())
            for (const Word& w : alternatives)
                for (const auto& a : firstOfWord(w))
                    if (first[A].insert(a).second) changed = true;
    } while (changed);
}

void LL1Grammar::computeFollow() {
    follow.clear();
    for (MarkedChar A : nonterminals()) follow[A];
    follow[getStart()].insert(std::nullopt);

    bool changed;
    do {
        changed = false;
        for (const auto& [A, alternatives] : getRules()) {
            for (const Word& w : alternatives) {
                for (size_t i = 0; i < w.size(); ++i) {
                    if (!isNT(w[i])) continue;

                    MarkedChar B = nt(w[i]);
                    Word tail(w.begin() + i + 1, w.end());
                    auto symbols = firstOfWord(tail);

                    if (symbols.erase(std::nullopt))
                        symbols.insert(follow[A].begin(), follow[A].end());

                    for (const auto& a : symbols)
                        if (follow[B].insert(a).second) changed = true;
                }
            }
        }
    } while (changed);
}

LL1Grammar::LookaheadSet LL1Grammar::selectOfRule(
    MarkedChar A, const Word& w) const {
    auto select = firstOfWord(w);
    if (select.erase(std::nullopt))
        select.insert(follow.at(A).begin(), follow.at(A).end());
    return select;
}

bool LL1Grammar::isLL1() const {
    for (const auto& [A, alternatives] : getRules()) {
        LookaheadSet used;

        for (const Word& w : alternatives) {
            for (const auto& a : selectOfRule(A, w))
                if (!used.insert(a).second) return false;
        }
    }

    return true;
}

void LL1Grammar::toLL1() {
    reduce();
    removeLeftRecursion();

    removeUnit();
    removeUseless();

    expandLeadingNonterminals();
    mergeIdenticalNonterminals();

    leftFactorization();

    removeUnit();
    mergeIdenticalNonterminals();
    removeUseless();
}

void LL1Grammar::dumpTable(const std::string& filename) const {
    std::set<char> terminals;
    std::map<MarkedChar, std::map<Lookahead, std::string>> table;
    size_t ruleNumber = 0;

    // Build the nonterminal rows using SELECT sets.
    for (const auto& [A, alternatives] : getRules()) {
        for (const Word& w : alternatives) {
            for (const Symbol& x : w)
                if (!isNT(x)) terminals.insert(std::get<char>(x));

            std::string cell = std::to_string(++ruleNumber) + ":" + wordText(w);
            for (const auto& a : selectOfRule(A, w))
                if (!table[A].emplace(a, cell).second)
                    throw std::runtime_error("LL(1) table conflict");
        }
    }

    std::ofstream out(filename);
    if (!out) throw std::runtime_error("Cannot open " + filename);

    // TSV: start symbol, column headers, then rows of the table.
    out << "start=" << name(getStart()) << '\n';
    out << "stack";
    for (char a : terminals) out << '\t' << a;
    out << "\t<EOF>\n";

    for (MarkedChar A : nonterminals()) {
        out << name(A);
        const auto& row = table[A];
        for (char a : terminals) {
            auto it = row.find(a);
            out << '\t' << (it == row.end() ? "ERROR" : it->second);
        }
        auto it = row.find(std::nullopt);
        out << '\t' << (it == row.end() ? "ERROR" : it->second) << '\n';
    }

    // Terminal rows: POP only when the stack and input symbols match.
    for (char x : terminals) {
        out << x;
        for (char a : terminals)
            out << '\t' << (x == a ? "POP" : "ERROR");
        out << "\tERROR\n";
    }

    // Bottom-of-stack row: ACCEPT only at end of input.
    out << "<BOTTOM>";
    for (size_t i = 0; i < terminals.size(); ++i)
        out << "\tERROR";
    out << "\tACCEPT\n";

    out.close();
    if (!out) throw std::runtime_error("Cannot write " + filename);
}
