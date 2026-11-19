#pragma once
#include "MarkedChar.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>
#include <ostream>

class PushdownAutomaton {
public:
    // _ in an input file means epsilon (empty input or empty replacement).
    enum class Result { Accepted, Rejected, InvalidInput, LimitExceeded };

private:
    struct Key {
        char state;
        char input;
        MarkedChar top;
        bool operator<(const Key& b) const {
            if (state != b.state) return state < b.state;
            if (input != b.input) return input < b.input;
            return top < b.top;
        }
    };
    struct Choice {
        char nextState;
        std::vector<MarkedChar> replacement;
    };
    struct Configuration {
        char state;
        size_t position;
        std::vector<MarkedChar> stack; // stack top is stack.back()
        int previous;
    };

    std::set<char> states, alphabet;
    std::set<MarkedChar> stackAlphabet;
    char initialState = 'q';
    MarkedChar initialStackSymbol = MarkedChar('S');
    std::set<char> finalStates;
    bool acceptByEmptyStack = true;
    std::map<Key, std::vector<Choice>> delta;

    std::vector<Configuration> lastTrace;
    std::string lastWord;
    Result lastResult = Result::Rejected;

public:
    PushdownAutomaton(const std::set<char>& states,
                      const std::set<char>& alphabet,
                      const std::set<MarkedChar>& stackAlphabet,
                      char initialState, MarkedChar initialStackSymbol,
                      const std::set<char>& finalStates);

    void addTransition(char state, char input, MarkedChar top,
                       char nextState, const std::vector<MarkedChar>& replacement);
    Result run(const std::string& input, size_t maxConfigurations = 100000);
    void print(std::ostream& out) const;
    void printConfigurations(std::ostream& out) const;

    // Read automaton from text file; one transition per line.
    static PushdownAutomaton readFromFile(const std::string& filename);
};
