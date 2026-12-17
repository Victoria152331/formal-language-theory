#pragma once
#include <cstddef>
#include <map>
#include <ostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

class LL1Analyzer {
public:
    enum class Result { Accepted, Rejected, InvalidInput, LimitExceeded };

private:
    enum class Command { Rule, Pop, Accept, Error };
    // Terminals are one-character strings, nonterminals may have indices.
    using Stack = std::vector<std::string>;

    struct Cell {
        Command command;
        std::size_t ruleNumber = 0;
        Stack replacement; // leftmost symbol is the new stack top
    };

    struct Configuration {
        std::size_t position;
        Stack stack; // stack.back() is the top
        std::size_t ruleNumber; // 0 if no production was applied
    };

    std::string start;
    std::set<char> alphabet;
    std::map<std::pair<std::string, std::string>, Cell> table;

    std::string lastWord;
    std::vector<Configuration> lastTrace;
    std::vector<std::size_t> lastDerivation;
    Result lastResult = Result::Rejected;

    LL1Analyzer() = default;
    static Cell parseCell(const std::string& text);

public:
    static LL1Analyzer readFromFile(const std::string& filename);
    Result run(const std::string& input, std::size_t maxConfigurations = 100000);
    void printConfigurations(std::ostream& out) const;
    const std::vector<std::size_t>& getDerivation() const;
};
