#include "LR1Grammar.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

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
        std::vector<LR1Grammar::Production> order;
        for (const auto& [A, alternatives] : entries) {
            original.addRule(A, alternatives);
            // Reuse the existing grammar parser and preserve production order.
            std::stringstream ss(alternatives);
            std::string rhs;
            while (std::getline(ss,rhs,'|')) {
                ContextFreeGrammar single{MarkedChar(start)};
                single.addRule(A,rhs);
                for (const auto& w : single.getRules().at(A)) order.push_back({A,w});
            }
        }
        std::cout << "Original grammar:\n" << original.toString() << "\n";
        LR1Grammar lr(original,order);
        std::cout << "Reduced grammar (left recursion preserved):\n" << lr.toString() << "\n";
        std::cout << "Numbered productions:\n";
        lr.printProductions(std::cout);
        std::string prefix = argc > 2 ? argv[2] : "lr1";
        lr.dumpTables(prefix);
        std::cout << "\nLR(1) check: " << (lr.isLR1() ? "OK" : "FAILED") << '\n';
        std::cout << "Tables saved with prefix " << prefix << "_\n";
        if (!lr.isLR1()) {
            lr.printConflicts(std::cout);
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
