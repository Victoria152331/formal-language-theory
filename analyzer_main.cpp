#include "LL1Analyzer.hpp"
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    try {
        std::string file = argc > 1 ? argv[1] : "ll1_table.txt";
        auto analyzer = LL1Analyzer::readFromFile(file);
        std::cout << "Enter a word (type exit to quit):\n";
        std::string word;
        while (std::cout << "> " && std::cin >> word) {
            if (word == "exit") break;
            if (word == "_") word.clear();
            auto result = analyzer.run(word);
            switch (result) {
                case LL1Analyzer::Result::Accepted:
                    std::cout << "Допущено\n";
                    analyzer.printConfigurations(std::cout);
                    break;
                case LL1Analyzer::Result::Rejected:
                    std::cout << "Недопущено\n";
                    analyzer.printConfigurations(std::cout);
                    break;
                case LL1Analyzer::Result::InvalidInput:
                    std::cout << "Неправильный ввод\n";
                    break;
                case LL1Analyzer::Result::LimitExceeded:
                    std::cout << "Не удалось определить (лимит конфигураций)\n";
                    analyzer.printConfigurations(std::cout);
                    break;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
