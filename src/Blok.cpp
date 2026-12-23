#include "Blok.h"
#include <algorithm>

// Start at one brick and lay out its connected neighbors. Marking each brick
// before following its links lets a closed loop of bricks meet itself safely.
// Use the current dimensions so attached bricks grow together during the pop.
size_t Blok::LayoutGroup(int group)
{
    m_iGroup = group;
    size_t count = 1;

    if (HasTop() && m_poTop->GetGroup() == 0)
    {
        m_poTop->m_iRenderX = m_iRenderX;
        m_poTop->m_iRenderY = m_iRenderY - m_height;
        count += m_poTop->LayoutGroup(group);
    }

    if (HasLeft() && m_poLeft->GetGroup() == 0)
    {
        m_poLeft->m_iRenderX = m_iRenderX - m_width;
        m_poLeft->m_iRenderY = m_iRenderY;
        count += m_poLeft->LayoutGroup(group);
    }

    if (HasBottom() && m_poBottom->GetGroup() == 0)
    {
        m_poBottom->m_iRenderX = m_iRenderX;
        m_poBottom->m_iRenderY = m_iRenderY + m_height;
        count += m_poBottom->LayoutGroup(group);
    }

    if (HasRight() && m_poRight->GetGroup() == 0)
    {
        m_poRight->m_iRenderX = m_iRenderX + m_width;
        m_poRight->m_iRenderY = m_iRenderY;
        count += m_poRight->LayoutGroup(group);
    }
    return count;
}

// Animate in the original artwork's units, then round to physical pixels.
void Blok::SetPopWidth(int referenceWidth)
{
    m_width = (referenceWidth * m_size.width + BrickSize::baseWidth / 2) /
              BrickSize::baseWidth;
    int referenceHeight =
        referenceWidth + BrickSize::baseHeight - BrickSize::baseWidth;
    m_height = (referenceHeight * m_size.height + BrickSize::baseHeight / 2) /
               BrickSize::baseHeight;
}

int Blok::GetColorID()
{
    if (m_wColor == COLOR_WHITE)
    {
        return 0;
    }
    else if (m_wColor == COLOR_RED || m_wColor == COLOR_AMETHYST_0 ||
             m_wColor == COLOR_TOPAZ_0 || m_wColor == COLOR_PERIDOT_0)
    {
        return 1;
    }
    else if (m_wColor == COLOR_YELLOW || m_wColor == COLOR_AMETHYST_1 ||
             m_wColor == COLOR_TOPAZ_1 || m_wColor == COLOR_PERIDOT_1)
    {
        return 2;
    }
    else if (m_wColor == COLOR_GREEN || m_wColor == COLOR_AMETHYST_2 ||
             m_wColor == COLOR_TOPAZ_2 || m_wColor == COLOR_PERIDOT_2)
    {
        return 3;
    }
    else if (m_wColor == COLOR_BLUE || m_wColor == COLOR_AMETHYST_3 ||
             m_wColor == COLOR_TOPAZ_3 || m_wColor == COLOR_PERIDOT_3)
    {
        return 4;
    }

    return -1;
}

// Scale all three color channels alike. Capping each one keeps bright
// highlights from wrapping back to black when they exceed the byte range.
static COLORREF Shade(COLORREF color, float brightness)
{
    const auto channel = [brightness](BYTE value) {
        return static_cast<BYTE>((std::min)(255.0f, value * brightness));
    };
    return RGB(channel(GetRValue(color)), channel(GetGValue(color)),
               channel(GetBValue(color)));
}

void Blok::DrawBlok() const
{
    DrawBlok(RENDER);
}

void Blok::DrawBlok(Renderer &target) const
{
    const float brightness = m_iRenderState == BRS_GLOW ? 1.5f : 1.0f;
    const bool lifted = m_iRenderState == BRS_LIFTED;
    const float fAlpha = lifted ? 0.65f : (m_iRenderState == BRS_NO_ATTACH ? 0.5f : 1.0f);
    const COLORREF darker = Shade(m_wColor, 0.4f * brightness);
    const COLORREF brighter = Shade(m_wColor, 1.6f * brightness);
    const COLORREF brightest = Shade(m_wColor, 2.25f);
    const COLORREF normal = Shade(m_wColor, brightness);

    // A train preview floats above the desktop, with normal depth within it.
    const unsigned int depth = ComputeDepth(target) | (lifted ? 0x80000000u : 0u);
    target.Rectangle(m_iRenderX, m_iRenderY, m_iRenderX + m_width,
                     m_iRenderY + m_height, normal, depth, fAlpha);

    for (int i = 0; i < m_width / 2; i++)
    {
        if (i + 1 >= m_width / 2)
        {
            target.VerticalLine(m_iRenderY - i, m_iRenderY + m_height - i,
                                m_iRenderX - i, 0, depth, fAlpha);
            target.HorizontalLine(m_iRenderX - i, m_iRenderX + m_width - i,
                                  m_iRenderY - i, 0, depth, fAlpha);
        }
        else
        {
            target.VerticalLine(m_iRenderY - i, m_iRenderY + m_height - i,
                                m_iRenderX - i, darker, depth, fAlpha);
            target.HorizontalLine(m_iRenderX - i, m_iRenderX + m_width - i,
                                  m_iRenderY - i, brighter, depth, fAlpha);
        }

        target.SetPixel(m_iRenderX - i, m_iRenderY + m_height - i, 0, depth,
                        fAlpha);

        if (m_poRight == NULL)
        {
            target.SetPixel(m_iRenderX + m_width - i, m_iRenderY - i, 0, depth,
                            fAlpha);
        }
    }

    target.HorizontalLine(m_iRenderX, m_iRenderX + m_width,
                          m_iRenderY + m_height, 0, depth, fAlpha);

    if (m_poRight == NULL)
    {
        target.VerticalLine(m_iRenderY, m_iRenderY + m_height,
                            m_iRenderX + m_width, 0, depth, fAlpha);
    }

    if (m_poTop == NULL && m_iRenderState != BRS_NO_ATTACH)
    {
        // Draw the exposed stud one vertical slice at a time. Its curved
        // outline and moving highlight give a flat bitmap the look of plastic.
        int start = (int)(m_iRenderX + m_width * .15f);
        int end = (int)(m_iRenderX + m_width * .85f);
        int mid = (int)(m_iRenderX + m_width * .5f);

        const int span = (std::max)(1, end - start);
        int height = (int)(m_height * .25f);
        int radius = (int)(m_width * .35f);

        for (int i = start; i <= end; i++)
        {
            int baseY = m_iRenderY - m_width / 4;
            int baseX = i - m_width / 4;

            // Rounding the diameter can put an edge sample just outside the
            // circle, especially when the startup animation is only pixels
            // wide.
            int dx = i - mid;
            int heightSquared = (std::max)(0, radius * radius - dx * dx);
            float realHeight =
                0.5f * std::sqrt(static_cast<float>(heightSquared));
            float chopped = realHeight - ((int)realHeight);
            baseY += (int)(realHeight);

            float PercentDone = static_cast<float>(i - start) / span;
            COLORREF myColor;

            if (i == start || i == end)
            {
                myColor = 0;
            }
            else if (PercentDone <= .5f)
            {
                PercentDone *= 2.0f;
                float newR = GetRValue(darker) * (1.0f - PercentDone) +
                             GetRValue(normal) * PercentDone;
                float newG = GetGValue(darker) * (1.0f - PercentDone) +
                             GetGValue(normal) * PercentDone;
                float newB = GetBValue(darker) * (1.0f - PercentDone) +
                             GetBValue(normal) * PercentDone;

                myColor = RGB(newR, newG, newB);
            }
            else if (PercentDone <= .75f)
            {
                PercentDone -= .5f;
                PercentDone *= 4.0f;
                float newR = GetRValue(normal) * (1.0f - PercentDone) +
                             GetRValue(brightest) * PercentDone;
                float newG = GetGValue(normal) * (1.0f - PercentDone) +
                             GetGValue(brightest) * PercentDone;
                float newB = GetBValue(normal) * (1.0f - PercentDone) +
                             GetBValue(brightest) * PercentDone;

                myColor = RGB(newR, newG, newB);
            }
            else
            {
                PercentDone -= .75f;
                PercentDone *= 4.0f;
                float newR = GetRValue(brightest) * (1.0f - PercentDone) +
                             GetRValue(normal) * PercentDone;
                float newG = GetGValue(brightest) * (1.0f - PercentDone) +
                             GetGValue(normal) * PercentDone;
                float newB = GetBValue(brightest) * (1.0f - PercentDone) +
                             GetBValue(normal) * PercentDone;

                myColor = RGB(newR, newG, newB);
            }

            target.VerticalLine(baseY - height, baseY, baseX, myColor, depth);

            if (i != start && i != end)
            {
                target.VerticalLine(
                    baseY - 2 * (baseY - (m_iRenderY - m_width / 4)) - height,
                    baseY - height, baseX, brighter, depth);
            }

            float AA = 1.0f - abs(chopped);
            float newR =
                GetRValue(brighter) * (1.0f - AA) + GetRValue(myColor) * AA;
            float newG =
                GetGValue(brighter) * (1.0f - AA) + GetGValue(myColor) * AA;
            float newB =
                GetBValue(brighter) * (1.0f - AA) + GetBValue(myColor) * AA;
            COLORREF AACol = RGB(newR, newG, newB);

            if (i != start && i != end)
            {
                target.SetPixel(baseX, baseY - height, AACol, depth, fAlpha);

                target.SetPixel(
                    baseX,
                    baseY - 2 * (baseY - (m_iRenderY - m_width / 4)) - height,
                    RGB(newR * (1.0f - AA), newG * (1.0f - AA),
                        newB * (1.0f - AA)),
                    depth, fAlpha);
                target.SetPixel(baseX,
                                baseY -
                                    2 * (baseY - (m_iRenderY - m_width / 4)) -
                                    height - 1,
                                0, depth, (1.0f - AA) * fAlpha);
            }
            newR = GetRValue(myColor) * (1.0f - AA) + GetRValue(brighter) * AA;
            newG = GetGValue(myColor) * (1.0f - AA) + GetGValue(brighter) * AA;
            newB = GetBValue(myColor) * (1.0f - AA) + GetBValue(brighter) * AA;
            AACol = RGB(newR, newG, newB);
            if (i != start && i != end)
            {
                target.SetPixel(baseX, baseY, AACol, depth, fAlpha);
            }
        }
    }
}

bool Blok::CursorIntersectsPoint(int x, int y)
{
    if (!HasLeft())
    {
        if (x <= m_iX - m_size.width / 2)
        {
            return false;
        }

        if (x >= m_iX + m_size.width)
        {
            return false;
        }
    }
    else
    {
        if (x <= m_iX)
        {
            return false;
        }

        if (x >= m_iX + m_size.width)
        {
            return false;
        }
    }

    if (!HasTop())
    {
        if (y <= m_iY - m_size.width / 2)
        {
            return false;
        }

        if (y >= m_iY + m_size.height)
        {
            return false;
        }
    }
    else
    {
        if (y <= m_iY)
        {
            return false;
        }

        if (y >= m_iY + m_size.height)
        {
            return false;
        }
    }

    return true;
}

bool Blok::IntersectsPoint(int x, int y)
{
    if (x < m_iX)
    {
        return false;
    }
    if (x > m_iX + m_size.width)
    {
        return false;
    }

    if (y > m_iY + m_size.height)
    {
        return false;
    }

    if (y < m_iY)
    {
        return false;
    }

    return true;
}

bool Blok::IntersectsBlok(Blok *poOther)
{
    return m_iX <= poOther->m_iX + poOther->m_size.width &&
           poOther->m_iX <= m_iX + m_size.width &&
           m_iY <= poOther->m_iY + poOther->m_size.height &&
           poOther->m_iY <= m_iY + m_size.height;
}

bool Blok::IntersectsAnyBlok()
{
    SetMarks(1);

    bool ret = RecursiveIntersectsAnyBlok();
    SetMarks(0);

    return ret;
}

bool Blok::CanMateWithBlok(Blok *poOther)
{
    if (!HasBottom() && !poOther->HasTop())
    {
        if (m_iY + m_size.height + m_size.width > poOther->m_iY &&
            m_iY + m_size.height < poOther->m_iY &&
            m_iX > poOther->m_iX - m_size.width / 2.0f &&
            m_iX < poOther->m_iX + m_size.width / 2.0f)
        {
            GAMESTATE.SetMateUp(false);
            return true;
        }
    }

    if (!HasTop() && !poOther->HasBottom())
    {
        if (m_iY - m_size.width < poOther->m_iY + poOther->m_size.height &&
            m_iY > poOther->m_iY + poOther->m_size.height &&
            m_iX > poOther->m_iX - m_size.width / 2.0f &&
            m_iX < poOther->m_iX + m_size.width / 2.0f)
        {
            GAMESTATE.SetMateUp(true);
            return true;
        }
    }

    return false;
}

Blok *Blok::FindMate(const MonitorLayout &layout)
{
    SetMarks(1);
    Blok *ret = RecursiveFindMate();
    SetMarks(1);

    if (ret == NULL)
    {
        SetMarks(0);
        ClearMates();
        SetMarks(0);
        return NULL;
    }

    if (!PrepareSnap(ret, layout))
        return nullptr;
    ret->SetStatic(true);

    Blok *moving = GAMESTATE.GetMovingMate();
    int previewGap = static_cast<int>(moving->Size().width * 0.25f);
    int previewY = moving->GetY() < ret->GetY()
                       ? ret->GetY() - moving->Size().height - previewGap
                       : ret->GetY() + ret->Size().height + previewGap;
    moving->SetBlokRenderPosition(ret->GetX(), previewY);
    return ret;
}

bool Blok::PrepareSnap(Blok *ret, const MonitorLayout &layout)
{
    SetMarks(1);
    ret->SetMarks(3);
    if (!GAMESTATE.SnapCellsAreFree(layout))
    {
        ret->SetMarks(0);
        SetMarks(0);
        ClearMates();
        SetMarks(0);
        return false;
    }
    RecursiveMakeMatches();
    ret->SetMarks(0);
    SetMarks(0);
    return true;
}

Blok *Blok::RecursiveFindMate()
{
    m_iMark = 2;

    Blok *b = GAMESTATE.MateSearch(this);

    if (b != NULL)
    {
        return b;
    }

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 1)
        {
            Blok *found = m_poLeft->RecursiveFindMate();

            if (found != NULL)
                return found;
        }
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 1)
        {
            Blok *found = m_poRight->RecursiveFindMate();

            if (found != NULL)
                return found;
        }
    }

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 1)
        {
            Blok *found = m_poTop->RecursiveFindMate();

            if (found != NULL)
                return found;
        }
    }

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 1)
        {
            Blok *found = m_poBottom->RecursiveFindMate();

            if (found != NULL)
                return found;
        }
    }

    return NULL;
}

void Blok::RecursiveMakeMatches()
{
    m_iMark = 2;

    m_poTopDesiredMate = NULL;
    m_poBottomDesiredMate = NULL;

    const LayoutPoint cell = GAMESTATE.SnapCell(*this, true);
    for (Blok *other : GAMESTATE.m_vpoBloks)
    {
        if (other->m_iMark != 3)
            continue;
        const LayoutPoint target = GAMESTATE.SnapCell(*other, false);
        if (cell.x != target.x)
            continue;
        if (target.y == cell.y - 1 && !HasTop() && !other->HasBottom())
            m_poTopDesiredMate = other;
        else if (target.y == cell.y + 1 && !HasBottom() && !other->HasTop())
            m_poBottomDesiredMate = other;
    }

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 1)
        {
            m_poLeft->RecursiveMakeMatches();
        }
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 1)
        {
            m_poRight->RecursiveMakeMatches();
        }
    }

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 1)
        {
            m_poTop->RecursiveMakeMatches();
        }
    }

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 1)
        {
            m_poBottom->RecursiveMakeMatches();
        }
    }
}

void Blok::SetBlokPosition(int x, int y)
{
    RecursiveFixNeighbors(x, y);
    SetMarks(0);
}

void Blok::SetBlokRenderPosition(int x, int y)
{
    RecursiveFixRenderNeighbors(x, y);
    SetMarks(0);
}

void Blok::AttachLeft(Blok *poLeft, bool bMoveOther)
{
    m_poLeft = poLeft;
    if (bMoveOther)
        m_poLeft->SetBlokPosition(m_iX - m_size.width, m_iY);
    if (bMoveOther)
        m_poLeft->SetBlokRenderPosition(m_iRenderX - m_size.width, m_iRenderY);

    m_poLeft->m_poRight = this;
}

void Blok::AttachRight(Blok *poRight, bool bMoveOther)
{
    m_poRight = poRight;
    if (bMoveOther)
        m_poRight->SetBlokPosition(m_iX + m_size.width, m_iY);
    if (bMoveOther)
        m_poRight->SetBlokRenderPosition(m_iRenderX - m_size.width, m_iRenderY);

    m_poRight->m_poLeft = this;
}

void Blok::AttachTop(Blok *poTop, bool bMoveOther)
{
    m_poTop = poTop;
    if (bMoveOther)
        m_poTop->SetBlokPosition(m_iX, m_iY - m_size.height);

    m_poTop->m_poBottom = this;
}

void Blok::AttachBottom(Blok *poBottom, bool bMoveOther)
{
    m_poBottom = poBottom;

    if (bMoveOther)
        m_poBottom->SetBlokPosition(m_iX, m_iY + m_size.height);

    m_poBottom->m_poTop = this;
}

void Blok::SetMarks(int mark)
{
    if (m_iMark == mark)
    {
        return;
    }

    m_iMark = mark;

    if (m_poLeft != NULL && m_poLeft->m_iMark != mark)
    {
        m_poLeft->SetMarks(mark);
    }

    if (m_poRight != NULL && m_poRight->m_iMark != mark)
    {
        m_poRight->SetMarks(mark);
    }

    if (m_poTop != NULL && m_poTop->m_iMark != mark)
    {
        m_poTop->SetMarks(mark);
    }

    if (m_poBottom != NULL && m_poBottom->m_iMark != mark)
    {
        m_poBottom->SetMarks(mark);
    }
}

int Blok::ComputeDepth(const Renderer &target) const
{
    // The artwork projects up and left. At the same height the left blok's
    // front face covers its neighbour's shaded side, in either save order.
    return ((target.GetHeight() - m_iRenderY) * target.GetWidth() +
            target.GetWidth() - m_iRenderX);
}

void Blok::SetColorForMenu(int menu)
{
    int id = GetColorID();
    if (id == 1)
    {
        if (menu == MENU_AMETHYST)
        {
            m_wColor = COLOR_AMETHYST_0;
        }
        else if (menu == MENU_TOPAZ)
        {
            m_wColor = COLOR_TOPAZ_0;
        }
        else if (menu == MENU_PERIDOT)
        {
            m_wColor = COLOR_PERIDOT_0;
        }
        else
        {
            m_wColor = COLOR_RED;
        }
    }
    else if (id == 2)
    {
        if (menu == MENU_AMETHYST)
        {
            m_wColor = COLOR_AMETHYST_1;
        }
        else if (menu == MENU_TOPAZ)
        {
            m_wColor = COLOR_TOPAZ_1;
        }
        else if (menu == MENU_PERIDOT)
        {
            m_wColor = COLOR_PERIDOT_1;
        }
        else
        {
            m_wColor = COLOR_YELLOW;
        }
    }
    else if (id == 3)
    {
        if (menu == MENU_AMETHYST)
        {
            m_wColor = COLOR_AMETHYST_2;
        }
        else if (menu == MENU_TOPAZ)
        {
            m_wColor = COLOR_TOPAZ_2;
        }
        else if (menu == MENU_PERIDOT)
        {
            m_wColor = COLOR_PERIDOT_2;
        }
        else
        {
            m_wColor = COLOR_GREEN;
        }
    }
    else if (id == 4)
    {
        if (menu == MENU_AMETHYST)
        {
            m_wColor = COLOR_AMETHYST_3;
        }
        else if (menu == MENU_TOPAZ)
        {
            m_wColor = COLOR_TOPAZ_3;
        }
        else if (menu == MENU_PERIDOT)
        {
            m_wColor = COLOR_PERIDOT_3;
        }
        else
        {
            m_wColor = COLOR_BLUE;
        }
    }
}

void Blok::RecursiveFixNeighbors(int x, int y)
{
    if (m_iMark != 0)
    {
        return;
    }

    m_iMark = 1;

    m_iX = x;
    m_iY = y;

    if (m_physicsBodyId.index1 != 0)
    {
        Renderer::Pixel p(m_iX, m_iY);

        b2Vec2 phys = p.ToPhysics();

        b2Body_SetTransform(m_physicsBodyId, phys - m_shapePos, b2Rot_identity);
        b2Body_SetLinearVelocity(m_physicsBodyId, b2Vec2_zero);
    }

    if (m_poLeft != NULL)
    {
        m_poLeft->RecursiveFixNeighbors(x - m_size.width, y);
    }

    if (m_poRight != NULL)
    {
        m_poRight->RecursiveFixNeighbors(x + m_size.width, y);
    }

    if (m_poTop != NULL)
    {
        m_poTop->RecursiveFixNeighbors(x, y - m_size.height);
    }

    if (m_poBottom != NULL)
    {
        m_poBottom->RecursiveFixNeighbors(x, y + m_size.height);
    }
}

void Blok::RecursiveFixRenderNeighbors(int x, int y)
{
    if (m_iMark != 0)
    {
        return;
    }

    m_iMark = 1;

    m_iRenderX = x;
    m_iRenderY = y;

    if (m_poLeft != NULL)
    {
        m_poLeft->RecursiveFixRenderNeighbors(x - m_size.width, y);
    }

    if (m_poRight != NULL)
    {
        m_poRight->RecursiveFixRenderNeighbors(x + m_size.width, y);
    }

    if (m_poTop != NULL)
    {
        m_poTop->RecursiveFixRenderNeighbors(x, y - m_size.height);
    }

    if (m_poBottom != NULL)
    {
        m_poBottom->RecursiveFixRenderNeighbors(x, y + m_size.height);
    }
}

bool Blok::RecursiveIntersectsAnyBlok()
{
    m_iMark = 2;

    for (unsigned int i = 0; i < GAMESTATE.m_vpoBloks.size(); i++)
    {
        if (GAMESTATE.m_vpoBloks[i]->m_iMark == 0 &&
            GAMESTATE.m_vpoBloks[i]->IntersectsBlok(this))
        {
            return true;
        }
    }

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 1 && m_poLeft->RecursiveIntersectsAnyBlok())
            return true;
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 1 && m_poRight->RecursiveIntersectsAnyBlok())
            return true;
    }

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 1 && m_poTop->RecursiveIntersectsAnyBlok())
            return true;
    }

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 1 &&
            m_poBottom->RecursiveIntersectsAnyBlok())
            return true;
    }

    return false;
}

void Blok::RecursiveMate()
{
    m_iMark = 1;

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 0)
            m_poLeft->RecursiveMate();
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 0)
            m_poRight->RecursiveMate();
    }

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 0)
            m_poTop->RecursiveMate();
    }

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 0)
            m_poBottom->RecursiveMate();
    }

    if (m_poTopDesiredMate)
    {
        m_poTop = m_poTopDesiredMate;
        m_poTop->m_poBottom = this;

        m_poTopDesiredMate = NULL;
    }

    if (m_poBottomDesiredMate)
    {
        m_poBottom = m_poBottomDesiredMate;
        m_poBottom->m_poTop = this;
        m_poBottomDesiredMate = NULL;
    }
}

void Blok::Mate()
{
    std::set<b2BodyId> toDestroy;
    ClearPhysics(&toDestroy);
    GAMESTATE.GetStaticMate()->ClearPhysics(&toDestroy);

    for (std::set<b2BodyId>::iterator it = toDestroy.begin();
         it != toDestroy.end(); ++it)
    {
        PHYSICS.DestroyBody(*it);
    }

    RecursiveClearDistances();
    SetMarks(0);

    RecursiveClearHoldWeights();
    SetMarks(0);

    ResizeConstruction(GAMESTATE.GetStaticMate()->Size());
    RecursiveMate();
    SetMarks(0);

    GAMESTATE.GetStaticMate()->SetMarks(0);

    GAMESTATE.GetStaticMate()->RecursiveFixRenderNeighbors(
        GAMESTATE.GetStaticMate()->m_iX, GAMESTATE.GetStaticMate()->m_iY);
    SetMarks(0);

    GAMESTATE.GetStaticMate()->RecursiveFixNeighbors(
        GAMESTATE.GetStaticMate()->m_iX, GAMESTATE.GetStaticMate()->m_iY);
    SetMarks(0);

    ClearMates();
    SetMarks(0);

    GAMESTATE.RecordJoin(*this);
    GAMESTATE.PlayAttach();
}

void Blok::ClearMates()
{
    m_iMark = 1;

    m_poBottomDesiredMate = m_poTopDesiredMate = NULL;

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 0)
            m_poLeft->ClearMates();
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 0)
            m_poRight->ClearMates();
    }

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 0)
            m_poTop->ClearMates();
    }

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 0)
            m_poBottom->ClearMates();
    }
}

bool Blok::CanDetachUp()
{
    m_iMark = 1;
    bool bIsAttached = false;

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_iMark = 1;
    }

    for (Blok *iter = m_poRight; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_iMark = 1;
    }

    int iNewMark = 2;
    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poBottom)
        {
            bIsAttached = true;
            iNewMark++;
            if (!iter->m_poBottom->RecursiveCanDetachBlokUp(iNewMark))
            {
                SetMarks(0);
                return false;
            }
        }
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poBottom)
        {
            bIsAttached = true;
            iNewMark++;
            if (!iter->m_poBottom->RecursiveCanDetachBlokUp(iNewMark))
            {
                SetMarks(0);
                return false;
            }
        }
    }

    SetMarks(0);
    return bIsAttached;
}

bool Blok::RecursiveCanDetachBlokUp(int mark)
{
    m_iMark = mark;

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 1)
            return false;

        if (m_poBottom->m_iMark != mark)
        {
            if (!m_poBottom->RecursiveCanDetachBlokUp(mark))
            {
                return false;
            }
        }
    }

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 1)
            return true;

        if (m_poLeft->m_iMark != mark)
        {
            if (!m_poLeft->RecursiveCanDetachBlokUp(mark))
            {
                return false;
            }
        }
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 1)
            return true;

        if (m_poRight->m_iMark != mark)
        {
            if (!m_poRight->RecursiveCanDetachBlokUp(mark))
            {
                return false;
            }
        }
    }

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 1)
            return true;

        if (m_poTop->m_iMark != mark)
        {
            if (!m_poTop->RecursiveCanDetachBlokUp(mark))
            {
                return false;
            }
        }
    }

    return true;
}

void Blok::DetachUp()
{
    std::set<b2BodyId> toDestroy;
    ClearPhysics(&toDestroy);

    for (std::set<b2BodyId>::iterator it = toDestroy.begin();
         it != toDestroy.end(); ++it)
    {
        PHYSICS.DestroyBody(*it);
    }

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poBottom)
        {
            iter->m_poBottom->m_poTop = NULL;
            iter->m_poBottom = NULL;
        }
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poBottom)
        {
            iter->m_poBottom->m_poTop = NULL;
            iter->m_poBottom = NULL;
        }
    }

    GAMESTATE.PlayDetach();
}

//////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////

bool Blok::CanDetachDown()
{
    m_iMark = 1;
    bool bIsAttached = false;

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_iMark = 1;
    }

    for (Blok *iter = m_poRight; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_iMark = 1;
    }

    int iNewMark = 2;
    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poTop)
        {
            bIsAttached = true;
            iNewMark++;
            if (!iter->m_poTop->RecursiveCanDetachBlokDown(iNewMark))
            {
                SetMarks(0);
                return false;
            }
        }
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poTop)
        {
            bIsAttached = true;
            iNewMark++;
            if (!iter->m_poTop->RecursiveCanDetachBlokDown(iNewMark))
            {
                SetMarks(0);
                return false;
            }
        }
    }

    SetMarks(0);
    return bIsAttached;
}

bool Blok::RecursiveCanDetachBlokDown(int mark)
{
    m_iMark = mark;

    if (m_poTop != NULL)
    {
        if (m_poTop->m_iMark == 1)
            return false;

        if (m_poTop->m_iMark != mark)
        {
            if (!m_poTop->RecursiveCanDetachBlokDown(mark))
            {
                return false;
            }
        }
    }

    if (m_poLeft != NULL)
    {
        if (m_poLeft->m_iMark == 1)
            return true;

        if (m_poLeft->m_iMark != mark)
        {
            if (!m_poLeft->RecursiveCanDetachBlokDown(mark))
            {
                return false;
            }
        }
    }

    if (m_poRight != NULL)
    {
        if (m_poRight->m_iMark == 1)
            return true;

        if (m_poRight->m_iMark != mark)
        {
            if (!m_poRight->RecursiveCanDetachBlokDown(mark))
            {
                return false;
            }
        }
    }

    if (m_poBottom != NULL)
    {
        if (m_poBottom->m_iMark == 1)
            return true;

        if (m_poBottom->m_iMark != mark)
        {
            if (!m_poBottom->RecursiveCanDetachBlokDown(mark))
            {
                return false;
            }
        }
    }

    return true;
}

void Blok::DetachDown()
{
    std::set<b2BodyId> toDestroy;
    ClearPhysics(&toDestroy);

    for (std::set<b2BodyId>::iterator it = toDestroy.begin();
         it != toDestroy.end(); ++it)
    {
        PHYSICS.DestroyBody(*it);
    }

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poTop)
        {
            iter->m_poTop->m_poBottom = NULL;
            iter->m_poTop = NULL;
        }
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poTop)
        {
            iter->m_poTop->m_poBottom = NULL;
            iter->m_poTop = NULL;
        }
    }

    GAMESTATE.PlayDetach();
}

void Blok::CalculateDistances()
{
    return;

    RecursiveClearDistances();
    SetMarks(0);
    RecursiveCalculateDistances(0);
    SetMarks(0);
}

void Blok::RecursiveClearDistances()
{
    if (m_iMark == 1)
    {
        return;
    }

    m_iMark = 1;
    m_iDistance = -1;

    if (m_poLeft != NULL)
    {
        m_poLeft->RecursiveClearDistances();
    }

    if (m_poRight != NULL)
    {
        m_poRight->RecursiveClearDistances();
    }

    if (m_poTop != NULL)
    {
        m_poTop->RecursiveClearDistances();
    }

    if (m_poBottom != NULL)
    {
        m_poBottom->RecursiveClearDistances();
    }
}

void Blok::RecursiveCalculateDistances(int distance)
{
    if (m_iMark == 1)
    {
        return;
    }

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_iMark = 1;
        iter->m_iDistance = distance;
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_iMark = 1;
        iter->m_iDistance = distance;
    }

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poTop)
        {
            iter->m_poTop->RecursiveCalculateDistances(distance + 1);
        }

        if (iter->m_poBottom)
        {
            iter->m_poBottom->RecursiveCalculateDistances(distance + 1);
        }
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poTop)
        {
            iter->m_poTop->RecursiveCalculateDistances(distance + 1);
        }

        if (iter->m_poBottom)
        {
            iter->m_poBottom->RecursiveCalculateDistances(distance + 1);
        }
    }
}

void Blok::CalculateWeights()
{
    RecursiveClearHoldWeights();
    SetMarks(0);

    CalculateDistances();

    float w = GetWeight();

    char buff[300];
    sprintf_s(buff, 300, "Total Weight: %f", w);
}

float Blok::GetWeight()
{
    if (m_fBlockWeight >= 0)
    {
        return m_fBlockWeight;
    }

    float fMyWeight = 0;

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_iDistance != m_iDistance)
        {
            MessageBoxW(NULL, L"WRROR", L"Error", MB_OK);
        }

        if (iter->m_fTopWeightHeld < 0)
        {
            if (iter->m_poTop && iter->m_poTop->m_iDistance > m_iDistance)
            {
                iter->m_fTopWeightHeld = iter->m_poTop->GetWeight() /
                                         iter->m_poTop->GetNumConnections(iter);
            }
            else
            {
                iter->m_fTopWeightHeld = 0;
            }
        }

        fMyWeight += iter->m_fTopWeightHeld;

        if (iter->m_fBottomWeightHeld < 0)
        {
            if (iter->m_poBottom && iter->m_poBottom->m_iDistance > m_iDistance)
            {
                iter->m_fBottomWeightHeld =
                    iter->m_poBottom->GetWeight() /
                    iter->m_poBottom->GetNumConnections(iter);
            }
            else
            {
                iter->m_fBottomWeightHeld = 0;
            }
        }

        fMyWeight += iter->m_fBottomWeightHeld;

        fMyWeight += 1.0f;
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_fTopWeightHeld < 0)
        {
            if (iter->m_poTop && iter->m_poTop->m_iDistance > m_iDistance)
            {
                iter->m_fTopWeightHeld = iter->m_poTop->GetWeight() /
                                         iter->m_poTop->GetNumConnections(iter);
            }
            else
            {
                iter->m_fTopWeightHeld = 0;
            }
        }

        fMyWeight += iter->m_fTopWeightHeld;

        if (iter->m_fBottomWeightHeld < 0)
        {
            if (iter->m_poBottom && iter->m_poBottom->m_iDistance > m_iDistance)
            {
                iter->m_fBottomWeightHeld =
                    iter->m_poBottom->GetWeight() /
                    iter->m_poBottom->GetNumConnections(iter);
            }
            else
            {
                iter->m_fBottomWeightHeld = 0;
            }
        }

        fMyWeight += iter->m_fBottomWeightHeld;

        fMyWeight += 1.0f;
    }

    // Set the block weight
    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_fBlockWeight = fMyWeight;
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_fBlockWeight = fMyWeight;
    }

    return fMyWeight;
}

int Blok::GetNumConnections(Blok *poOther)
{
    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_iMark = 1;
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_iMark = 1;
    }

    int connections = 0;
    for (Blok *iter = poOther->m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poTop && iter->m_poTop->m_iMark == 1)
            connections++;

        if (iter->m_poBottom && iter->m_poBottom->m_iMark == 1)
            connections++;
    }

    for (Blok *iter = poOther; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poTop && iter->m_poTop->m_iMark == 1)
            connections++;

        if (iter->m_poBottom && iter->m_poBottom->m_iMark == 1)
            connections++;
    }

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_iMark = 0;
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_iMark = 0;
    }

    return connections;
}

void Blok::RecursiveClearHoldWeights()
{
    if (m_iMark != 1)
    {
        m_iMark = 1;
        m_fBottomWeightHeld = m_fTopWeightHeld = -1.0f;

        m_fBlockWeight = -1.0f;

        if (m_poLeft != NULL)
        {
            m_poLeft->RecursiveClearHoldWeights();
        }

        if (m_poRight != NULL)
        {
            m_poRight->RecursiveClearHoldWeights();
        }

        if (m_poTop != NULL)
        {
            m_poTop->RecursiveClearHoldWeights();
        }

        if (m_poBottom != NULL)
        {
            m_poBottom->RecursiveClearHoldWeights();
        }
    }
}

void Blok::BreakStressedConnections()
{
    float f = (float)rand() / (float)RAND_MAX;
    f *= 1000;
    f += 8;

    RecursiveBreakStressedConnections(f);
    SetMarks(0);

    CalculateWeights();
}

void Blok::RecursiveBreakStressedConnections(float fThreshold)
{
    if (m_iMark == 1)
    {
        return;
    }

    m_iMark = 1;

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        iter->m_iMark = 1;
        if (iter->m_fBottomWeightHeld > fThreshold)
        {
            if (iter->m_poBottom &&
                iter->GetNumConnections(iter->m_poBottom) == 1)
            {
                iter->m_poBottom->m_poTop = NULL;
                iter->m_poBottom = NULL;
            }
        }

        if (iter->m_fTopWeightHeld > fThreshold)
        {
            if (iter->m_poTop && iter->GetNumConnections(iter->m_poTop) == 1)
            {
                iter->m_poTop->m_poBottom = NULL;
                iter->m_poTop = NULL;
            }
        }
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        iter->m_iMark = 1;
        if (iter->m_fBottomWeightHeld > fThreshold)
        {
            if (iter->m_poBottom &&
                iter->GetNumConnections(iter->m_poBottom) == 1)
            {
                iter->m_poBottom->m_poTop = NULL;
                iter->m_poBottom = NULL;
            }
        }

        if (iter->m_fTopWeightHeld > fThreshold)
        {
            if (iter->m_poTop && iter->GetNumConnections(iter->m_poTop) == 1)
            {
                iter->m_poTop->m_poBottom = NULL;
                iter->m_poTop = NULL;
            }
        }
    }

    for (Blok *iter = m_poLeft; iter != NULL; iter = iter->m_poLeft)
    {
        if (iter->m_poBottom)
            iter->m_poBottom->RecursiveBreakStressedConnections(fThreshold);

        if (iter->m_poTop)
            iter->m_poTop->RecursiveBreakStressedConnections(fThreshold);
    }

    for (Blok *iter = this; iter != NULL; iter = iter->m_poRight)
    {
        if (iter->m_poBottom)
            iter->m_poBottom->RecursiveBreakStressedConnections(fThreshold);

        if (iter->m_poTop)
            iter->m_poTop->RecursiveBreakStressedConnections(fThreshold);
    }
}

void Blok::SetRenderState(int iNewState)
{
    RecursiveSetRenderState(iNewState);
    SetMarks(0);
}

void Blok::RecursiveSetRenderState(int iNewState)
{
    if (m_iMark != 1)
    {
        m_iMark = 1;
        m_iRenderState = iNewState;

        if (m_poLeft != NULL)
        {
            m_poLeft->RecursiveSetRenderState(iNewState);
        }

        if (m_poRight != NULL)
        {
            m_poRight->RecursiveSetRenderState(iNewState);
        }

        if (m_poTop != NULL)
        {
            m_poTop->RecursiveSetRenderState(iNewState);
        }

        if (m_poBottom != NULL)
        {
            m_poBottom->RecursiveSetRenderState(iNewState);
        }
    }
}

bool Blok::PhysicsInited()
{
    return m_physicsBodyId.index1 != 0;
}

bool Blok::IsBodyAnchor() const
{
    return m_physicsBodyId.index1 != 0 &&
           b2Body_GetUserData(m_physicsBodyId) == this;
}

void Blok::SetConstructionDamping(float damping)
{
    if (IsBodyAnchor())
    {
        b2Body_SetLinearDamping(m_physicsBodyId, damping);
        b2Body_SetAwake(m_physicsBodyId, true);
    }
}

LayoutPoint Blok::BodyAnchor() const
{
    Renderer::Pixel at(b2Body_GetPosition(m_physicsBodyId));
    return {at.m_iX, at.m_iY};
}

void Blok::ResizeConstruction(BrickSize size)
{
    if (PhysicsInited())
        PHYSICS.ResizeMouseAnchor(m_physicsBodyId, m_size, size);
    ResizeNeighbors(size, m_iX, m_iY);
    SetMarks(0);
    if (PhysicsInited())
    {
        b2Body_ApplyMassFromShapes(m_physicsBodyId);
        b2Body_SetAwake(m_physicsBodyId, true);
    }
}

// Walk the connection grid once. Keeping the same body preserves motion,
// drag capture, and the links between neighbours.
void Blok::ResizeNeighbors(BrickSize size, int x, int y)
{
    if (m_iMark != 0)
        return;
    m_iMark = 1;
    if (PhysicsInited())
    {
        m_shapePos.x =
            std::round(m_shapePos.x / (m_size.width * PIXELS_TO_PHYSICS)) *
            size.width * PIXELS_TO_PHYSICS;
        m_shapePos.y =
            std::round(m_shapePos.y / (m_size.height * PIXELS_TO_PHYSICS)) *
            size.height * PIXELS_TO_PHYSICS;
    }
    m_size = size;
    m_width = size.width;
    m_height = size.height;
    m_iX = m_iRenderX = x;
    m_iY = m_iRenderY = y;
    if (PhysicsInited())
    {
        b2Polygon shape = CollisionPolygon();
        b2Shape_SetPolygon(m_physicsShapeId, &shape);
    }
    if (m_poLeft)
        m_poLeft->ResizeNeighbors(size, x - size.width, y);
    if (m_poRight)
        m_poRight->ResizeNeighbors(size, x + size.width, y);
    if (m_poTop)
        m_poTop->ResizeNeighbors(size, x, y - size.height);
    if (m_poBottom)
        m_poBottom->ResizeNeighbors(size, x, y + size.height);
}

float Blok::CrownHeight() const
{
    return m_size.width * 0.425f + m_size.height * 0.25f;
}

MonitorRect Blok::CollisionBounds() const
{
    // A conservative pixel envelope of the polygon, including the shaded
    // side. A clear front face alone can still put two bodies inside each other.
    const int trim = (m_size.width - 2) / 2;
    const int top = HasTop() ? trim : static_cast<int>(std::ceil(CrownHeight()));
    return {m_iX - trim, m_iY - top, m_iX + m_size.width, m_iY + m_size.height};
}

b2Polygon Blok::CollisionPolygon() const
{
    // Match the front face and its slanted sides. An inset collider left
    // visible corners inside other bricks even after Box2D had separated them.
    const float w = static_cast<float>(m_size.width);
    const float h = static_cast<float>(m_size.height);
    const float trim = static_cast<float>((m_size.width - 2) / 2);
    b2Vec2 outline[8] = {{0, -h},          {w, -h},       {w, 0},
                         {w - trim, trim}, {-trim, trim}, {-trim, trim - h}};
    int count = 6;
    if (!HasTop())
    {
        // Two points cover the crown of the exposed blok.
        outline[count++] = {0.1f * w, CrownHeight()};
        outline[count++] = {0.4f * w, CrownHeight()};
    }
    for (int i = 0; i < count; ++i)
        outline[i] = m_shapePos + outline[i] * PIXELS_TO_PHYSICS;
    b2Hull hull = b2ComputeHull(outline, count);
    return b2MakePolygon(&hull, 0);
}

void Blok::InitPhysics(b2BodyId body)
{
    InitNeighborShapes(body, GetPhysicsPos() - b2Body_GetPosition(body));
}

void Blok::InitNeighborShapes(b2BodyId newBody, b2Vec2 offset)
{
    if (PhysicsInited())
        return;
    m_physicsBodyId = newBody;
    m_shapePos = offset;
    b2Polygon shape = CollisionPolygon();

    b2ShapeDef shapeDef = b2DefaultShapeDef();
    shapeDef.userData =
        this; // A contact identifies the two actual bricks in a construction.
    shapeDef.density = 1.0f;
    shapeDef.friction = 0.3f;

    m_physicsShapeId = b2CreatePolygonShape(m_physicsBodyId, &shapeDef, &shape);

    float width = m_size.width * PIXELS_TO_PHYSICS;
    float height = m_size.height * PIXELS_TO_PHYSICS;
    if (m_poLeft)
        m_poLeft->InitNeighborShapes(newBody, {offset.x - width, offset.y});
    if (m_poRight)
        m_poRight->InitNeighborShapes(newBody, {offset.x + width, offset.y});
    if (m_poTop)
        m_poTop->InitNeighborShapes(newBody, {offset.x, offset.y + height});
    if (m_poBottom)
        m_poBottom->InitNeighborShapes(newBody, {offset.x, offset.y - height});
}

void Blok::ClearPhysics(std::set<b2BodyId> *pBodies)
{
    if (m_physicsBodyId.index1 == 0)
    {
        return;
    }

    pBodies->insert(m_physicsBodyId);
    b2DestroyShape(m_physicsShapeId, false);

    m_physicsBodyId = b2BodyId();
    m_physicsShapeId = b2ShapeId();

    if (m_poLeft != NULL)
    {
        m_poLeft->ClearPhysics(pBodies);
    }

    if (m_poRight != NULL)
    {
        m_poRight->ClearPhysics(pBodies);
    }

    if (m_poTop != NULL)
    {
        m_poTop->ClearPhysics(pBodies);
    }

    if (m_poBottom != NULL)
    {
        m_poBottom->ClearPhysics(pBodies);
    }
}

void Blok::ShiftDesktopPosition(int dx, int dy, int heightChange,
                                std::set<b2BodyId> &shiftedBodies)
{
    m_iX += dx;
    m_iY += dy;
    m_iRenderX += dx;
    m_iRenderY += dy;
    // The physics origin is at the bottom. Every brick has its own pixel
    // position, but attached bricks move their shared Box2D body only once.
    if (PhysicsInited() && shiftedBodies.insert(m_physicsBodyId).second)
    {
        b2Vec2 position = b2Body_GetPosition(m_physicsBodyId);
        position.x += dx * PIXELS_TO_PHYSICS;
        position.y += (heightChange - dy) * PIXELS_TO_PHYSICS;
        b2Body_SetTransform(m_physicsBodyId, position,
                            b2Body_GetRotation(m_physicsBodyId));
    }
}

void Blok::SetPosFromPhysics()
{
    if (PhysicsEnabled() && !IsMateEnabled())
    {
        // The body and artwork share the top-left corner of the front face.
        Renderer::Pixel point(b2Body_GetPosition(m_physicsBodyId) + m_shapePos);
        m_iRenderX = m_iX = point.m_iX;
        m_iRenderY = m_iY = point.m_iY;
    }
}

b2Vec2 Blok::GetPhysicsPos()
{
    Renderer::Pixel p(m_iRenderX, m_iRenderY);
    b2Vec2 pos = p.ToPhysics();

    return pos;
}

bool Blok::IsMateEnabled()
{
    if (PhysicsInited())
    {
        Blok *b = (Blok *)b2Body_GetUserData(m_physicsBodyId);
        if (b && b == this)
        {
            return m_bMateEnabled;
        }
        else if (b)
        {
            return b->IsMateEnabled();
        }
    }
    return false;
}

void Blok::MarkMateDisabled()
{
    if (PhysicsInited())
    {
        Blok *b = (Blok *)b2Body_GetUserData(m_physicsBodyId);
        if (b && b == this)
        {
            m_bMateEnabled = false;
        }
        else if (b)
        {
            b->MarkMateDisabled();
        }
    }
}

void Blok::MarkMateEnabled()
{
    if (PhysicsInited())
    {
        Blok *b = (Blok *)b2Body_GetUserData(m_physicsBodyId);
        if (b && b == this)
        {
            m_bMateEnabled = true;
        }
        else if (b)
        {
            b->MarkMateEnabled();
        }
    }
}

bool Blok::PhysicsEnabled()
{
    if (PhysicsInited())
    {
        return b2Body_IsEnabled(m_physicsBodyId);
    }
    return false;
}

void Blok::SetStatic(bool bStatic)
{
    if (PhysicsInited())
    {
        b2Body_SetAwake(m_physicsBodyId, true);
        b2Body_SetType(m_physicsBodyId,
                       bStatic ? b2_staticBody : b2_dynamicBody);
    }
}
