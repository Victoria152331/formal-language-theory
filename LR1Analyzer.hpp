#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include <ostream>

class LR1Analyzer {
public:
    enum class Result { Accepted, Rejected, InvalidInput, LimitExceeded };
    static LR1Analyzer readFromFiles(const std::string& prefix);
    Result run(const std::string& input, size_t maxConfigurations = 100000);
    void printConfigurations(std::ostream& out) const;
    const std::vector<size_t>& getDerivation() const; // reductions, reverse rightmost derivation

private:
    enum class Command { Shift, Reduce, Accept, Error };
    struct Action { Command command; size_t rule = 0; };
    struct Production { std::string lhs; std::vector<std::string> rhs; };
    struct Configuration {
        size_t position;
        std::vector<std::string> stack; // bottom on the left, top on the right
        std::vector<size_t> reductions;
    };
    std::set<char> alphabet;
    std::set<std::string> states, nonterminals;
    std::map<std::pair<std::string,std::string>, Action> actions;
    std::map<std::pair<std::string,std::string>, std::string> transitions;
    std::map<size_t,Production> rules;
    std::string lastWord, lastError;
    std::vector<Configuration> lastTrace;
    std::vector<size_t> reductions;
    static Action parseAction(const std::string& text);
};
