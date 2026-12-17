#include "LR1Analyzer.hpp"
#include <fstream>
#include <stdexcept>
#include <cctype>
#include <sstream>

namespace {
const std::string bottom = "<BOTTOM>", eof = "<EOF>";
using Row = std::vector<std::string>;
std::vector<Row> readTSV(const std::string& filename) {
    std::ifstream in(filename);
    if (!in) throw std::runtime_error("Cannot open " + filename);
    std::vector<Row> rows;
    std::string line;
    while (std::getline(in,line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        Row row;
        size_t pos = 0;
        while (true) {
            size_t end = line.find('\t',pos);
            row.push_back(line.substr(pos,end == std::string::npos ? end : end-pos));
            if (end == std::string::npos) break;
            pos = end+1;
        }
        if (!rows.empty() && row.size() != rows.front().size())
            throw std::runtime_error("Wrong number of columns in " + filename);
        rows.push_back(std::move(row));
    }
    if (rows.empty()) throw std::runtime_error("Empty file: " + filename);
    return rows;
}
bool upper(char c) { return c >= 'A' && c <= 'Z'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool nonterminalName(const std::string& s) {
    if (s.empty() || !upper(s[0])) return false;
    if (s.size() == 1) return true;
    if (s.size() < 3 || s[1] != '_') return false;
    for (size_t i = 2; i < s.size(); ++i) if (!digit(s[i])) return false;
    return true;
}
Row parseWord(const std::string& text) {
    if (text == "_") return {};
    if (text.empty()) throw std::runtime_error("Empty RHS; use _ for epsilon");
    Row result;
    for (size_t i = 0; i < text.size();) {
        size_t j = i+1;
        if (upper(text[i])) {
            if (j < text.size() && text[j] == '_') {
                ++j;
                if (j == text.size() || !digit(text[j])) throw std::runtime_error("Invalid indexed symbol: " + text);
                while (j < text.size() && digit(text[j])) ++j;
            }
        } else if (text[i] == '_' || digit(text[i]) || std::isspace(static_cast<unsigned char>(text[i]))) {
            throw std::runtime_error("Invalid RHS: " + text);
        }
        result.push_back(text.substr(i,j-i));
        i = j;
    }
    return result;
}
size_t ruleNumber(const std::string& text) {
    if (text.empty()) throw std::runtime_error("Missing rule number");
    for (char c : text) if (!digit(c)) throw std::runtime_error("Invalid rule number: " + text);
    auto n = std::stoull(text);
    if (!n || n > static_cast<size_t>(-1)) throw std::runtime_error("Invalid rule number: " + text);
    return static_cast<size_t>(n);
}
}

LR1Analyzer::Action LR1Analyzer::parseAction(const std::string& text) {
    if (text == "SHIFT") return {Command::Shift};
    if (text == "ACCEPT") return {Command::Accept};
    if (text == "ERROR") return {Command::Error};
    if (text.find(" | ") != std::string::npos) throw std::runtime_error("LR(1) conflict: " + text);
    if (text.rfind("REDUCE:",0) == 0) return {Command::Reduce,ruleNumber(text.substr(7))};
    throw std::runtime_error("Unknown action: " + text);
}

LR1Analyzer LR1Analyzer::readFromFiles(const std::string& prefix) {
    LR1Analyzer analyzer;
    auto f = readTSV(prefix + "_actions.tsv");
    auto g = readTSV(prefix + "_goto.tsv");
    auto p = readTSV(prefix + "_rules.tsv");
    if (f[0].size() < 2 || f[0][0] != "state" || g[0][0] != "state" || p[0] != Row{"id","lhs","rhs"})
        throw std::runtime_error("Wrong LR table header");
    std::set<std::string> inputs, symbols, gotoStates;
    for (size_t j = 1; j < f[0].size(); ++j) {
        const auto& x = f[0][j];
        if (!inputs.insert(x).second) throw std::runtime_error("Duplicate action column: " + x);
        if (x != eof) {
            if (x.size() != 1 || upper(x[0]) || digit(x[0]) || x[0] == '_' || std::isspace(static_cast<unsigned char>(x[0])))
                throw std::runtime_error("Invalid terminal: " + x);
            analyzer.alphabet.insert(x[0]);
        }
    }
    if (!inputs.count(eof)) throw std::runtime_error("Missing EOF column");
    for (size_t j = 1; j < g[0].size(); ++j) {
        const auto& x = g[0][j];
        if (!symbols.insert(x).second) throw std::runtime_error("Duplicate transition column: " + x);
        if (nonterminalName(x)) analyzer.nonterminals.insert(x);
        else if (x == eof || !inputs.count(x)) throw std::runtime_error("Invalid transition column: " + x);
    }
    for (char a : analyzer.alphabet)
        if (!symbols.count(std::string(1,a))) throw std::runtime_error("Missing terminal transition column");
    for (size_t i = 1; i < p.size(); ++i) {
        size_t id = ruleNumber(p[i][0]);
        auto rhs = parseWord(p[i][2]);
        if (!analyzer.nonterminals.count(p[i][1])) throw std::runtime_error("Unknown rule LHS: " + p[i][1]);
        for (const auto& x : rhs)
            if (!symbols.count(x)) throw std::runtime_error("Unknown rule symbol: " + x);
        if (!analyzer.rules.emplace(id,Production{p[i][1],std::move(rhs)}).second)
            throw std::runtime_error("Duplicate rule number");
    }
    for (size_t i = 1; i < f.size(); ++i) {
        const auto& state = f[i][0];
        if (state.empty() || state == "ERROR" || !analyzer.states.insert(state).second)
            throw std::runtime_error("Invalid or duplicate state: " + state);
        for (size_t j = 1; j < f[i].size(); ++j) {
            Action a = parseAction(f[i][j]);
            if (a.command == Command::Reduce && !analyzer.rules.count(a.rule)) throw std::runtime_error("Unknown reduction rule");
            if ((a.command == Command::Shift && f[0][j] == eof) || (a.command == Command::Accept && f[0][j] != eof))
                throw std::runtime_error("Invalid shift/accept column");
            analyzer.actions[{state,f[0][j]}] = a;
        }
    }
    if (!analyzer.states.count(bottom)) throw std::runtime_error("Missing initial state");
    for (size_t i = 1; i < g.size(); ++i) {
        const auto& state = g[i][0];
        if (!analyzer.states.count(state) || !gotoStates.insert(state).second) throw std::runtime_error("Invalid transition row: " + state);
        for (size_t j = 1; j < g[i].size(); ++j) {
            if (g[i][j] == "ERROR") continue;
            if (!analyzer.states.count(g[i][j]) || g[i][j] == bottom) throw std::runtime_error("Unknown transition target: " + g[i][j]);
            analyzer.transitions[{state,g[0][j]}] = g[i][j];
        }
    }
    if (gotoStates != analyzer.states) throw std::runtime_error("Action and transition rows differ");
    for (const auto& [key, a] : analyzer.actions)
        if (key.second != eof && ((a.command == Command::Shift) != (analyzer.transitions.count(key) != 0)))
            throw std::runtime_error("Inconsistent SHIFT and transition tables");
    return analyzer;
}

LR1Analyzer::Result LR1Analyzer::run(const std::string& input, size_t maxConfigurations) {
    lastWord = input;
    lastTrace.clear();
    reductions.clear();
    lastError.clear();
    for (char a : input) if (!alphabet.count(a)) return Result::InvalidInput;
    std::vector<std::string> stack{bottom};
    size_t pos = 0;
    while (lastTrace.size() < maxConfigurations) {
        lastTrace.push_back({pos,stack,reductions});
        std::string a = pos == input.size() ? eof : std::string(1,input[pos]);
        const std::string top = stack.back();
        Action action = actions.at({top,a});
        switch (action.command) {
        case Command::Shift:
            stack.push_back(transitions.at({top,a}));
            ++pos;
            break;
        case Command::Reduce: {
            const auto& rule = rules.at(action.rule);
            if (rule.rhs.size() >= stack.size()) {
                lastError = "Invalid reduction: stack underflow";
                return Result::Rejected;
            }
            size_t remaining = stack.size() - rule.rhs.size();
            auto target = transitions.find({stack[remaining-1],rule.lhs});
            if (target == transitions.end()) {
                lastError = "g(" + stack[remaining-1] + ", " + rule.lhs + ") = ERROR";
                return Result::Rejected;
            }
            stack.resize(remaining);
            stack.push_back(target->second);
            reductions.push_back(action.rule);
            break;
        }
        case Command::Accept:
            return Result::Accepted;
        case Command::Error:
            lastError = "f(" + top + ", " + a + ") = ERROR";
            return Result::Rejected;
        }
    }
    return Result::LimitExceeded;
}

void LR1Analyzer::printConfigurations(std::ostream& out) const {
    for (size_t i = 0; i < lastTrace.size(); ++i) {
        const auto& c = lastTrace[i];
        out << (i ? "|- (" : "(");
        for (size_t j = 0; j < c.stack.size(); ++j) out << (j ? " " : "") << c.stack[j];
        out << ", " << lastWord.substr(c.position) << eof << ", ";
        if (c.reductions.empty()) out << '_';
        for (size_t j = 0; j < c.reductions.size(); ++j) out << (j ? " " : "") << c.reductions[j];
        out << ")\n";
    }
    if (!lastError.empty()) out << lastError << '\n';
}
const std::vector<size_t>& LR1Analyzer::getDerivation() const { return reductions; }
