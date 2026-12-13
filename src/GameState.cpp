#define NOMINMAX
#include "GameState.h"

GameState GAMESTATE;

namespace
{
// A snap, save reload, or DPI change can reposition a group without a
// physics step. On reload and resize, move its connected bricks together.
using BrickIterator = std::vector<Blok *>::const_iterator;
void FitBricks(const MonitorLayout &layout, BrickIterator first,
               BrickIterator end)
{
    std::vector<MonitorRect> faces;
    for (auto it = first; it != end; ++it)
    {
        const Blok *brick = *it;
        faces.push_back({brick->GetX(), brick->GetY(),
                         brick->GetX() + brick->Size().width,
                         brick->GetY() + brick->Size().height});
    }
    LayoutPoint correction = layout.FitConstruction(faces);
    if (correction.x || correction.y)
    {
        std::set<b2BodyId> shifted;
        for (auto it = first; it != end; ++it)
            (*it)->ShiftDesktopPosition(correction.x, correction.y, 0, shifted);
    }
}

// The shaded side slopes up and left. Near a taskbar step the front face
// alone can fit even when one of these slices crosses the work-area edge.
bool SnapBodyFits(const MonitorLayout &layout, MonitorRect face, int trim)
{
    if (layout.Empty())
        return true;
    if (layout.ContainsWorkArea({face.left - trim, face.top - trim,
                                 face.right, face.bottom}))
        return true;
    for (int inset = 0; inset <= trim; ++inset)
    {
        if (!layout.ContainsWorkArea({face.left - inset, face.top - inset,
                                      face.right - inset, face.bottom - inset}))
            return false;
    }
    return true;
}

void CreateBodyAtCurrentSize(Blok *anchor)
{
    b2BodyId body = PHYSICS.GenerateBody();
    b2Body_SetTransform(body, anchor->GetPhysicsPos(), b2Rot_identity);
    b2Body_SetUserData(body, anchor);
    anchor->InitPhysics(body);
}
} // namespace

void GameState::GenerateRandomBloks(const MonitorLayout &layout)
{
    if (layout.Empty())
        return;
    const MonitorRect work = layout.Monitor(layout.PrimaryIndex()).work;
    const LayoutPoint origin = layout.ScreenToVirtual(work.left, work.top);
    const BrickSize size = layout.BrickSizeAt(origin);
    for (int i = 0; i < 100; i++)
    {
        COLORREF color = RGB(0, 0, 0);
        int colorNum = rand() % 5;
        if (colorNum == 0)
        {
            color = COLOR_WHITE;
        }
        else if (colorNum == 1)
        {
            color = COLOR_RED;
        }
        else if (colorNum == 2)
        {
            color = COLOR_YELLOW;
        }
        else if (colorNum == 3)
        {
            color = COLOR_GREEN;
        }
        else if (colorNum == 4)
        {
            color = COLOR_BLUE;
        }

        const int studs = 1 << (rand() % 3);
        // The anchor is the rightmost stud. Fit the whole row in the work
        // area so gravity starts every brick on the playable side of the wall.
        const int leftReach = (studs - 1) * size.width + size.width / 2;
        const int topReach = size.width / 2 + size.height / 4;
        int x = origin.x + leftReach +
                rand() % std::max(1, work.Width() - leftReach - size.width);
        int y = origin.y + topReach +
                rand() % std::max(1, work.Height() - topReach - size.height);
        Blok *anchor = new Blok(color, x, y);
        m_vpoBloks.push_back(anchor);

        for (int stud = 1; stud < studs; ++stud)
        {
            Blok *newLego = new Blok(color, x, y);
            m_vpoBloks.back()->AttachLeft(newLego);
            m_vpoBloks.push_back(newLego);
        }
        anchor->ResizeConstruction(size);
    }
}

void GameState::CreateConstructionBody(Blok *anchor,
                                       const MonitorLayout &layout)
{
    // Saved files describe links and an anchor in desktop pixels. Lay the
    // links out at today's scale before making shapes. A snap already chose
    // and checked its grid, so it creates its body at that exact size.
    anchor->ResizeConstruction(
        layout.BrickSizeAt({anchor->GetX(), anchor->GetY()}, anchor->Size()));
    CreateBodyAtCurrentSize(anchor);
}

void GameState::Update(const MonitorLayout &layout)
{
    for (Blok *brick : m_vpoBloks)
    {
        if (!brick->PhysicsInited())
        {
            CreateConstructionBody(brick, layout);
        }
        else if (brick->IsBodyAnchor() && !brick->IsMateEnabled())
        {
            // One scale for the entire construction keeps studs aligned at a
            // seam. During a drag the pointer chooses the destination display.
            LayoutPoint point =
                brick == m_poSelectedBlok
                    ? LayoutPoint{RENDER.m_iLastMouseX, RENDER.m_iLastMouseY}
                    : brick->BodyAnchor();
            BrickSize size = layout.BrickSizeAt(point, brick->Size());
            if (!(size == brick->Size()))
            {
                brick->ResizeConstruction(size);
                std::vector<Blok *> resized;
                for (Blok *part : m_vpoBloks)
                    if (B2_ID_EQUALS(brick->Body(), part->Body()))
                        resized.push_back(part);
                FitBricks(layout, resized.begin(), resized.end());
            }
        }
    }

    // Apply the newest pointer target, solve contacts, then take the visual
    // snapshot. Physics outlines and artwork now describe the same frame.
    PHYSICS.Update();
    for (Blok *brick : m_vpoBloks)
        brick->SetPosFromPhysics();
    if (m_autoSnap && m_iState != GS_Drag_Splitting)
        SnapContacts(layout);
}

void GameState::SnapContacts(const MonitorLayout &layout)
{
    // Read contacts after the solver finishes. Joining replaces both bodies,
    // so collect brick pointers before changing any Box2D contact data.
    m_snapPairs.clear();
    for (Blok *anchor : m_vpoBloks)
    {
        if (!anchor->IsBodyAnchor())
            continue;
        b2BodyId body = anchor->Body();
        int capacity = b2Body_GetContactCapacity(body);
        if (capacity == 0)
            continue;
        m_contacts.resize(capacity);
        int count = b2Body_GetContactData(body, m_contacts.data(), capacity);
        for (int i = 0; i < count; ++i)
        {
            const auto &contact = m_contacts[i];
            if (!B2_ID_EQUALS(body, b2Shape_GetBody(contact.shapeIdA)) ||
                std::abs(contact.manifold.normal.y) < 0.9f)
                continue; // Process each pair once, and only on a vertical
                          // impact.
            auto *a =
                static_cast<Blok *>(b2Shape_GetUserData(contact.shapeIdA));
            auto *b =
                static_cast<Blok *>(b2Shape_GetUserData(contact.shapeIdB));
            if (!a || !b)
                continue; // Monitor edges have no brick.
            bool resting = PHYSICS.IsGravityOn() && !b2Body_IsAwake(body) &&
                           !b2Body_IsAwake(b->Body());
            // Express impact speed in brick heights per second so a 200%
            // monitor takes the same gesture as a 100% monitor.
            float threshold = 8.0f * a->Size().height * PIXELS_TO_PHYSICS;
            for (int p = 0; p < contact.manifold.pointCount; ++p)
            {
                const auto &point = contact.manifold.points[p];
                bool impact = point.maxNormalImpulse > 0 &&
                              -point.normalVelocity >= threshold;
                if (impact || (resting && point.separation <= 0.005f))
                {
                    if (a->GetY() > b->GetY())
                        std::swap(a, b);
                    m_snapPairs.push_back({a, b, a->Body(), b->Body()});
                    break;
                }
            }
        }
    }
    for (const auto &pair : m_snapPairs)
    {
        // An earlier join in the pile may already have replaced these bodies.
        if (b2Body_IsValid(pair.upperBody) && b2Body_IsValid(pair.lowerBody))
            TryContactSnap(pair.upper, pair.lower, layout);
    }
}

void GameState::TryContactSnap(Blok *upper, Blok *lower,
                               const MonitorLayout &layout)
{
    if (!upper->PhysicsInited() || !lower->PhysicsInited() ||
        B2_ID_EQUALS(upper->Body(), lower->Body()) || upper->HasBottom() ||
        lower->HasTop())
        return;
    if (std::abs(upper->GetX() - lower->GetX()) >
        std::min(upper->Size().width, lower->Size().width) / 3)
        return;
    if (m_poSelectedBlok &&
        !B2_ID_EQUALS(m_poSelectedBlok->Body(), upper->Body()) &&
        !B2_ID_EQUALS(m_poSelectedBlok->Body(), lower->Body()))
        return; // Leave an unrelated drag preview intact.
    if (m_iState == GS_Drag_Mating)
    {
        // The player already has a manual preview on this pair. An impact
        // can commit it immediately, but must never commit another preview.
        bool samePair = (m_poMovingMate == upper && m_poStaticMate == lower) ||
                        (m_poMovingMate == lower && m_poStaticMate == upper);
        if (!samePair || !PendingSnapFits(layout))
            return;
        SetState(GS_Static);
        if (GetCapture())
            ReleaseCapture();
        return;
    }
    if (!upper->CanMateWithBlok(lower))
        return;
    m_poMovingMate = upper;
    m_poStaticMate = lower;
    if (!upper->PrepareSnap(lower, layout))
    {
        m_poMovingMate = m_poStaticMate = nullptr;
        return;
    }

    const float massA = b2Body_GetMass(upper->Body());
    const float massB = b2Body_GetMass(lower->Body());
    b2Vec2 momentum = massA * b2Body_GetLinearVelocity(upper->Body()) +
                      massB * b2Body_GetLinearVelocity(lower->Body());
    bool finishDrag = m_poSelectedBlok != nullptr;
    if (finishDrag)
    {
        PHYSICS.OnMouseUp();
        m_poSelectedBlok->SetRenderState(Blok::BRS_SOLID);
        m_poSelectedBlok = nullptr;
        m_iState = GS_Static;
    }
    // Keep the fixed construction's anchor. A connector hanging over a
    // mixed-DPI seam may be on a different monitor from that anchor.
    auto *anchor = static_cast<Blok *>(b2Body_GetUserData(lower->Body()));
    upper->Mate();
    CreateBodyAtCurrentSize(anchor);
    if (massA + massB > 0)
        b2Body_SetLinearVelocity(lower->Body(),
                                 (1.0f / (massA + massB)) * momentum);
    m_poMovingMate = m_poStaticMate = nullptr;
    if (finishDrag && GetCapture())
        ReleaseCapture();
}

void GameState::ClearBloks()
{
    PHYSICS.OnMouseUp();
    m_poSelectedBlok = nullptr;
    m_poMovingMate = nullptr;
    m_poStaticMate = nullptr;
    m_iState = GS_Static;
    m_iMateDeltaX = m_iMateDeltaY = 0;
    RENDER.m_bRight = false;

    // Connected bricks share a Box2D body. Walk their links while every
    // neighbor is still alive, then destroy each shared body exactly once.
    std::set<b2BodyId> bodies;
    for (Blok *brick : m_vpoBloks)
        brick->ClearPhysics(&bodies);
    for (b2BodyId body : bodies)
        PHYSICS.DestroyBody(body);
    for (Blok *brick : m_vpoBloks)
        delete brick;

    m_vpoBloks.clear();
    m_drawOrder.clear();
}

void GameState::RegenPhysics()
{
    for (Blok *brick : m_vpoBloks)
        if (!brick->PhysicsInited())
            CreateConstructionBody(brick, RENDER.GetLayout());
}

void GameState::SetState(int iNewState)
{

    if (iNewState == m_iState)
    {
        return;
    }

    if (m_poSelectedBlok != NULL)
    {
        m_poSelectedBlok->MarkMateDisabled();
    }

    if (iNewState == GS_Static)
    {
        if (m_iState == GS_Drag_Mating)
        {
            PHYSICS.OnMouseUp();

            if (m_poSelectedBlok != NULL)
            {
                if (PendingSnapFits(RENDER.GetLayout()))
                {
                    auto *anchor = static_cast<Blok *>(
                        b2Body_GetUserData(m_poStaticMate->Body()));
                    m_poSelectedBlok->Mate();
                    CreateBodyAtCurrentSize(anchor);
                }
                else
                    m_poStaticMate->SetStatic(false);
            }
        }

        if (m_poSelectedBlok != NULL)
        {
            m_poSelectedBlok->SetRenderState(Blok::BRS_SOLID);
        }
        m_poSelectedBlok = NULL;
        m_poStaticMate = NULL;
        m_iMateDeltaX = m_iMateDeltaY = 0;
    }
    else if (iNewState == GS_Drag_Free)
    {
        if (m_poStaticMate != NULL)
        {
            m_poStaticMate->SetStatic(false);
            m_poStaticMate->MarkMateDisabled();
            m_poStaticMate = NULL;
        }
    }
    else if (iNewState == GS_Drag_Mating)
    {
        if (m_poSelectedBlok != NULL)
        {
            m_poSelectedBlok->MarkMateEnabled();
        }
    }

    m_iState = iNewState;
}

int GameState::GetState()
{
    return m_iState;
}

void GameState::SetDragging(Blok *poDragged, int x, int y)
{
    m_poSelectedBlok = poDragged;
    SetState(GS_Drag_Free);
    m_poSelectedBlok->SetRenderState(Blok::BRS_GLOW);
}

void GameState::SetSplitDragging(Blok *poDragged, int x, int y)
{
    m_poSelectedBlok = poDragged;
    SetState(GS_Drag_Splitting);
    m_poSelectedBlok->SetRenderState(Blok::BRS_NO_ATTACH);
}

void GameState::MoveSelected(int x, int y, int deltaX, int deltaY)
{
    if (m_iState == GS_Drag_Mating)
    {
        const int snapDistance = m_poSelectedBlok->Size().width;
        // While the two faces line up, measure the drag from the snap point.
        // Pushing them together commits the join. Pulling away frees the brick.
        m_iMateDeltaX += deltaX;
        m_iMateDeltaY += deltaY;

        if ((m_iMateDeltaY < -snapDistance * .5f && m_bMateUp) ||
            (m_iMateDeltaY > snapDistance * .5f && !m_bMateUp))

        {
            PHYSICS.OnMouseUp();

            SetState(GS_Static);
        }
        else if (std::abs(m_iMateDeltaX) > 1.5f * snapDistance ||
                 std::abs(m_iMateDeltaY) > 0.6f * snapDistance)
        {
            m_poStaticMate->SetStatic(false);
            m_poStaticMate->MarkMateDisabled();
            m_poSelectedBlok->MarkMateDisabled();

            SetState(GS_Drag_Free);
        }
    }
    else
    {
        m_iMateDeltaX = 0;
        m_iMateDeltaY = 0;

        if (m_iState != GS_Drag_Splitting && m_poSelectedBlok)
        {
            Blok *mate = m_poSelectedBlok->FindMate(RENDER.GetLayout());
            if (mate)
            {
                SetState(GS_Drag_Mating);
            }
            else
            {
                SetState(GS_Drag_Free);
            }
        }
    }
}

Blok *GameState::GetBlokAt(int x, int y)
{
    for (unsigned int i = 0; i < GAMESTATE.m_vpoBloks.size(); i++)
    {
        if (GAMESTATE.m_vpoBloks[i]->CursorIntersectsPoint(x, y))
        {
            return GAMESTATE.m_vpoBloks[i];
        }
    }

    return NULL;
}

void GameState::PlayAttach()
{
    int effect = rand() % 4;
    if (effect == 0)
    {
        gPlaySound(IDR_ATTACH0);
    }
    if (effect == 1)
    {
        gPlaySound(IDR_ATTACH1);
    }
    if (effect == 2)
    {
        gPlaySound(IDR_ATTACH2);
    }
    if (effect == 3)
    {
        gPlaySound(IDR_ATTACH3);
    }
}

void GameState::PlayDetach()
{
    int effect = rand() % 4;
    if (effect == 0)
    {
        gPlaySound(IDR_DETACH0);
    }
    if (effect == 1)
    {
        gPlaySound(IDR_DETACH1);
    }
    if (effect == 2)
    {
        gPlaySound(IDR_DETACH2);
    }
    if (effect == 3)
    {
        gPlaySound(IDR_DETACH3);
    }
}

void GameState::DumpGamestate(std::wstring wstrName)
{
    CreateDirectoryW(gAppDataDirectory().c_str(), 0);

    std::ofstream out;

    out.open(wstrName.c_str(), std::ofstream::out);

    if (PHYSICS.IsGravityOn())
    {
        out << "~g 1" << std::endl;
    }
    else
    {
        out << "~g 0" << std::endl;
    }

    if (PHYSICS.IsDebugRenderOn())
    {
        out << "~d 1" << std::endl;
    }
    else
    {
        out << "~d 0" << std::endl;
    }

    out << "~s " << (m_autoSnap ? 1 : 0) << '\n';
    // Legacy saves used physical screen pixels, with an implicit (0,0) origin.
    const auto &layout = RENDER.GetLayout();
    out << "~o " << layout.VirtualLeft() << " " << layout.VirtualTop() << '\n';

    std::map<const Blok *, int> indexMap;

    for (unsigned int i = 0; i < GAMESTATE.m_vpoBloks.size(); i++)
    {
        indexMap[m_vpoBloks[i]] = i;
        out << i << " " << m_vpoBloks[i]->GetX() << " " << m_vpoBloks[i]->GetY()
            << " " << m_vpoBloks[i]->GetColor() << " " << std::endl;
    }

    out << "-1" << std::endl;

    for (unsigned int i = 0; i < GAMESTATE.m_vpoBloks.size(); i++)
    {
        out << i << " ";

        if (m_vpoBloks[i]->HasLeft())
        {
            out << indexMap[m_vpoBloks[i]->GetLeft()] << " ";
        }
        else
        {
            out << -1 << " ";
        }

        if (m_vpoBloks[i]->HasTop())
        {
            out << indexMap[m_vpoBloks[i]->GetTop()] << " ";
        }
        else
        {
            out << -1 << " ";
        }

        if (m_vpoBloks[i]->HasRight())
        {
            out << indexMap[m_vpoBloks[i]->GetRight()] << " ";
        }
        else
        {
            out << -1 << " ";
        }

        if (m_vpoBloks[i]->HasBottom())
        {
            out << indexMap[m_vpoBloks[i]->GetBottom()] << std::endl;
        }
        else
        {
            out << -1 << std::endl;
        }
    }

    out.close();
}

bool GameState::ReadGamestate(std::wstring wstrName,
                              const MonitorLayout &layout)
{
    std::ifstream in;

    in.open(wstrName, std::ofstream::in);

    if (!in.is_open())
    {
        return false;
    }

    m_autoSnap = true; // Older saves predate the auto-snap option.
    LayoutPoint savedOrigin{};
    while (in.peek() == '~')
    {
        char tilda;
        char setting;
        int value;
        if (!(in >> tilda >> setting >> value))
            return false;
        if (setting == 'o')
        {
            savedOrigin.x = value;
            if (!(in >> savedOrigin.y))
                return false;
        }
        if (setting == 'g')
        {
            PHYSICS.ChangeGravity(value != 0 ? -10.0f : 0.0f);
        }
        else if (setting == 's')
            m_autoSnap = value != 0;
        else if (setting == 'd')
        {
            PHYSICS.SetDebugRender(value != 0);
        }
        else if (setting == 'c')
        {
            SetColorsForMenu(value);
        }

        // Clear trailing whitespace
        in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }

    for (unsigned int ui = 0; ui < GAMESTATE.m_vpoBloks.size(); ui++)
    {
        delete m_vpoBloks[ui];
        m_vpoBloks[ui] = 0;
    }

    m_vpoBloks.clear();

    int i, x, y;
    COLORREF color;

    in >> i;
    while (i >= 0)
    {
        in >> x >> y >> color;
        Blok *temp = new Blok(color, x, y);

        m_vpoBloks.push_back(temp);

        in >> i;
    }

    int left, right, top, bottom;

    while (in >> i >> left >> top >> right >> bottom)
    {
        if (left >= 0)
        {
            m_vpoBloks[i]->AttachLeft(m_vpoBloks[left], false);
        }

        if (top >= 0)
        {
            m_vpoBloks[i]->AttachTop(m_vpoBloks[top], false);
        }

        if (bottom >= 0)
        {
            m_vpoBloks[i]->AttachBottom(m_vpoBloks[bottom], false);
        }

        if (right >= 0)
        {
            m_vpoBloks[i]->AttachRight(m_vpoBloks[right], false);
        }
    }
    AdjustToDisplays(layout, savedOrigin.x - layout.VirtualLeft(),
                     savedOrigin.y - layout.VirtualTop(), 0);
    return true;
}

void GameState::SetColorsForMenu(int menu)
{
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        m_vpoBloks[i]->SetColorForMenu(menu);
    }

    RENDER.RenderFrame();
    RENDER.PresentFrame();
}

Blok *GameState::MateSearch(Blok *poBlok)
{

    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        if (m_vpoBloks[i]->GetMark() == 0 &&
            poBlok->CanMateWithBlok(m_vpoBloks[i]))
        {
            m_poMovingMate = poBlok;
            m_poStaticMate = m_vpoBloks[i];


            return m_vpoBloks[i];
        }
    }
    return NULL;
}

bool GameState::PendingSnapFits(const MonitorLayout &layout) const
{
    m_poMovingMate->SetMarks(1);
    m_poStaticMate->SetMarks(3);
    bool fits = SnapCellsAreFree(layout);
    m_poStaticMate->SetMarks(0);
    m_poMovingMate->SetMarks(0);
    return fits;
}

// Express both constructions on one grid with the fixed connector at (0,0).
// Both the placement check and the actual links must use this same grid.
LayoutPoint GameState::SnapCell(const Blok &brick, bool moving) const
{
    const Blok *origin = moving ? m_poMovingMate : m_poStaticMate;
    BrickSize size = origin->Size();
    LayoutPoint cell{static_cast<int>(std::lround(
                         double(brick.GetX() - origin->GetX()) / size.width)),
                     static_cast<int>(std::lround(
                         double(brick.GetY() - origin->GetY()) / size.height))};
    if (moving)
        cell.y += m_poMovingMate->GetY() > m_poStaticMate->GetY() ? 1 : -1;
    return cell;
}

bool GameState::SnapCellsAreFree(const MonitorLayout &layout) const
{
    using Cell = std::pair<int, int>;
    std::set<Cell> occupied;
    const BrickSize size = m_poStaticMate->Size();
    const int trim = size.width / 2 - 1;
    for (const Blok *brick : m_vpoBloks)
    {
        const bool moving = brick->GetMark() == 1;
        if (!moving && brick->GetMark() != 3)
            continue;
        LayoutPoint cell = SnapCell(*brick, moving);
        if (!occupied.emplace(cell.x, cell.y).second)
            return false;

        // Check both halves on the final grid. Gravity can already have
        // pushed a foot of the stationary half into the taskbar.
        int x = m_poStaticMate->GetX() + cell.x * size.width;
        int y = m_poStaticMate->GetY() + cell.y * size.height;
        MonitorRect face{x, y, x + size.width, y + size.height};
        if (!SnapBodyFits(layout, face, trim))
            return false;
        if (!moving)
            continue;
        for (const Blok *other : m_vpoBloks)
        {
            if (other->GetMark() != 0)
                continue;
            if (face.left < other->GetX() + other->Size().width &&
                face.right > other->GetX() &&
                face.top < other->GetY() + other->Size().height &&
                face.bottom > other->GetY())
                return false;
        }
    }
    return true;
}

void GameState::PrepareDrawOrder()
{
    // A group is one connected construction. Its first brick in the scene
    // anchors the layout, even when its other bricks occur later in the list.
    for (Blok *brick : m_vpoBloks)
        brick->SetGroup(0);

    m_groupWriteOffsets.clear();
    size_t brickCount = 0;
    for (Blok *brick : m_vpoBloks)
    {
        if (brick->GetGroup() == 0)
        {
            m_groupWriteOffsets.push_back(brickCount);
            const int group = static_cast<int>(m_groupWriteOffsets.size());
            brickCount += brick->LayoutGroup(group);
        }
    }

    // Give each group a consecutive slice of the draw list. Filling those
    // slices in scene order preserves which brick wins at equal pixel depth.
    m_drawOrder.resize(brickCount);
    for (Blok *brick : m_vpoBloks)
    {
        size_t &next = m_groupWriteOffsets[brick->GetGroup() - 1];
        m_drawOrder[next++] = brick;
    }
}

void GameState::Draw()
{
    PrepareDrawOrder();
    for (Blok *brick : m_drawOrder)
        brick->DrawBlok();
}

// Move each construction as a unit. A brick on any surviving display is
// enough to keep the construction reachable, even if it spans a seam.
void GameState::AdjustToDisplays(const MonitorLayout &layout, int dx, int dy,
                                 int heightChange)
{
    if (layout.Empty())
        return;
    PrepareDrawOrder();
    std::set<b2BodyId> shiftedBodies;
    size_t first = 0;
    for (size_t end : m_groupWriteOffsets)
    {
        bool visible = false;
        for (size_t i = first; i < end && !visible; ++i)
        {
            Blok *brick = m_drawOrder[i];
            visible = layout.MonitorIndexAtVirtual(
                          brick->GetX() + dx + brick->Size().width / 2,
                          brick->GetY() + dy + brick->Size().height / 2) >= 0;
        }
        int moveX = dx;
        int moveY = dy;
        if (!visible)
        {
            Blok *anchor = m_drawOrder[first];
            LayoutPoint at{anchor->GetX() + dx, anchor->GetY() + dy};
            LayoutPoint recovered = layout.NearestPlacement(
                at, anchor->Size().width, anchor->Size().height);
            moveX += recovered.x - at.x;
            moveY += recovered.y - at.y;
        }
        for (size_t i = first; i < end; ++i)
            m_drawOrder[i]->ShiftDesktopPosition(moveX, moveY, heightChange,
                                                 shiftedBodies);
        Blok *anchor = m_drawOrder[first];
        BrickSize size = layout.BrickSizeAt({anchor->GetX(), anchor->GetY()},
                                            anchor->Size());
        if (!(size == anchor->Size()))
            anchor->ResizeConstruction(size);
        FitBricks(layout, m_drawOrder.begin() + first, m_drawOrder.begin() + end);
        first = end;
    }
}

void GameState::CancelDrag()
{
    PHYSICS.OnMouseUp();
    if (m_iState == GS_Drag_Mating)
        SetState(GS_Drag_Free); // Release the preview without snapping it.
    SetState(GS_Static);
    m_poMovingMate = nullptr;
    RENDER.m_bRight = false;
}
