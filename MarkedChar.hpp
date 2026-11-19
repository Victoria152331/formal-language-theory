#pragma once

class MarkedChar {
public:
    char symbol;
    int index;

    MarkedChar(char symbol = 'A', int index = -1)
        : symbol(symbol), index(index) {}

    bool operator==(const MarkedChar& other) const {
        return symbol == other.symbol && index == other.index;
    }

    bool operator<(const MarkedChar& other) const {
        if (index != other.index) return index < other.index;
        if (other.symbol == 'S') return 0;
        if (symbol == 'S') return 1;
        return symbol < other.symbol;
    }
};
