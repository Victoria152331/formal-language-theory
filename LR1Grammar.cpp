#include "LR1Grammar.hpp"
#include <fstream>

namespace {
std::ofstream openOutput(const std::string& file) {
    std::ofstream out(file);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    return out;
}
}

LR1Grammar::LR1Grammar(const ContextFreeGrammar& grammar,
                       const std::vector<Production>& order)
    : ContextFreeGrammar(grammar) {
    // Validate the supplied order against the source before reducing the grammar.
    if (!order.empty()) {
        Rules supplied;
        for (const auto& [A, w] : order) supplied[A].insert(w);
        if (supplied != getRules())
            throw std::runtime_error("Production order does not match grammar");
    }
    reduce();
    initProductions(order);
    computeFirst();
    computeOccurrences();
    buildStates();
    nameStates();
    buildActions();
}

void LR1Grammar::initProductions(const std::vector<Production>& order) {
    // The artificial left side of rule 0 is never used in closure.
    productions.push_back({getStart(), Word{getStart()}});
    // Keep the relative input order of surviving rules. Append any new
    // productions introduced by epsilon/unit elimination in map order.
    Rules seen;
    for (const auto& [A, w] : order) {
        auto it = getRules().find(A);
        if (it != getRules().end() && it->second.count(w) && seen[A].insert(w).second)
            productions.push_back({A, w});
    }
    for (const auto& [A, alternatives] : getRules())
        for (const Word& w : alternatives)
            if (seen[A].insert(w).second) productions.push_back({A, w});
    for (const auto& [A, w] : productions)
        for (const Symbol& x : w)
            if (!isNT(x)) terminals.insert(std::get<char>(x));
    for (MarkedChar A : nonterminals())
        if (!getRules().count(A) || getRules().at(A).empty())
            throw std::runtime_error("No productions for " + name(A));
}

LR1Grammar::FirstSet LR1Grammar::firstOfWord(const Word& w) const {
    FirstSet result;
    for (const Symbol& x : w) {
        if (!isNT(x)) {
            result.insert(std::get<char>(x));
            return result;
        }
        const auto& symbols = first.at(nt(x));
        for (auto a : symbols) if (a) result.insert(a);
        if (!symbols.count(std::nullopt)) return result;
    }
    result.insert(std::nullopt); // epsilon
    return result;
}

void LR1Grammar::computeFirst() {
    for (MarkedChar A : nonterminals()) first[A];
    bool changed;
    do {
        changed = false;
        for (const auto& [A, alternatives] : getRules())
            for (const Word& w : alternatives)
                for (auto a : firstOfWord(w))
                    if (first[A].insert(a).second) changed = true;
    } while (changed);
}

// OFIRST and OBLOW are the occurrence relations of the course notes.
// They are exported for comparison with the manual construction, not used
// as a substitute for LR(1) closure (which also handles nullable prefixes).
void LR1Grammar::computeOccurrences() {
    for (size_t i = 0; i < productions.size(); ++i)
        for (size_t j = 1; j <= productions[i].second.size(); ++j)
            ofirst[{i,j}] = {{i,j}};
    bool changed;
    do {
        changed = false;
        for (auto& [occ, reached] : ofirst) {
            const Symbol& x = productions[occ.first].second[occ.second-1];
            if (!isNT(x)) continue;
            for (size_t i = 1; i < productions.size(); ++i) {
                if (!(productions[i].first == nt(x)) || productions[i].second.empty()) continue;
                for (auto y : ofirst.at({i,1}))
                    if (reached.insert(y).second) changed = true;
            }
        }
    } while (changed);
    oblow[{0,0}] = ofirst.at({0,1});
    for (const auto& [occ, reached] : ofirst) {
        auto& next = oblow[occ];
        if (occ.second < productions[occ.first].second.size())
            next = ofirst.at({occ.first,occ.second+1});
    }
}

LR1Grammar::ItemSet LR1Grammar::closure(ItemSet items) const {
    std::queue<Item> pending;
    for (const Item& item : items) pending.push(item);
    while (!pending.empty()) {
        Item item = pending.front(); pending.pop();
        const Word& w = productions[item.rule].second;
        if (item.dot == w.size() || !isNT(w[item.dot])) continue;
        MarkedChar B = nt(w[item.dot]);
        Word tail(w.begin() + item.dot + 1, w.end());
        auto lookaheads = firstOfWord(tail);
        if (lookaheads.erase(std::nullopt)) lookaheads.insert(item.lookahead);
        for (size_t i = 1; i < productions.size(); ++i) {
            if (!(productions[i].first == B)) continue;
            for (auto a : lookaheads) {
                Item next{i,0,a};
                if (items.insert(next).second) pending.push(next);
            }
        }
    }
    return items;
}

LR1Grammar::ItemSet LR1Grammar::goTo(const ItemSet& items, const Symbol& x) const {
    ItemSet moved;
    for (const Item& item : items) {
        const Word& w = productions[item.rule].second;
        if (item.dot < w.size() && w[item.dot] == x)
            moved.insert({item.rule,item.dot+1,item.lookahead});
    }
    return closure(std::move(moved));
}

void LR1Grammar::buildStates() {
    states.push_back(closure({Item{0,0,std::nullopt}}));
    std::map<ItemSet,size_t> ids{{states.front(),0}};
    for (size_t i = 0; i < states.size(); ++i) {
        std::set<Symbol> symbols;
        for (const Item& item : states[i]) {
            const Word& w = productions[item.rule].second;
            if (item.dot < w.size()) symbols.insert(w[item.dot]);
        }
        for (const Symbol& x : symbols) {
            ItemSet next = goTo(states[i], x);
            auto [it, inserted] = ids.emplace(next, states.size());
            if (inserted) states.push_back(std::move(next));
            transitions[{i,x}] = it->second;
        }
    }
}

std::string LR1Grammar::symbolName(const Symbol& x) {
    return isNT(x) ? name(nt(x)) : std::string(1,std::get<char>(x));
}
std::string LR1Grammar::lookaheadName(Lookahead a) {
    return a ? std::string(1,*a) : "<EOF>";
}
std::string LR1Grammar::occurrenceName(Occurrence x) const {
    if (x == Occurrence{0,0}) return "<BOTTOM>";
    return symbolName(productions[x.first].second[x.second-1]) + "[" +
           std::to_string(x.first) + "," + std::to_string(x.second) + "]";
}

void LR1Grammar::nameStates() {
    std::map<std::string,size_t> counts;
    for (size_t i = 0; i < states.size(); ++i) {
        Occurrences core;
        for (const Item& item : states[i]) if (item.dot) core.insert({item.rule,item.dot});
        std::string label;
        if (i == 0) label = "<BOTTOM>";
        else {
            for (auto occ : core) {
                if (!label.empty()) label += ";";
                label += occurrenceName(occ);
            }
            if (core.size() > 1) label = "{" + label + "}";
        }
        stateNames.push_back(label);
        ++counts[label];
    }
    // Distinct LR(1) states may have identical LR(0) kernels.
    for (size_t i = 0; i < stateNames.size(); ++i)
        if (counts[stateNames[i]] > 1) stateNames[i] += "@I" + std::to_string(i);
}

void LR1Grammar::buildActions() {
    for (const auto& [key, target] : transitions)
        if (!isNT(key.second)) actions[{key.first,std::get<char>(key.second)}].insert("SHIFT");
    for (size_t i = 0; i < states.size(); ++i)
        for (const Item& item : states[i]) {
            if (item.dot != productions[item.rule].second.size()) continue;
            if (item.rule == 0) actions[{i,std::nullopt}].insert("ACCEPT");
            else actions[{i,item.lookahead}].insert("REDUCE:" + std::to_string(item.rule));
        }
}

bool LR1Grammar::isLR1() const {
    for (const auto& [key, commands] : actions)
        if (commands.size() > 1) return false;
    return true;
}

std::string LR1Grammar::actionText(size_t i, Lookahead a) const {
    auto it = actions.find({i,a});
    if (it == actions.end()) return "ERROR";
    std::string result;
    for (const auto& command : it->second) {
        if (!result.empty()) result += " | ";
        result += command;
    }
    return result;
}

void LR1Grammar::printProductions(std::ostream& out) const {
    out << "0: <START> -> " << name(getStart()) << '\n';
    for (size_t i = 1; i < productions.size(); ++i)
        out << i << ": " << name(productions[i].first) << " -> " << wordText(productions[i].second) << '\n';
}

void LR1Grammar::printConflicts(std::ostream& out) const {
    for (const auto& [key, commands] : actions)
        if (commands.size() > 1)
            out << "f(" << stateNames[key.first] << ", " << lookaheadName(key.second)
                << ") = " << actionText(key.first,key.second) << '\n';
}

void LR1Grammar::dumpTables(const std::string& prefix) const {
    auto f = openOutput(prefix + "_actions.tsv");
    auto g = openOutput(prefix + "_goto.tsv");
    auto p = openOutput(prefix + "_rules.tsv");
    auto s = openOutput(prefix + "_states.tsv");
    auto o = openOutput(prefix + "_oblow.tsv");
    auto of = openOutput(prefix + "_ofirst.tsv");
    f << "state";
    g << "state";
    for (char a : terminals) { f << '\t' << a; g << '\t' << a; }
    f << "\t<EOF>\n";
    auto nts = nonterminals();
    for (MarkedChar A : nts) g << '\t' << name(A);
    g << '\n';
    for (size_t i = 0; i < states.size(); ++i) {
        f << stateNames[i];
        for (char a : terminals) f << '\t' << actionText(i,a);
        f << '\t' << actionText(i,std::nullopt) << '\n';
        g << stateNames[i];
        auto writeTarget = [&](const Symbol& x) {
            auto it = transitions.find({i,x});
            g << '\t' << (it == transitions.end() ? "ERROR" : stateNames[it->second]);
        };
        for (char a : terminals) writeTarget(a);
        for (MarkedChar A : nts) writeTarget(A);
        g << '\n';
    }
    p << "id\tlhs\trhs\n";
    for (size_t i = 1; i < productions.size(); ++i)
        p << i << '\t' << name(productions[i].first) << '\t' << wordText(productions[i].second) << '\n';
    s << "state\trule\tlhs\tbefore_dot\tafter_dot\tlookahead\n";
    for (size_t i = 0; i < states.size(); ++i)
        for (const Item& item : states[i]) {
            const Word& w = productions[item.rule].second;
            s << stateNames[i] << '\t' << item.rule << '\t'
              << (item.rule ? name(productions[item.rule].first) : "<START>") << '\t'
              << wordText(Word(w.begin(),w.begin()+item.dot)) << '\t'
              << wordText(Word(w.begin()+item.dot,w.end())) << '\t' << lookaheadName(item.lookahead) << '\n';
        }
    o << "OBLOW";
    for (const auto& [occ, set] : ofirst) o << '\t' << occurrenceName(occ);
    o << '\n';
    auto writeOblow = [&](Occurrence x) {
        o << occurrenceName(x);
        for (const auto& [occ, set] : ofirst) o << '\t' << oblow.at(x).count(occ);
        o << '\n';
    };
    for (const auto& [occ, set] : ofirst) writeOblow(occ);
    writeOblow({0,0});
    of << "occurrence\tOFIRST\n";
    for (const auto& [occ, set] : ofirst) {
        of << occurrenceName(occ) << '\t';
        bool firstItem = true;
        for (auto x : set) {
            if (!firstItem) of << ';';
            of << occurrenceName(x);
            firstItem = false;
        }
        of << '\n';
    }
    f.close(); g.close(); p.close(); s.close(); o.close(); of.close();
}
