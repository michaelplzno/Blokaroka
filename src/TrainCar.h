#pragma once

#include <string>

class Blok;

namespace TrainCar
{
constexpr int MaxWidth = 16;
constexpr int MaxHeight = 12;
constexpr int ColorCount = 17;
unsigned long Color(int id);

struct Export
{
    std::string json;
    std::wstring error;
};

// A detached snapshot. No game pointers or desktop coordinates survive.
Export Capture(const Blok &selected);
} // namespace TrainCar
