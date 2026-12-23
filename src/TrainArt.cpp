#define NOMINMAX
#include "TrainArt.h"
#include "TrainCar.h"

#include <algorithm>
#include <cmath>

namespace Train
{
namespace
{
constexpr int Height = 182, EngineWidth = 190, Deck = 146;
// Opaque BGRA in a top-down Windows bitmap. Zero is transparent.
constexpr unsigned Ink = 0xff162039, Navy = 0xff2a3e5c, Steel = 0xff829bb2,
                   Cream = 0xfffff3cc, Red = 0xffd93630, Cherry = 0xff972539,
                   Gold = 0xffffbd34, Yellow = 0xffffe579, Blue = 0xff167eb2;

class Canvas
{
    unsigned *pixels;
    const Route &route;

    // Round the edges of adjoining rectangles the same way at 125% DPI.
    int Edge(int n) const
    {
        return int(std::round(n * route.scale));
    }

  public:
    Canvas(unsigned *pixels, const Route &route) : pixels(pixels), route(route)
    {
        std::fill_n(pixels, route.width * route.height, 0u);
    }

    void Box(int x, int y, int w, int h, unsigned color)
    {
        const int left = std::max(0, Edge(x));
        const int right = std::min(route.width, Edge(x + w));
        // Taller builds add headroom above the engine. The wheels stay
        // on the same baseline regardless of the height of the cargo.
        const int offset = route.height - Edge(Height);
        const int bottom = std::min(route.height, offset + Edge(y + h));
        if (left >= right)
            return;
        for (int i = std::max(0, offset + Edge(y)); i < bottom; ++i)
            std::fill(pixels + i * route.width + left,
                      pixels + i * route.width + right, color);
    }

    void Disc(int cx, int cy, int r, unsigned color)
    {
        for (int dy = -r; dy <= r; ++dy)
        {
            int dx = int(std::sqrt(r * r - dy * dy));
            Box(cx - dx, cy + dy, 2 * dx + 1, 1, color);
        }
    }

    // The train travels left. Rolling without slip gives angle = -d / r.
    // Both drivers share a phase so the connecting rod stays level.
    void Wheel(int x, int r, double distance, bool driver)
    {
        const int y = Height - r - 1;
        Disc(x, y, r, Ink);
        Disc(x, y, r - 2, Steel);
        Disc(x, y, r - 4, driver ? Cherry : Navy);
        for (int i = 0; i < 6; ++i)
        {
            double phase = i * 3.14159265 / 3 - distance / r;
            Disc(x + int(std::round((r - 6) * std::cos(phase))),
                 y + int(std::round((r - 6) * std::sin(phase))), 1,
                 driver ? Red : Steel);
        }
        Disc(x, y, 3, Ink);
        Disc(x, y, 2, Gold);
    }

    // The number is painted directly into the alpha surface. GDI text
    // would leave the alpha channel empty on some Windows configurations.
    void NumberPlate(int center, Number number)
    {
        static constexpr int digits[] = {075557, 026227, 071747, 071717,
                                         055711, 074717, 074757, 071111,
                                         075757, 075717};
        const std::string label = std::to_string(number);
        int x = center - int(label.size()) * 4;
        Box(x - 6, 153, int(label.size()) * 8 + 10, 14, Gold);
        for (char c : label)
        {
            int bits = digits[c - '0'];
            for (int i = 0; i < 15; ++i)
                if (bits & (1 << (14 - i)))
                    Box(x + i % 3 * 2, 155 + i / 3 * 2, 2, 2, Ink);
            x += 8;
        }
    }
};

void Engine(Canvas &c, double distance, double seconds)
{
    // A puff rises and drifts back from the stack, then breaks up.
    for (int i = 0; i < 4; ++i)
    {
        double t = std::fmod(seconds * .65 + i * .25, 1.0);
        int x = 46 + int(92 * t * t), y = 78 - int(60 * t);
        int r = int(12 * std::sin(t * 3.14159265));
        if (r > 0)
        {
            c.Disc(x + r / 2, y + 2, r, 0xffb9cddb);
            c.Disc(x, y, r, 0xffe4f1f4);
            c.Disc(x - r / 2, y - r / 3, r / 2, 0xfffafffc);
        }
    }

    // Cab, inset windows, lintel and the little roof bloks.
    c.Box(104, 68, 67, 83, Ink);
    c.Box(108, 71, 59, 76, Red);
    c.Box(98, 62, 79, 12, Ink);
    c.Box(99, 62, 77, 5, Blue);
    for (int x : {109, 130, 151})
        c.Box(x, 57, 11, 5, Blue);
    for (int x : {113, 140})
    {
        c.Box(x, 80, 21, 30, Ink);
        c.Box(x + 3, 83, 15, 24, 0xff78d6eb);
        c.Box(x + 5, 84, 4, 14, 0xffc2f4f6);
    }
    c.Box(108, 114, 59, 5, Gold);
    c.Box(136, 126, 15, 9, Cherry);
    c.Box(138, 126, 11, 4, Yellow);

    // Stack, brass dome, boiler bands and headlamp.
    c.Disc(82, 100, 11, Gold);
    c.Box(72, 100, 21, 8, Gold);
    c.Box(37, 84, 18, 25, Ink);
    c.Box(31, 78, 30, 10, Ink);
    c.Box(33, 79, 26, 3, Steel);
    c.Box(37, 91, 18, 4, Gold);
    c.Box(21, 104, 98, 47, Ink);
    c.Box(26, 108, 89, 37, Blue);
    c.Box(26, 112, 89, 6, 0xff42b6d3);
    c.Box(26, 135, 89, 10, Navy);
    for (int x : {30, 64, 99})
    {
        c.Box(x, 105, 7, 43, Gold);
        c.Box(x, 109, 7, 8, Yellow);
    }
    c.Box(10, 114, 13, 20, Ink);
    c.Box(8, 117, 9, 14, Gold);
    c.Box(7, 119, 6, 10, Cream);

    c.Box(13, 145, 166, 17, Ink);
    c.Box(14, 146, 164, 6, Red);
    c.Box(174, 154, 16, 6, Steel);
    for (int i = 0; i < 5; ++i)
        c.Box(13 - 3 * i, 154 + 5 * i, 21 + 3 * i, 5, i % 2 ? Cherry : Red);
    c.Wheel(49, 11, distance, false);
    c.Wheel(93, 19, distance, true);
    c.Wheel(145, 19, distance, true);
    int dx = int(std::round(9 * std::cos(distance / 19)));
    int dy = -int(std::round(9 * std::sin(distance / 19)));
    c.Box(93 + dx, 159 + dy, 53, 6, Ink);
    c.Box(93 + dx, 160 + dy, 53, 3, Cream);
    for (int x : {93, 145})
        c.Disc(x + dx, 162 + dy, 3, Gold);
}

void Flatcar(Canvas &c, int x, int pitch, const Car &car, double distance,
             bool last)
{
    c.Box(x, 154, last ? pitch - 10 : pitch, 6, Steel);
    c.Box(x + 7, Deck, pitch - 14, 18, Ink);
    c.Box(x + 8, Deck, pitch - 16, 6, Red);
    c.Box(x + 8, Deck, pitch - 16, 2, Gold);
    for (int axle : {25, 49, pitch - 49, pitch - 25})
        c.Wheel(x + axle, 10, distance, false);
    if (car.number)
        c.NumberPlate(x + pitch / 2, car.number);
    else
        c.Box(x + pitch / 2 - 19, 155, 38, 5, Steel);
    if (last)
        c.Box(x + pitch - 8, 148, 5, 10, Red);
}
// A semaphore is one moving piece hinged behind the lamp. Sweep the
// whole arm around its pin so the stripes turn with it as it rises.
void Signal(Canvas &c, DockState state, double seconds)
{
    const bool calling = state == DockState::Calling;
    const bool arrival = state == DockState::Arrival;
    constexpr int pinX = 47, pinY = Height - 53;
    c.Box(40, pinY, 14, 49, Ink);
    for (int i = 0; i < 4; ++i)
        c.Box(43, pinY + i * 11, 8, 10, i % 2 ? Cream : Red);
    c.Box(32, Height - 15, 30, 8, Ink);
    c.Box(34, Height - 13, 26, 5, Gold);
    c.Box(27, Height - 10, 40, 10, Ink);
    c.Box(29, Height - 8, 36, 6, Blue);
    c.Box(29, Height - 8, 36, 2, 0xff42b6d3);

    // Ease into the stop, then give the spring a small bounce.
    const double t = calling ? std::min(seconds / .36, 1.) : 0;
    double angle =
        .92 * (1 - std::pow(1 - t, 3) + .11 * std::sin(3.14159 * t));
    // Give two quick waves and leave the arm half raised. The three
    // glints echo the Blokaroka icon even when the sound is off.
    if (arrival)
    {
        const double lift = std::sin(3.14159 * std::min(seconds, 2.));
        angle = .38 + .51 * lift * lift;
        const int bounce = int(4 * lift * lift);
        for (int edge : {2, 0})
            for (int ray : {-1, 0, 1})
                for (int i = 0; i < 10; ++i)
                {
                    const int x = pinX + ray * (10 + i / 2);
                    const int y = pinY - 21 - i - bounce + 3 * std::abs(ray);
                    c.Box(x - 2 - edge, y - edge, 5 + edge * 2,
                          1 + edge * 2, edge ? Ink : Gold);
                }
    }
    const double dx = std::cos(angle), dy = std::sin(angle);
    for (int length = 0; length <= 40; ++length)
        for (int side = -7; side <= 7; ++side)
        {
            const int x = pinX - int(std::round(dx * length + dy * side));
            const int y = pinY - int(std::round(dy * length - dx * side));
            const bool border = std::abs(side) >= 6 || length >= 39;
            const unsigned color = length >= 26 && length < 33 ? Cream : Red;
            c.Box(x, y, 2, 2, border ? Ink : color);
        }

    c.Disc(pinX, pinY, 15, Ink);
    c.Disc(pinX, pinY, 12, Gold);
    if (arrival)
    {
        c.Disc(pinX, pinY, 10, Yellow);
        c.Box(pinX - 2, pinY - 8, 5, 10, Ink);
        c.Disc(pinX, pinY + 6, 2, Ink);
        return;
    }
    c.Disc(pinX, pinY, 10, Ink);
    c.Disc(pinX, pinY, 8, calling ? 0xff46dc83 : 0xfff34238);
    c.Disc(pinX - 2, pinY - 3, 3, calling ? 0xffbcffb2 : 0xffff9e73);
    c.Disc(pinX - 3, pinY - 4, 1, Cream);
}
} // namespace

Route PlanDock(const MonitorInfo &display, bool signal)
{
    Feed wagon;
    wagon.cars.emplace_back();
    auto route = Plan(display, wagon);
    if (signal)
    {
        route.width = int(std::round(70 * route.scale));
        route.height = int(std::round(96 * route.scale));
    }
    return route;
}

void PaintDock(unsigned *pixels, const Route &route, DockState state,
               double seconds)
{
    Canvas canvas(pixels, route);
    if (state == DockState::Idle || state == DockState::Calling ||
        state == DockState::Arrival)
    {
        Signal(canvas, state, seconds);
        return;
    }
    Engine(canvas, 0, seconds);

    // Open a striped loading bay on the last flatcar. The arrow bobs
    // above the drop zone, then the two lamps turn green together.
    Flatcar(canvas, EngineWidth, route.pitch, Car{}, 0, true);
    const int center = EngineWidth + route.pitch / 2;
    const int side = route.pitch / 2 - 12;
    const unsigned light = state == DockState::Ready      ? 0xff69ef95
                           : state == DockState::TooLarge ? Red
                                                          : Gold;
    const int lift = int(4 * std::sin(seconds * 5));
    for (int x : {center - side, center + side})
    {
        canvas.Box(x - 5, Deck - 49, 10, 49, Ink);
        for (int step = 1; step <= 4; ++step)
            canvas.Box(x - 4, Deck - 10 * step, 8, 5, Gold);
        canvas.Disc(x, Deck - 53, 9, Ink);
        canvas.Disc(x, Deck - 53, 6, light);
    }
    canvas.Box(center - side, Deck - 5, side * 2, 5, light);
    if (state == DockState::TooLarge)
    {
        for (int i = -12; i <= 12; ++i)
            for (int slope : {-1, 1})
                canvas.Box(center + i - 3, 96 + slope * i, 7, 6, Red);
        return;
    }
    for (int edge : {2, 0})
    {
        const unsigned color = edge ? Ink : light;
        canvas.Box(center - 7 - edge, 73 + lift - edge, 14 + edge * 2, 26,
                   color);
        for (int i = 0; i <= 18; ++i)
            canvas.Box(center - 18 + i - edge, 97 + i + lift - edge,
                       37 - 2 * i + 2 * edge, 1 + edge * 2, color);
    }
}

Route Plan(const MonitorInfo &display, const Feed &feed)
{
    Route route;
    route.work = display.work;
    route.scale = std::min(display.ScaleX(), display.ScaleY());
    if (route.scale <= 0 || feed.cars.empty() || route.work.Width() <= 0 ||
        route.work.Height() <= 0)
        return {};

    // Size the flatcars to the creations. Keep the normal desktop grid
    // even on fractional DPI displays, where each blok rounds separately.
    route.size = BrickSize::ForDisplay(display);
    const int trim = route.size.width / 2;
    const int chassis = int(std::round((Height - Deck) * route.scale));
    route.height = int(std::round(Height * route.scale));
    for (const auto &car : feed.cars)
    {
        const int span = car.width * route.size.width + 2 * trim;
        route.pitch =
            std::max(route.pitch, int(std::ceil(span / route.scale)) + 20);
        const int load =
            car.height * route.size.height + trim + route.size.height / 2;
        route.height = std::max(route.height, chassis + load);
    }
    route.width = int(std::round(
        (EngineWidth + route.pitch * feed.cars.size()) * route.scale));
    // A constant speed gives the player the same time to grab a blok
    // regardless of train length. Wide displays get a longer visit.
    constexpr double speed = 65.0; // logical pixels per second
    route.seconds = (route.work.Width() + route.width) / (speed * route.scale);
    return route;
}

Cargo::Cargo(unsigned *pixels, const Route &route, const Feed &feed)
    : loads(feed.cars.size()), target(pixels, route.width, route.height)
{
    const auto size = route.size;
    const int deck =
        route.height - int(std::round((Height - Deck) * route.scale));
    for (size_t i = 0; i < feed.cars.size(); ++i)
    {
        const auto &car = feed.cars[i];
        auto &load = loads[i];
        const int center = int(
            std::round((EngineWidth + (i + .5) * route.pitch) * route.scale));
        const int left = center - car.width * size.width / 2;
        const int top = deck - car.height * size.height - 1;
        Blok *cells[TrainCar::MaxHeight][TrainCar::MaxWidth]{};
        for (const auto &piece : car.pieces)
        {
            for (int dx = 0; dx < piece.width; ++dx)
            {
                const int x = piece.x + dx, y = piece.y;
                load.push_back(std::make_unique<Blok>(
                    TrainCar::Color(piece.color), left + x * size.width,
                    top + y * size.height));
                auto *blok = cells[y][x] = load.back().get();
                if (dx)
                    blok->AttachLeft(cells[y][x - 1], false);
                if (piece.above & (1 << dx))
                    blok->AttachTop(cells[y - 1][x], false);
            }
        }
        if (!load.empty())
            load.front()->ResizeConstruction(size);
        for (const auto &blok : load)
            blok->DrawBlok(target);
    }
}

Blok *Cargo::At(int x, int y, size_t &carIndex) const
{
    const unsigned depth = target.DepthAt(x, y);
    if (!depth)
        return nullptr;
    // This runs once on mouse down, never in the animation loop.
    for (size_t i = 0; i < loads.size(); ++i)
        for (const auto &blok : loads[i])
            if (blok->ComputeDepth(target) == depth)
            {
                carIndex = i;
                return blok.get();
            }
    return nullptr;
}

void Paint(unsigned *pixels, const Route &route, const Feed &feed,
           double seconds)
{
    Canvas canvas(pixels, route);
    const double distance = seconds / route.seconds *
                            (route.width + route.work.Width()) / route.scale;
    Engine(canvas, distance, seconds);
    for (size_t i = 0; i < feed.cars.size(); ++i)
        Flatcar(canvas, EngineWidth + int(i) * route.pitch, route.pitch,
                feed.cars[i], distance, i + 1 == feed.cars.size());
}
} // namespace Train
