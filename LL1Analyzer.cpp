#include "LL1Analyzer.hpp"
#include <charconv>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace {
const std::string EOF_SYMBOL = "<EOF>";
const std::string BOTTOM = "^";

bool isUpper(char c) { return c >= 'A' && c <= 'Z'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool isTerminal(const std::string& s) {
    return s.size() == 1 && !isUpper(s[0]) && !isDigit(s[0]) &&
           s[0] != '_' && !std::isspace(static_cast<unsigned char>(s[0]));
}

bool isNonterminal(const std::string& s) {
    if (s.empty() || !isUpper(s[0])) return false;
    if (s.size() == 1) return true;
    if (s.size() < 3 || s[1] != '_') return false;
    for (std::size_t i = 2; i < s.size(); ++i)
        if (!isDigit(s[i])) return false;
    return true;
}

std::vector<std::string> splitRow(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t begin = 0;
    for (;;) {
        auto end = line.find('\t', begin);
        fields.push_back(line.substr(begin, end - begin));
        if (end == std::string::npos) return fields;
        begin = end + 1;
    }
}

std::vector<std::string> parseWord(const std::string& word) {
    if (word == "_") return {};
    if (word.empty()) throw std::runtime_error("Empty replacement; use _");

    std::vector<std::string> result;
    for (std::size_t i = 0; i < word.size();) {
        std::size_t j = i + 1;
        if (isUpper(word[i]) && j < word.size() && word[j] == '_') {
            ++j;
            while (j < word.size() && isDigit(word[j])) ++j;
        }
        std::string symbol = word.substr(i, j - i);
        if (!isTerminal(symbol) && !isNonterminal(symbol))
            throw std::runtime_error("Invalid symbol in replacement: " + word);
        result.push_back(symbol);
        i = j;
    }
    return result;
}
}

LL1Analyzer::Cell LL1Analyzer::parseCell(const std::string& text) {
    if (text == "POP") return {Command::Pop, 0, {}};
    if (text == "ACCEPT") return {Command::Accept, 0, {}};
    if (text == "ERROR") return {Command::Error, 0, {}};

    auto colon = text.find(':');
    if (colon == std::string::npos)
        throw std::runtime_error("Invalid table cell: " + text);
    std::size_t number = 0;
    auto end = text.data() + colon;
    auto parsed = std::from_chars(text.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end || number == 0)
        throw std::runtime_error("Invalid rule number: " + text);

    return {Command::Rule, number, parseWord(text.substr(colon + 1))};
}

LL1Analyzer LL1Analyzer::readFromFile(const std::string& filename) {
    std::ifstream in(filename);
    if (!in) throw std::runtime_error("Cannot open " + filename);

    // Keep all TSV delimiters, removing only a possible CR from CRLF.
    auto readLine = [&](std::string& line) {
        if (!std::getline(in, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };

    LL1Analyzer analyzer;
    std::string line;
    if (!readLine(line) || line.rfind("start=", 0) != 0 ||
        !isNonterminal(line.substr(6)))
        throw std::runtime_error("Expected start=<nonterminal>");
    analyzer.start = line.substr(6);

    if (!readLine(line)) throw std::runtime_error("Missing table header");
    auto header = splitRow(line);
    if (header.size() < 2 || header.front() != "stack" || header.back() != EOF_SYMBOL)
        throw std::runtime_error("Invalid table header");
    for (std::size_t i = 1; i + 1 < header.size(); ++i) {
        if (!isTerminal(header[i]) || !analyzer.alphabet.insert(header[i][0]).second)
            throw std::runtime_error("Invalid or duplicate input symbol: " + header[i]);
    }

    std::set<std::string> rows;
    std::map<std::size_t, std::pair<std::string, Stack>> productions;
    while (readLine(line)) {
        if (line.empty()) continue;
        auto fields = splitRow(line);
        if (fields.size() != header.size())
            throw std::runtime_error("Wrong number of cells in row: " + line);
        const std::string& top = fields.front();
        bool terminal = isTerminal(top) && analyzer.alphabet.count(top[0]);
        if ((!terminal && !isNonterminal(top) && top != BOTTOM) || !rows.insert(top).second)
            throw std::runtime_error("Invalid or duplicate stack symbol: " + top);

        for (std::size_t i = 1; i < fields.size(); ++i) {
            Cell cell = parseCell(fields[i]);
            if (terminal || top == BOTTOM) {
                Command expected = terminal && top == header[i] ? Command::Pop :
                    top == BOTTOM && header[i] == EOF_SYMBOL ? Command::Accept : Command::Error;
                if (cell.command != expected)
                    throw std::runtime_error("Invalid command in row: " + top);
            } else if (cell.command == Command::Rule) {
                auto production = std::make_pair(top, cell.replacement);
                auto [it, inserted] = productions.emplace(cell.ruleNumber, production);
                if (!inserted && it->second != production)
                    throw std::runtime_error("Inconsistent rule number: " + fields[i]);
            } else if (cell.command != Command::Error) {
                throw std::runtime_error("Expected a production or ERROR in row: " + top);
            }
            analyzer.table.emplace(std::make_pair(top, header[i]), std::move(cell));
        }
    }
    if (in.bad()) throw std::runtime_error("Cannot read " + filename);

    if (!rows.count(analyzer.start) || !rows.count(BOTTOM))
        throw std::runtime_error("Missing start or bottom row");
    for (char a : analyzer.alphabet)
        if (!rows.count(std::string(1, a)))
            throw std::runtime_error("Missing terminal row: " + std::string(1, a));
    for (const auto& [key, cell] : analyzer.table)
        for (const auto& symbol : cell.replacement)
            if (!rows.count(symbol))
                throw std::runtime_error("Unknown replacement symbol: " + symbol);

    return analyzer;
}

LL1Analyzer::Result LL1Analyzer::run(const std::string& input,
                                     std::size_t maxConfigurations) {
    lastWord = input;
    lastTrace.clear();
    lastDerivation.clear();
    for (char c : input)
        if (!alphabet.count(c)) return lastResult = Result::InvalidInput;

    if (maxConfigurations == 0) return lastResult = Result::LimitExceeded;
    Stack stack = {BOTTOM, start};
    std::size_t pos = 0;
    lastTrace.push_back({pos, stack, 0});

    while (true) {
        std::string lookahead = pos < input.size() ? std::string(1, input[pos]) : EOF_SYMBOL;
        const Cell& cell = table.at({stack.back(), lookahead});

        if (cell.command == Command::Accept) return lastResult = Result::Accepted;
        if (cell.command == Command::Error) return lastResult = Result::Rejected;
        if (lastTrace.size() >= maxConfigurations) return lastResult = Result::LimitExceeded;

        stack.pop_back();
        if (cell.command == Command::Pop) {
            ++pos; // consume input only on POP
        } else {
            // The leftmost symbol of the production must become the stack top.
            for (auto it = cell.replacement.rbegin(); it != cell.replacement.rend(); ++it)
                stack.push_back(*it);
            lastDerivation.push_back(cell.ruleNumber);
        }
        lastTrace.push_back({pos, stack, cell.ruleNumber});
    }
}

void LL1Analyzer::printConfigurations(std::ostream& out) const {
    std::vector<std::size_t> derivation;
    for (std::size_t i = 0; i < lastTrace.size(); ++i) {
        const auto& c = lastTrace[i];
        if (c.ruleNumber) derivation.push_back(c.ruleNumber);
        out << (i == 0 ? "" : "|- ") << "("
            << (c.position == lastWord.size() ? "_" : lastWord.substr(c.position)) << ", ";
        for (auto it = c.stack.rbegin(); it != c.stack.rend(); ++it) out << *it;
        out << ", ";
        if (derivation.empty()) out << '_';
        for (std::size_t j = 0; j < derivation.size(); ++j) {
            if (j) out << ' ';
            out << derivation[j];
        }
        out << ")\n";
    }
    if (lastResult == Result::Rejected && !lastTrace.empty()) {
        const auto& c = lastTrace.back();
        out << "M(" << c.stack.back() << ", "
            << (c.position == lastWord.size() ? EOF_SYMBOL : lastWord.substr(c.position, 1))
            << ") = ERROR\n";
    }
}

const std::vector<std::size_t>& LL1Analyzer::getDerivation() const {
    return lastDerivation;
}
