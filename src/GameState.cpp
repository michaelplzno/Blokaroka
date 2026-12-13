#define NOMINMAX
#include "GameState.h"

GameState GAMESTATE;

void GameState::GenerateRandomBloks()
{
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

        int width = rand() % 3;

        // Spawn on the primary monitor, in virtual coordinates.
        MonitorRect primary = RENDER.GetLayout().PrimaryVirtualRect();
        int spawnWidth = primary.Width() > 1 ? primary.Width() - 1 : 1;
        int spawnHeight = primary.Height() > 1 ? primary.Height() - 1 : 1;
        int spawnX = primary.left + rand() % spawnWidth;
        int spawnY = primary.top + rand() % spawnHeight;

        m_vpoBloks.push_back(new Blok(color, spawnX, spawnY));

        for (int i = 0; i < pow(2.0f, width) - 1; i++)
        {
            Blok *newLego = new Blok(color, spawnX, spawnY);
            m_vpoBloks.back()->AttachLeft(newLego);
            m_vpoBloks.push_back(newLego);
        }
    }
}

void GameState::Update()
{
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {

        if (!m_vpoBloks[i]->PhysicsInited())
        {
            b2BodyId body = PHYSICS.GenerateBody();
            b2Rot rot = b2Rot_identity;
            b2Body_SetTransform(body, m_vpoBloks[i]->GetPhysicsPos(), rot);
            b2Body_SetUserData(body, m_vpoBloks[i]);

            m_vpoBloks[i]->InitPhysics(body);

            m_vpoBloks[i]->SetBlokRenderPosition(m_vpoBloks[i]->GetX(),
                                                 m_vpoBloks[i]->GetY());
        }
        else
        {
            m_vpoBloks[i]->SetPosFromPhysics();
        }
    }
}

void GameState::ClearBloks()
{
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        std::set<b2BodyId> toDestroy;
        m_vpoBloks[i]->ClearPhysics(&toDestroy);

        for (std::set<b2BodyId>::iterator it = toDestroy.begin();
             it != toDestroy.end(); ++it)
        {
            PHYSICS.DestroyBody(*it);
        }

        delete m_vpoBloks[i];
    }

    m_vpoBloks.clear();
}

void GameState::RegenPhysics()
{
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        if (!m_vpoBloks[i]->PhysicsInited())
        {
            m_vpoBloks[i]->SetBlokRenderPosition(m_vpoBloks[i]->GetX(),
                                                 m_vpoBloks[i]->GetY());

            b2BodyId body = PHYSICS.GenerateBody();
            b2Rot rot = b2Rot_identity;
            b2Body_SetTransform(body, m_vpoBloks[i]->GetPhysicsPos(), rot);
            b2Body_SetUserData(body, m_vpoBloks[i]);

            m_vpoBloks[i]->InitPhysics(body);
        }
    }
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
                m_poSelectedBlok->Mate();

                std::set<b2BodyId> toDestroy;
                m_poSelectedBlok->ClearPhysics(&toDestroy);
                if (m_poStaticMate != NULL)
                {
                    m_poStaticMate->ClearPhysics(&toDestroy);
                }

                for (std::set<b2BodyId>::iterator it = toDestroy.begin();
                     it != toDestroy.end(); ++it)
                {
                    PHYSICS.DestroyBody(*it);
                }

                m_poSelectedBlok->SetMarks(0);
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
    // m_poSelectedLego->CalculateWeights();
}

void GameState::SetSplitDragging(Blok *poDragged, int x, int y)
{
    m_poSelectedBlok = poDragged;
    SetState(GS_Drag_Splitting);
    m_poSelectedBlok->SetRenderState(Blok::BRS_NO_ATTACH);
    // m_poSelectedLego->CalculateWeights();
}

void GameState::MoveSelected(int x, int y, int deltaX, int deltaY)
{
    if (m_iState == GS_Drag_Mating)
    {
        m_iMateDeltaX += deltaX;
        m_iMateDeltaY += deltaY;

        if ((m_iMateDeltaY < -BLOK_MATE_LENGTH * .5f && m_bMateUp) ||
            (m_iMateDeltaY > BLOK_MATE_LENGTH * .5f && !m_bMateUp))

        {
            PHYSICS.OnMouseUp();

            SetState(GS_Static);
        }
        else if (std::abs(m_iMateDeltaX) > 1.5f * BLOK_MATE_LENGTH ||
                 std::abs(m_iMateDeltaY) > 0.6f * BLOK_MATE_LENGTH)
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
            Blok *mate = m_poSelectedBlok->FindMate();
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

    // Virtual screen origin these coordinates are relative to, so a
    // save stays on the same physical pixels if monitors move.
    out << "~o " << RENDER.GetLayout().VirtualLeft() << " "
        << RENDER.GetLayout().VirtualTop() << std::endl;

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

bool GameState::ReadGamestate(std::wstring wstrName)
{
    std::ifstream in;

    in.open(wstrName, std::ofstream::in);

    if (!in.is_open())
    {
        return false;
    }

    int savedOriginX = 0;
    int savedOriginY = 0;
    bool hasSavedOrigin = false;

    while (in.peek() == '~')
    {
        char tilda;
        char setting;
        int value;
        in >> tilda >> setting >> value;
        if (setting == 'g')
        {
            PHYSICS.ChangeGravity(value != 0 ? -10.0f : 0.0f);
        }
        else if (setting == 'd')
        {
            PHYSICS.SetDebugRender(value != 0);
        }
        else if (setting == 'c')
        {
            SetColorsForMenu(value);
        }
        else if (setting == 'o')
        {
            in >> savedOriginY;
            savedOriginX = value;
            hasSavedOrigin = true;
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

    // Saved coordinates are relative to the saved virtual origin.
    // Legacy saves have no origin line: their coordinates were
    // absolute screen pixels, which is an origin of (0,0). Convert
    // both to the current virtual coordinate space so bloks load on
    // the same physical pixels they were saved on.
    int currentOriginX = RENDER.GetLayout().VirtualLeft();
    int currentOriginY = RENDER.GetLayout().VirtualTop();
    int originDeltaX = (hasSavedOrigin ? savedOriginX : 0) - currentOriginX;
    int originDeltaY = (hasSavedOrigin ? savedOriginY : 0) - currentOriginY;

    in >> i;
    while (i >= 0)
    {
        in >> x >> y >> color;
        Blok *temp = new Blok(color, x + originDeltaX, y + originDeltaY);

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
    in.close();

    // Recover any bloks that are now outside the valid virtual screen
    // area (e.g. saved on a monitor that was removed). Use the current
    // layout's clamp area to reanchor them within surviving bounds.
    MonitorRect clampRect = RENDER.GetLayout().PrimaryVirtualRect();
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        Blok *b = m_vpoBloks[i];
        if (b->GetX() < clampRect.left || b->GetX() > clampRect.right - BLOK_WIDTH ||
            b->GetY() < clampRect.top || b->GetY() > clampRect.bottom - BLOK_HEIGHT)
        {
            RecoverBlok(b, clampRect);
        }
    }

    // Regroup bloks after recovery so group numbers are consistent.
    RegroupBloks();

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

            m_poStaticMate->SetStatic(true);

            return m_vpoBloks[i];
        }
    }
    return NULL;
}

void GameState::Draw(HDC hdc)
{
    RegroupBloks();

    std::set<Blok *> drawnBloks; // Temporary set to track drawn Bloks
    int currentGroup = 0;

    // Draw the Bloks in groups
    while (drawnBloks.size() < m_vpoBloks.size())
    {
        for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
        {
            if (m_vpoBloks[i]->GetGroup() == currentGroup)
            {
                m_vpoBloks[i]->DrawBlok(hdc);
                drawnBloks.insert(m_vpoBloks[i]); // Add to the set
            }
        }
        currentGroup++;
    }
}

void GameState::ResetPhysics()
{
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        m_vpoBloks[i]->SetStatic(true);
        m_vpoBloks[i]->SetStatic(false);
    }
}

void GameState::TranslateAllBloks(int deltaX, int deltaY,
                                  const MonitorRect &clampRect)
{
    int maxX = clampRect.right - BLOK_WIDTH;
    int maxY = clampRect.bottom - BLOK_HEIGHT;

    std::set<Blok *> visited;
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        Blok *leader = m_vpoBloks[i];
        if (visited.count(leader))
        {
            continue;
        }

        // Collect this whole connected group so it is moved only once,
        // rigidly, via its leader.
        std::vector<Blok *> stack;
        stack.push_back(leader);
        while (!stack.empty())
        {
            Blok *current = stack.back();
            stack.pop_back();
            if (visited.count(current))
            {
                continue;
            }
            visited.insert(current);
            if (current->HasLeft())
            {
                stack.push_back(const_cast<Blok *>(current->GetLeft()));
            }
            if (current->HasRight())
            {
                stack.push_back(const_cast<Blok *>(current->GetRight()));
            }
            if (current->HasTop())
            {
                stack.push_back(const_cast<Blok *>(current->GetTop()));
            }
            if (current->HasBottom())
            {
                stack.push_back(const_cast<Blok *>(current->GetBottom()));
            }
        }

        int newX = leader->GetX() + deltaX;
        int newY = leader->GetY() + deltaY;
        if (maxX >= clampRect.left)
        {
            newX = newX < clampRect.left ? clampRect.left
                                         : (newX > maxX ? maxX : newX);
        }
        else
        {
            newX = leader->GetX();
        }
        if (maxY >= clampRect.top)
        {
            newY = newY < clampRect.top ? clampRect.top
                                        : (newY > maxY ? maxY : newY);
        }
        else
        {
            newY = leader->GetY();
        }

        int newRenderX = leader->GetRenderX() + deltaX;
        int newRenderY = leader->GetRenderY() + deltaY;
        if (maxX >= clampRect.left)
        {
            newRenderX = newRenderX < clampRect.left
                             ? clampRect.left
                             : (newRenderX > maxX ? maxX : newRenderX);
        }
        else
        {
            newRenderX = leader->GetRenderX();
        }
        if (maxY >= clampRect.top)
        {
            newRenderY = newRenderY < clampRect.top
                             ? clampRect.top
                             : (newRenderY > maxY ? maxY : newRenderY);
        }
        else
        {
            newRenderY = leader->GetRenderY();
        }

        leader->SetBlokPosition(newX, newY);
        leader->SetBlokRenderPosition(newRenderX, newRenderY);
    }

    // Recover any groups that now have leaders outside the valid clamp area.
    // This handles the case where a monitor was unplugged and its blocks
    // are now outside the surviving virtual screen bounds.
    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        Blok *b = m_vpoBloks[i];
        if (b->GetX() < clampRect.left || b->GetX() > maxX ||
            b->GetY() < clampRect.top || b->GetY() > maxY)
        {
            // Block is outside the valid area; try to reanchor it to the
            // nearest surviving work area within the clamp rect.
            RecoverBlok(b, clampRect);
        }
    }
}

void GameState::RecoverBlok(Blok *b, const MonitorRect &clampRect)
{
    // Try to reanchor the blok to the nearest valid position within
    // the clamp rect, keeping its group affiliation if possible.
    int candidateX = clampRect.left + (b->GetX() - clampRect.left) % (clampRect.right - clampRect.left);
    int candidateY = clampRect.top + (b->GetY() - clampRect.top) % (clampRect.bottom - clampRect.top);
    candidateX = candidateX < clampRect.left ? clampRect.left : (candidateX > clampRect.right - BLOK_WIDTH ? clampRect.right - BLOK_WIDTH : candidateX);
    candidateY = candidateY < clampRect.top ? clampRect.top : (candidateY > clampRect.bottom - BLOK_HEIGHT ? clampRect.bottom - BLOK_HEIGHT : candidateY);

    b->SetBlokPosition(candidateX, candidateY);
    b->SetBlokRenderPosition(candidateX + b->GetRenderX() - b->GetX(), candidateY + b->GetRenderY() - b->GetY());
}

void GameState::RegroupBloks()
{
    int currentGroup = 1; // current group of bloks

    std::map<Blok *, int> used; // map for marking bloks where we already were

    // Use the monitor layout to determine valid work areas and gaps.
    // We need the layout to know which areas are surviving monitors vs gaps.
    // The layout is accessed through RENDER.GetLayout(), but GameState doesn't
    // have direct access to Renderer. Instead, we re-group based on surviving
    // connections and then validate against the known layout later.

    for (unsigned int i = 0; i < m_vpoBloks.size(); i++)
    {
        if (used[m_vpoBloks[i]] == 0)
        {
            m_vpoBloks[i]->Regroup(used, currentGroup);
            currentGroup++;
        }
    }

    // After regrouping, validate that no group spans across gaps or removed
    // monitor areas. Blocks that are outside the effective virtual screen
    // (as determined by the current layout) should be recovered.
    // The recovery is handled by TranslateAllBloks' post-processing above.
}