#include "../src/Blokaroka.h"
#include "../src/TrainCar.h"

volatile bool g_bIsAppAlive = true;
float g_fDeltaT = 1.0f / 60.0f;
float g_fElapsedTime = 0;

namespace
{
int failures = 0;
void Check(bool ok, const char *message)
{
    if (!ok)
    {
        std::cerr << message << '\n';
        ++failures;
    }
}

void CheckOverhang(const std::string &expected)
{
    Blok a(COLOR_RED, 40, 80), b(COLOR_RED, 55, 80), c(COLOR_RED, 70, 80),
        d(COLOR_RED, 85, 80), e(COLOR_YELLOW, 70, 98), f(COLOR_YELLOW, 85, 98),
        g(COLOR_BLUE, 70, 116), unrelated(COLOR_GREEN, 55, 98);
    a.AttachRight(&b, false);
    b.AttachRight(&c, false);
    c.AttachRight(&d, false);
    e.AttachRight(&f, false);
    e.AttachTop(&c, false);
    f.AttachTop(&d, false);
    g.AttachTop(&e, false);
    GAMESTATE.m_vpoBloks = {&unrelated, &f, &g, &c, &a, &d, &e, &b};
    const auto original = TrainCar::Capture(g);
    Check(!expected.empty() && original.json == expected,
          "Wrong car or unrelated bloks exported");
    Check(g.GetX() == 70 && e.GetBottom() == &g && g.GetMark() == 0,
          "Export changed the desktop");
    a.SetBlokPosition(-1200, 340);
    a.ResizeConstruction({30, 36});
    for (const auto *blok : {&a, &b, &c, &d, &e, &f, &g})
        Check(TrainCar::Capture(*blok).json == expected,
              "Output depends on position, selected blok or DPI");
    GAMESTATE.m_vpoBloks.clear();
}

void CheckSeams()
{
    Blok a(COLOR_AMETHYST_0, 0, 0), b(COLOR_AMETHYST_0, 0, 0),
        c(COLOR_PERIDOT_3, 0, 0), d(COLOR_PERIDOT_3, 0, 0);
    a.AttachBottom(&c, false);
    b.AttachBottom(&d, false);
    c.AttachRight(&d, false);
    Check(
        TrainCar::Capture(b).json ==
            R"({"version":1,"pieces":[[0,0,1,5,0],[1,0,1,5,0],[0,1,2,16,3]]})",
        "Adjacent pieces lost a seam or a palette color");
    a.AttachRight(&b, false);
    Check(TrainCar::Capture(c).json ==
              R"({"version":1,"pieces":[[0,0,2,5,0],[0,1,2,16,3]]})",
          "Linked bloks were split into separate pieces");
}

void CheckLimits()
{
    std::vector<Blok> tower(TrainCar::MaxHeight + 1, Blok(COLOR_RED, 0, 0));
    for (int i = 1; i < TrainCar::MaxHeight; ++i)
        tower[i - 1].AttachBottom(&tower[i], false);
    Check(!TrainCar::Capture(tower[0]).json.empty(), "Exact height rejected");
    tower[TrainCar::MaxHeight - 1].AttachBottom(&tower.back(), false);
    const auto result = TrainCar::Capture(tower.back());
    Check(result.json.empty() && !result.error.empty() &&
              tower.back().HasTop() && tower[0].HasBottom(),
          "Oversize build was changed or silently truncated");

    Blok a(COLOR_RED, 0, 0), b(COLOR_RED, 0, 0), c(COLOR_RED, 0, 0),
        d(COLOR_RED, 0, 0), e(COLOR_RED, 0, 0);
    a.AttachRight(&b, false);
    b.AttachBottom(&c, false);
    c.AttachLeft(&d, false);
    d.AttachTop(&e, false);
    Check(TrainCar::Capture(e).json.empty(), "Overlapping cells accepted");
    a.AttachBottom(&c, false);
    Check(TrainCar::Capture(b).json.empty(), "Broken backlink accepted");
}
} // namespace

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;
    std::ifstream fixture(std::string(argv[1]) + "/overhang.json");
    std::string expected;
    std::getline(fixture, expected);
    CheckOverhang(expected);
    CheckSeams();
    CheckLimits();
    return failures ? 1 : 0;
}
