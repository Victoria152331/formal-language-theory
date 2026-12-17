#include "LL1Grammar.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

// Print FIRST or FOLLOW; nullopt has a different meaning in each set.
void printSets(const LL1Grammar::SymbolSets& sets,
               const std::string& emptySymbol) {
    for (const auto& [A, symbols] : sets) {
        std::cout << A.symbol;
        if (A.index != -1) std::cout << '_' << A.index;
        std::cout << " : {";
        bool first = true;
        for (const auto& a : symbols) {
            if (!first) std::cout << ", ";
            if (a.has_value()) std::cout << *a;
            else std::cout << emptySymbol;
            first = false;
        }
        std::cout << "}\n";
    }
}

int main(int argc, char** argv) {
    try {
        std::string file = argc > 1 ? argv[1] : "grammar.txt";
        std::ifstream in(file);
        if (!in) throw std::runtime_error("Cannot open " + file);
        std::string line;
        char start = 'S';
        std::vector<std::pair<MarkedChar,std::string>> entries;
        while (std::getline(in,line)) {
            auto comment=line.find('#');
            if (comment!=std::string::npos) line=line.substr(0,comment);
            if (line.find_first_not_of(" \t\r\n")==std::string::npos)continue;
            if (line.rfind("start=",0)==0) {
                if (line.size()!=7) throw std::runtime_error("Expected start=S");
                start=line[6];
                continue;
            }
            auto pos=line.find("->");
            if (pos==std::string::npos) throw std::runtime_error("Expected -> in: " + line);
            std::string left=line.substr(0,pos);
            left.erase(0,left.find_first_not_of(" \t"));
            left.erase(left.find_last_not_of(" \t")+1);
            if (left.empty() || left[0]<'A'||left[0]>'Z') throw std::runtime_error("Wrong LHS");
            MarkedChar A(left[0]);
            if (left.size()>1) {
                if (left[1]!='_' || left.size()<3) throw std::runtime_error("Wrong indexed LHS");
                A.index=std::stoi(left.substr(2));
            }
            entries.push_back({A,line.substr(pos+2)});
        }
        ContextFreeGrammar original{MarkedChar(start)};
        for (auto& rule:entries)original.addRule(rule.first,rule.second);
        std::cout << "Original grammar:\n" << original.toString() << "\n";
        LL1Grammar ll(original);
        std::cout << "LL(1) grammar:\n" << ll.toString()
                  << "Check: " << (ll.isLL1() ? "OK" : "FAILED") << "\n\n";

        std::cout << "FIRST:\n";
        printSets(ll.getFirst(), "_");

        std::cout << "\nFOLLOW:\n";
        printSets(ll.getFollow(), "<EOF>");

        std::string tableFile = argc > 2 ? argv[2] : "ll1_table.txt";
        ll.dumpTable(tableFile);
        std::cout << "\nM table saved to " << tableFile << '\n';
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
