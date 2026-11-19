#include "PushdownAutomaton.hpp"
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    try {
        std::string file = argc > 1 ? argv[1] : "automaton.txt";
        auto automaton = PushdownAutomaton::readFromFile(file);
        std::cout << "Enter a word (type exit to quit):\n";
        std::string word;
        while (std::cout << "> " && std::cin >> word) {
            if (word == "exit") break;
            if (word == "_") word.clear();
            auto result = automaton.run(word);
            switch (result) {
                case PushdownAutomaton::Result::Accepted:
                    std::cout << "Допущено\n";
                    automaton.printConfigurations(std::cout);
                    break;
                case PushdownAutomaton::Result::Rejected:
                    std::cout << "Недопущено\n";
                    automaton.printConfigurations(std::cout);
                    break;
                case PushdownAutomaton::Result::InvalidInput:
                    std::cout << "Неправильный ввод\n";
                    break;
                case PushdownAutomaton::Result::LimitExceeded:
                    std::cout << "Не удалось определить (лимит конфигураций)\n";
                    break;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
