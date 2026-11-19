#include "PushdownAutomaton.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace {
std::string trim(std::string s) {
    auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}
std::string name(MarkedChar c) {
    return std::string(1,c.symbol) + (c.index == -1 ? "" : "_" + std::to_string(c.index));
}
MarkedChar parseMarked(const std::string& s) {
    if (s.empty() || s[0] < 'A' || s[0] > 'Z')
        throw std::runtime_error("Expected uppercase stack symbol: " + s);
    if (s.size() == 1) return MarkedChar(s[0]);
    if (s.size() < 3 || s[1] != '_')
        throw std::runtime_error("Invalid stack symbol: " + s);
    for (size_t i=2; i<s.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(s[i])))
            throw std::runtime_error("Invalid stack index: " + s);
    return MarkedChar(s[0], std::stoi(s.substr(2)));
}
std::vector<MarkedChar> parseStack(const std::string& value) {
    if (value == "_") return {};
    std::vector<MarkedChar> result;
    for (size_t i=0; i<value.size();) {
        if (value[i] < 'A' || value[i] > 'Z')
            throw std::runtime_error("Wrong stack word: " + value);
        size_t j = i+1;
        if (j < value.size() && value[j] == '_') {
            ++j;
            if (j == value.size() || !std::isdigit(static_cast<unsigned char>(value[j])))
                throw std::runtime_error("Wrong indexed name: " + value);
            while (j < value.size() && std::isdigit(static_cast<unsigned char>(value[j]))) ++j;
        }
        result.push_back(parseMarked(value.substr(i,j-i)));
        i = j;
    }
    return result;
}
std::string printStack(const std::vector<MarkedChar>& v) {
    if (v.empty()) return "_";
    std::string out;
    for (auto c : v) out += name(c);
    return out;
}
std::string tight(std::string s) {
    s.erase(std::remove_if(s.begin(),s.end(),[](unsigned char c){return std::isspace(c);}),s.end());
    return s;
}
}

PushdownAutomaton::PushdownAutomaton(
    const std::set<char>& qs, const std::set<char>& t,
    const std::set<MarkedChar>& gamma, char q0, MarkedChar z0,
    const std::set<char>& finals)
    : states(qs), alphabet(t), stackAlphabet(gamma), initialState(q0),
      initialStackSymbol(z0), finalStates(finals), acceptByEmptyStack(finals.empty()) {
    if (!states.count(initialState) || !stackAlphabet.count(initialStackSymbol))
        throw std::runtime_error("Unknown initial state or initial stack symbol");
    for (char f : finalStates)
        if (!states.count(f)) throw std::runtime_error("Unknown final state");
    if (alphabet.count('_')) throw std::runtime_error("_ is reserved for epsilon");
}

void PushdownAutomaton::addTransition(char state, char input, MarkedChar top,
                                     char nextState, const std::vector<MarkedChar>& replacement) {
    if (!states.count(state) || !states.count(nextState) || !stackAlphabet.count(top))
        throw std::runtime_error("Unknown state or stack symbol in transition");
    if (input != '_' && !alphabet.count(input))
        throw std::runtime_error("Unknown input symbol in transition");
    for (auto x : replacement)
        if (!stackAlphabet.count(x)) throw std::runtime_error("Unknown replacement stack symbol");
    delta[{state,input,top}].push_back({nextState,replacement});
}

PushdownAutomaton::Result PushdownAutomaton::run(const std::string& input, size_t maxConfigurations) {
    lastWord=input;
    lastTrace.clear();
    for (char c : input) {
        if (!alphabet.count(c)) {
            lastResult = Result::InvalidInput;
            return lastResult;
        }
    }
    struct Node { char q; size_t pos; std::vector<MarkedChar> stack; int prev; };
    std::vector<Node> nodes;
    std::queue<int> work;
    std::set<std::tuple<char,size_t,std::vector<MarkedChar>>> seen;
    auto add = [&](char q,size_t pos,std::vector<MarkedChar> s,int prev) {
        if (!seen.insert({q,pos,s}).second) return;
        int id = static_cast<int>(nodes.size());
        nodes.push_back({q,pos,std::move(s),prev});
        work.push(id);
    };
    add(initialState,0,{initialStackSymbol},-1);
    int best = 0; // most advanced branch, to show a trace if rejected
    while (!work.empty()) {
        if (nodes.size() > maxConfigurations) {
            lastResult=Result::LimitExceeded;
            return lastResult;
        }
        int id=work.front(); work.pop();
        // Copy: adding nodes may reallocate the vector.
        Node current=nodes[id];
        if (current.pos > nodes[best].pos) best = id;
        bool accepted = (current.pos == input.size()) &&
            (acceptByEmptyStack ? current.stack.empty() : finalStates.count(current.q)>0);
        if (accepted) {
            std::vector<Configuration> reversed;
            for (int i=id;i!=-1;i=nodes[i].prev)
                reversed.push_back({nodes[i].q,nodes[i].pos,nodes[i].stack,nodes[i].prev});
            lastTrace.assign(reversed.rbegin(),reversed.rend());
            lastResult=Result::Accepted;
            return lastResult;
        }
        if (current.stack.empty()) continue;
        MarkedChar top=current.stack.back();
        auto apply = [&](char consumed) {
            auto it=delta.find({current.q,consumed,top});
            if (it==delta.end()) return;
            for (const Choice& choice : it->second) {
                std::vector<MarkedChar> s=current.stack;
                s.pop_back();
                // Replacement is written with its top on the left.
                for (auto rit=choice.replacement.rbegin();rit!=choice.replacement.rend();++rit)
                    s.push_back(*rit);
                add(choice.nextState,current.pos+(consumed=='_'?0:1),s,id);
            }
        };
        apply('_');
        if (current.pos<input.size()) apply(input[current.pos]);
    }
    std::vector<Configuration> reversed;
    for (int i=best;i!=-1;i=nodes[i].prev)
        reversed.push_back({nodes[i].q,nodes[i].pos,nodes[i].stack,nodes[i].prev});
    lastTrace.assign(reversed.rbegin(),reversed.rend());
    lastResult=Result::Rejected;
    return lastResult;
}

void PushdownAutomaton::printConfigurations(std::ostream& out) const {
    if (lastTrace.empty()) return;
    if (lastResult == Result::Rejected)
        out << "One rejected branch (no accepting path):\n";
    for (size_t i=0;i<lastTrace.size();++i) {
        const Configuration& c=lastTrace[i];
        std::vector<MarkedChar> readable(c.stack.rbegin(),c.stack.rend());
        out << (i==0 ? "" : "|- ") << "(" << c.state << ", "
            << (c.position==lastWord.size()?"_":lastWord.substr(c.position))
            << ", " << printStack(readable) << ")\n";
    }
}

void PushdownAutomaton::print(std::ostream& out) const {
    out << "States: "; for (char x:states) out << x << " ";
    out << "\nAlphabet: "; for(char x:alphabet) out << x << " ";
    out << "\nInitial: " << initialState << "\nStack start: " << name(initialStackSymbol);
    out << "\nFinals: "; for(char x:finalStates) out << x << " ";
    out << "\nMode: " << (acceptByEmptyStack?"empty stack":"final state") << "\n";
    for (auto const& [key,choices]:delta)
        for (auto const& x:choices)
            out << "delta(" << key.state << "," << key.input << "," << name(key.top)
                << ") = (" << x.nextState << "," << printStack(x.replacement) << ")\n";
}

PushdownAutomaton PushdownAutomaton::readFromFile(const std::string& filename) {
    std::ifstream in(filename);
    if (!in) throw std::runtime_error("Cannot open " + filename);
    std::set<char> qs,t,finals;
    std::set<MarkedChar> gamma;
    char start='\0';
    MarkedChar z0;
    bool hasZ0=false;
    std::vector<std::string> transitions;
    std::string line;
    int row=0;
    while(std::getline(in,line)) {
        ++row;
        auto comment=line.find('#');
        if(comment!=std::string::npos) line=line.substr(0,comment);
        line=trim(line);
        if(line.empty())continue;
        auto p=line.find('=');
        if(p!=std::string::npos) {
            std::string key=trim(line.substr(0,p)),val=trim(line.substr(p+1));
            if(key=="states" || key=="alphabet" || key=="finals") {
                val=tight(val);
                auto *dest=key=="states"?&qs:key=="alphabet"?&t:&finals;
                for(char c:val) if(c!=',')dest->insert(c);
            } else if(key=="stack") {
                for (auto s : parseStack(tight(val))) gamma.insert(s);
            } else if(key=="start") {
                if(tight(val).size()!=1) throw std::runtime_error("Start state must be char");
                start=tight(val)[0];
            } else if(key=="initial_stack") {
                z0=parseMarked(tight(val));hasZ0=true;
            } else throw std::runtime_error("Unknown field: " + key);
        } else {
            transitions.push_back(line);
        }
    }
    if(!start || !hasZ0) throw std::runtime_error("Missing start or initial_stack");
    PushdownAutomaton automaton(qs,t,gamma,start,z0,finals);
    for (const std::string& s : transitions) {
        // Example: q a S -> q AB  (one alternative per line)
        std::istringstream ss(s);
        std::string from,input,top,arrow,to,repl,extra;
        if(!(ss>>from>>input>>top>>arrow>>to>>repl) || ss>>extra || arrow!="->" ||
           from.size()!=1 || input.size()!=1 || to.size()!=1)
            throw std::runtime_error("Invalid transition: " + s);
        automaton.addTransition(from[0],input[0],parseMarked(top),to[0],parseStack(repl));
    }
    return automaton;
}
