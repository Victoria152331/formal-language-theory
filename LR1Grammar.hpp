#pragma once
#include "ContextFreeGrammar.hpp"
#include <optional>
#include <tuple>

class LR1Grammar : private ContextFreeGrammar {
public:
    using ContextFreeGrammar::Symbol;
    using ContextFreeGrammar::Word;
    using Production = std::pair<MarkedChar, Word>;
    using Lookahead = std::optional<char>;
    using ContextFreeGrammar::toString;
    using ContextFreeGrammar::getRules;
    using ContextFreeGrammar::getStart;

    // Reduce a copy of the grammar, preserving left recursion.
    // If supplied, order contains the original productions in the desired order.
    explicit LR1Grammar(const ContextFreeGrammar& grammar,
                        const std::vector<Production>& order = {});
    bool isLR1() const;
    void printProductions(std::ostream& out) const;
    void printConflicts(std::ostream& out) const;
    void dumpTables(const std::string& prefix) const;

private:
    struct Item {
        size_t rule, dot;
        Lookahead lookahead;
        bool operator<(const Item& b) const {
            return std::tie(rule, dot, lookahead) < std::tie(b.rule, b.dot, b.lookahead);
        }
    };
    using ItemSet = std::set<Item>;
    using Occurrence = std::pair<size_t, size_t>; // rule, 1-based position; (0,0) = bottom
    using Occurrences = std::set<Occurrence>;
    using FirstSet = std::set<Lookahead>;
    std::vector<Production> productions; // rule 0 is augmented
    std::set<char> terminals;
    std::map<MarkedChar, FirstSet> first;
    std::map<Occurrence, Occurrences> ofirst, oblow;
    std::vector<ItemSet> states;
    std::vector<std::string> stateNames;
    std::map<std::pair<size_t, Symbol>, size_t> transitions;
    std::map<std::pair<size_t, Lookahead>, std::set<std::string>> actions;

    void initProductions(const std::vector<Production>& order);
    FirstSet firstOfWord(const Word& w) const;
    void computeFirst();
    void computeOccurrences();
    ItemSet closure(ItemSet items) const;
    ItemSet goTo(const ItemSet& items, const Symbol& x) const;
    void buildStates();
    void nameStates();
    void buildActions();
    std::string occurrenceName(Occurrence x) const;
    static std::string symbolName(const Symbol& x);
    static std::string lookaheadName(Lookahead a);
    std::string actionText(size_t i, Lookahead a) const;
};
