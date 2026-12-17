#pragma once
#include "ContextFreeGrammar.hpp"
#include <optional>

class LL1Grammar : private ContextFreeGrammar {
public:
    using ContextFreeGrammar::Symbol;
    using ContextFreeGrammar::Word;
    using ContextFreeGrammar::Rules;

    // nullopt means epsilon in FIRST, end of input in FOLLOW.
    using Lookahead = std::optional<char>;
    using LookaheadSet = std::set<Lookahead>;
    using SymbolSets = std::map<MarkedChar, LookaheadSet>;

private:
    SymbolSets first;
    SymbolSets follow;

    LookaheadSet firstOfWord(const Word& w) const;
    LookaheadSet selectOfRule(MarkedChar A, const Word& w) const;
    void computeFirst();
    void computeFollow();
    void toLL1();

public:
    explicit LL1Grammar(const ContextFreeGrammar& grammar);

    using ContextFreeGrammar::getRules;
    using ContextFreeGrammar::getStart;
    using ContextFreeGrammar::toString;

    const SymbolSets& getFirst() const;
    const SymbolSets& getFollow() const;

    bool isLL1() const;
    void dumpTable(const std::string& filename) const;
};
