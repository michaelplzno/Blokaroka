#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Train
{
using Number = std::int64_t;
constexpr Number MaxNumber = 9007199254740991LL; // JSON safe integer

struct Piece
{
    int x, y, width, color, above;

    bool operator==(const Piece &other) const
    {
        return x == other.x && y == other.y && width == other.width &&
               color == other.color && above == other.above;
    }
};

struct Car
{
    Number number;
    std::vector<Piece> pieces;
    int width = 0, height = 0;
};

struct Feed
{
    std::vector<Car> cars;
    bool samples = false;
    bool pending = false;
};

// No window handles or pointers to live bloks cross the worker boundary.
// A zero start number selects the most recent group.
Feed Fetch(Number start, Number before = 0);
// A failed check is distinct from a healthy, empty train (zero).
constexpr Number Unavailable = -1;
Number LatestCar(Number after);
std::wstring SignalFile();
Feed Ship(std::string cargo);
bool Sharing();
Feed Submit(std::string cargo);
std::wstring TicketFolder();
Feed Recover(std::wstring file);
Feed Decode(const std::string &json, Number start);
Feed Samples();
} // namespace Train
