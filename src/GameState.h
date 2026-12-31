/**
 * @file GameState.h
 * @brief Owns the scene and coordinates brick interactions.
 *
 * The game state is largely a list of the current game objects and their data.
 * It contains a list of Bloks (Blok.cpp) and manages their interactions.
 *
 * The GameState is a singleton that can be accessed with GAMESTATE. There
 * should be only one GameState in existence ever.
 */

#ifndef __GameState_H__
#define __GameState_H__

#include "Blokaroka.h"
#include "MonitorLayout.h"
#include <map>
#include <string>

#include <memory>

// Basic Primary Color Scheme.
#define COLOR_WHITE RGB(242, 243, 242)
#define COLOR_RED RGB(196, 40, 27)
#define COLOR_YELLOW RGB(245, 205, 47)
#define COLOR_GREEN RGB(75, 151, 74)
#define COLOR_BLUE RGB(13, 105, 171)

// Amethyst Color Scheme.
#define COLOR_AMETHYST_0 RGB(254, 233, 243)
#define COLOR_AMETHYST_1 RGB(238, 166, 201)
#define COLOR_AMETHYST_2 RGB(214, 114, 151)
#define COLOR_AMETHYST_3 RGB(170, 90, 127)

// Topaz Color Scheme.
#define COLOR_TOPAZ_0 RGB(190, 229, 227)
#define COLOR_TOPAZ_1 RGB(118, 206, 215)
#define COLOR_TOPAZ_2 RGB(60, 186, 218)
#define COLOR_TOPAZ_3 RGB(45, 133, 189)

// Peridot Color Scheme.
#define COLOR_PERIDOT_0 RGB(199, 251, 155)
#define COLOR_PERIDOT_1 RGB(145, 217, 85)
#define COLOR_PERIDOT_2 RGB(102, 178, 49)
#define COLOR_PERIDOT_3 RGB(65, 131, 28)

// The GameState class is a singleton that manages the game state.
class GameState
{
  public:
    // "Mating" is the original name for previewing a snap between bricks.
    enum
    {
        GS_Static,        // No drag is active. Physics can still move bricks.
        GS_Drag_Lifting,  // Cargo follows the cursor until it clears the desktop.
        GS_Drag_Free,     // A construction follows the mouse.
        GS_Drag_Mating,   // A pair is aligned and ready to join.
        GS_Drag_Splitting // The newly separated piece can be pulled away.
    };

    void GenerateRandomBloks(const MonitorLayout &layout); // Generate a random gamestate at the beginning
                                // of a run or on reset.
    // Advance the simulation and copy its new positions into this frame.
    void Update(const MonitorLayout &layout);
    struct SpringPop
    {
        b2BodyId moving, other;
        LayoutPoint travel, center;
        int width;
        float age = 0;
    };
    const std::vector<SpringPop> &SpringPops() const { return m_pops; }
    bool AnimatingRecovery() const { return m_shaking || !m_pops.empty(); }
    void Draw();
    const std::vector<Blok *> &DrawOrder();
    void ClearBloks();   // Delete the entire list of Bloks and destroy their
                         // physics entities.
    void RegenPhysics(); // Find any Blok without a physics entity and create
                         // it.

    void SetState(
        int iNewState); // Use one of the GS_ enums to set the game state.
    int GetState();     // Get the current game state.

    void SetDragging(Blok *poDragged, int x, int y);
    Blok *HeldBlok() const { return m_poSelectedBlok; }
    bool LoadShipment();
    void ReturnShipment();
    void ConfirmShipment() { m_shipment.clear(); }
    bool GrabCargo(std::vector<std::unique_ptr<Blok>> &load, Blok *anchor,
                   LayoutPoint origin, LayoutPoint at, const MonitorLayout &layout);
    void MoveSelected(int x, int y, int deltaX, int deltaY);
    void SetSplitDragging(Blok *poDragged, int x, int y);

    Blok *GetBlokAt(int x, int y);

    enum Milestone { FirstSnap = 1, HighFive = 2, ColorTheory = 4 };
    void RecordJoin(const Blok &joined);
    bool HasMilestone(Milestone goal) const { return (m_milestones & goal) != 0; }
    void PlayAttach(); // Play a random attach sound.
    void PlayDetach(); // Play a random detach sound.

    bool DumpGamestate(
        std::wstring cstrName); // Write the current gamestate to a file.
    bool ReadGamestate(
        std::wstring cstrName,
        const MonitorLayout &layout); // Read a gamestate from a file.

    void SetColorsForMenu(
        int menu); // Reset blok colors based on which menu ID is chosen.

    Blok *GetMovingMate()
    {
        return m_poMovingMate;
    }

    Blok *GetStaticMate()
    {
        return m_poStaticMate;
    }

    void SetMateUp(bool bUp)
    {
        m_bMateUp = bUp;
    }

    void CancelDrag();
    void AdjustToDisplays(const MonitorLayout &layout, int dx, int dy,
                          int heightChange);

    Blok *MateSearch(Blok *poBlok);
    LayoutPoint SnapCell(const Blok &brick, bool moving) const;
    bool SnapCellsAreFree(const MonitorLayout &layout) const;
    bool PendingSnapFits(const MonitorLayout &layout) const;
    bool AutoSnapEnabled() const
    {
        return m_autoSnap;
    }
    void SetAutoSnap(bool enabled)
    {
        m_autoSnap = enabled;
    }

    std::vector<Blok *> m_vpoBloks; // List of all Bloks in the game.

  private:
    void CreateConstructionBody(Blok *anchor, const MonitorLayout &layout);
    void PrepareDrawOrder();
    void SnapContacts(const MonitorLayout &layout);
    void SeparateStuckBloks(const MonitorLayout &layout);
    bool TryRelocate(b2BodyId body, b2BodyId other, LayoutPoint center,
                     const MonitorLayout &layout);
    void AnimateRecovery();
    std::vector<SpringPop> m_pops;
    bool m_shaking = false;
    std::vector<Blok *> m_overlapOrder;
    using BodyPair = std::pair<uint64_t, uint64_t>;
    struct Overlap
    {
        double seconds;
        MonitorRect area;
    };
    std::map<BodyPair, Overlap> m_overlaps;
    void TryContactSnap(Blok *upper, Blok *lower, const MonitorLayout &layout);
    void JoinAndHold(LayoutPoint pointer);
    void TryPlaceLift(LayoutPoint pointer, const MonitorLayout &layout);
    unsigned m_milestones = 0;
    bool m_autoSnap = true;
    std::vector<b2ContactData> m_contacts;
    struct SnapPair
    {
        Blok *upper;
        Blok *lower;
        b2BodyId upperBody;
        b2BodyId lowerBody;
    };
    std::vector<SnapPair> m_snapPairs;

    // Scratch space reused between frames as bricks are joined and split.
    std::vector<size_t> m_groupWriteOffsets;
    std::vector<Blok *> m_drawOrder;

    // Keep ownership until the dock confirms the delivery. These bloks
    // are off the desktop, outside physics and out of the desktop save.
    std::vector<std::unique_ptr<Blok>> m_shipment;

    // A preview belongs to neither the simulation nor the desktop save.
    std::vector<std::unique_ptr<Blok>> m_lift;
    std::vector<MonitorRect> m_liftBounds;
    LayoutPoint m_liftOffset{};
    BrickSize m_liftSize{};

    bool m_bMateUp = false; // True if the mate is above the current blok.

    Blok *m_poMovingMate = nullptr; // Blok that is currently being dragged.
    Blok *m_poStaticMate = nullptr; // Blok that is currently being mated with.
    Blok *m_poSelectedBlok = nullptr; // Blok that is currently selected.

    int m_iState = GS_Static; // Current game state, usually GS_Static.

    int m_iMateDeltaX =
        0; // Amount the mouse has moved (X) since mating started.
    int m_iMateDeltaY =
        0; // Amount the mouse has moved (Y) since mating started.
};

extern GameState GAMESTATE;

#endif // __GameState_H__
