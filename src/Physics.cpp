#include "Physics.h"
#include <algorithm>
#include <cmath>

namespace
{
// Box2D applies damping per second. In zero gravity, a drifting brick
// loses about half its speed each second and eventually goes to sleep.
constexpr float driftDamping = 0.65f;
} // namespace

Physics PHYSICS;
b2BodyId Physics::m_callbackBody;

void Physics::DrawTransformedPolygon(const b2Vec2 *vertices, int vertexCount,
                                     b2HexColor color, void *context,
                                     b2Transform t)
{
    for (int i = 0; i < vertexCount; i++)
    {
        Renderer::Pixel start(b2TransformPoint(t, vertices[i]));
        Renderer::Pixel end(
            b2TransformPoint(t, vertices[(i + 1) % vertexCount]));

        RENDER.Line(start, end, color, -10000, 1);
    }
    // OutputDebugString("DrawPolygon\n");
}

void Physics::DrawPolygon(const b2Vec2 *vertices, int vertexCount,
                          b2HexColor color, void *context)
{
    for (int i = 0; i < vertexCount; i++)
    {
        Renderer::Pixel start(vertices[i]);
        Renderer::Pixel end(vertices[(i + 1) % vertexCount]);

        RENDER.Line(start, end, color, 0, 1);
    }
    // OutputDebugString("DrawPolygon\n");
}

void Physics::DrawSolidPolygon(b2Transform transform, const b2Vec2 *vertices,
                               int vertexCount, float radius, b2HexColor color,
                               void *context)
{
    DrawTransformedPolygon(vertices, vertexCount, color, context, transform);

    // OutputDebugString("DrawPolygon2\n");
}

void Physics::DrawCircle(b2Vec2 center, float radius, b2HexColor color,
                         void *context)
{
    Renderer::Pixel pix(center);
    int r = (int)(radius * PHYSICS_TO_PIXELS);

    RENDER.Circle(pix.m_iX, pix.m_iY, r, color, 0, 1);
}

void Physics::DrawSolidCircle(b2Transform transform, float radius,
                              b2HexColor color, void *context)
{
    Renderer::Pixel pix(transform.p);
    int r = (int)(radius * PHYSICS_TO_PIXELS);

    RENDER.Circle(pix.m_iX, pix.m_iY, r, color, 0, 1);
}

void Physics::DrawSegment(b2Vec2 p1, b2Vec2 p2, b2HexColor color, void *context)
{

    Renderer::Pixel start(p1);
    Renderer::Pixel end(p2);
    RENDER.Line(start, end, color, 0, 1);
}

void Physics::DrawPoint(const b2Vec2 &p, float size, const b2HexColor &color)
{
    MessageBoxW(NULL, L"DrawPoint is called", L"Info", MB_OK);

    Renderer::Pixel pix(p);
    int s = (int)(size); // *PHYSICS_TO_PIXELS);

    RENDER.Rectangle(pix.m_iX - s, pix.m_iY - s, pix.m_iX + s, pix.m_iY + s,
                     color, 0, 1);
}

void Physics::Init()
{
    b2Vec2 gravity = {0.0f, 0.0f};
    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = gravity;
    worldDef.contactHertz = 55.0f;
    worldDef.contactDampingRatio = 1.0f;
    // At about 16 pixels/second a gentle contact can settle on the taskbar.
    worldDef.restitutionThreshold = 0.25f;

    m_worldId = b2CreateWorld(&worldDef);
    b2World_EnableSleeping(m_worldId, true);
    b2World_EnableWarmStarting(m_worldId, true);
    b2World_EnableContinuous(m_worldId, true);

    m_debugDraw = b2DefaultDebugDraw();
    m_debugDraw.DrawCircle = DrawCircle;
    m_debugDraw.DrawSolidCircle = DrawSolidCircle;
    m_debugDraw.DrawPolygon = DrawPolygon;
    m_debugDraw.DrawSolidPolygon = DrawSolidPolygon;
    m_debugDraw.DrawSegment = DrawSegment;

    RebuildWalls(RENDER.GetLayout());
}

void Physics::RebuildWalls(const MonitorLayout &layout)
{
    if (m_wallBody.index1 != 0)
    {
        b2DestroyBody(m_wallBody);
        m_wallBody = {};
    }
    if (m_worldId.index1 == 0 || layout.Empty())
    {
        return;
    }

    b2BodyDef bodyDef = b2DefaultBodyDef();
    m_wallBody = b2CreateBody(m_worldId, &bodyDef);
    b2ShapeDef shapeDef = b2DefaultShapeDef();
    shapeDef.friction = 0.3f;
    shapeDef.restitution = 0.4f; // Return 40% of the speed towards the wall.

    // Desktop Y grows down, while Box2D Y grows up.
    auto physicsPoint = [&layout](int x, int y) -> b2Vec2 {
        return {x * PIXELS_TO_PHYSICS,
                (layout.VirtualHeight() - y) * PIXELS_TO_PHYSICS};
    };

    // A segment ends exactly at the corner. A thick box would stick into
    // the neighbouring screen and give bricks a shelf to land on.
    for (const WallSegment &wall : layout.ExteriorWalls())
    {
        b2Segment segment;
        if (wall.horizontal)
        {
            segment = {physicsPoint(wall.from, wall.fixed),
                       physicsPoint(wall.to, wall.fixed)};
        }
        else
        {
            segment = {physicsPoint(wall.fixed, wall.from),
                       physicsPoint(wall.fixed, wall.to)};
        }
        b2CreateSegmentShape(m_wallBody, &shapeDef, &segment);
    }
}

void Physics::Update()
{
    // Cap long frames so pausing in a menu cannot fling bricks on resume.
    float cappedT = g_fDeltaT;
    if (cappedT > 1.0f / 30.0f)
    {
        cappedT = 1.0f / 30.0f;
    }
    if (cappedT <= 0)
        return;

    // Keep the solver near 480 small steps per second as frame times vary.
    // At 30/60/120 Hz that means 16/8/4 substeps. Keep a single world step
    // per input sample so a drag can still reach the cursor on this frame.
    const int substeps = std::clamp(int(std::lround(cappedT * 480)), 4, 16);
    const float speed = m_heldBody.index1 ? MoveHeldBody(cappedT) : 0;
    float limit = b2World_GetMaximumLinearSpeed(m_worldId);
    // One pointer event can cross a 4K screen. Allow that displacement
    // through the continuous solver for this step, then restore the limit.
    if (speed > limit)
        b2World_SetMaximumLinearSpeed(m_worldId, speed);
    b2World_Step(m_worldId, cappedT, substeps);
    if (speed > limit)
        b2World_SetMaximumLinearSpeed(m_worldId, limit);
}

void Physics::Draw()
{
    if (m_worldId.index1 != 0 && m_bDebugRenderOn)
    {
        m_debugDraw.drawShapes = true;
        m_debugDraw.drawMass = true;

        b2World_Draw(m_worldId, &m_debugDraw);
    }
}

b2BodyId Physics::GenerateBody()
{
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.fixedRotation = true;
    bd.linearDamping = IsGravityOn() ? 0.0f : driftDamping;
    // bd.position.Set(blok->GetX() * PIXELS_TO_PHYSICS, (RENDER.GetHeight() -
    // blok->GetY()) * PIXELS_TO_PHYSICS);

    b2BodyId body = b2CreateBody(m_worldId, &bd);

    return body;
}

void Physics::DestroyBody(b2BodyId body)
{
    if (B2_ID_EQUALS(body, m_heldBody))
        OnMouseUp();
    b2DestroyBody(body);
}

bool Physics::MouseTestCallback(b2ShapeId shape, void *context)
{
    m_callbackBody = b2Shape_GetBody(shape);
    return true;
}

Blok *Physics::OnMouseDown(b2Vec2 p)
{
    if (m_heldBody.index1 != 0)
    {
        return NULL;
    }

    b2Transform xf = b2Transform_identity;
    b2QueryFilter qf = b2DefaultQueryFilter();
    qf.categoryBits = 0x0001;
    qf.maskBits = 0xFFFF;

    m_callbackBody.index1 = 0;
    // Query the world for shapes that touch this point.
    b2World_OverlapPoint(m_worldId, p, xf, qf, MouseTestCallback, NULL);

    if (m_callbackBody.index1 != 0 && b2Body_GetUserData(m_callbackBody))
    {

        Blok *blok = static_cast<Blok *>(b2Body_GetUserData(m_callbackBody));
        Hold(blok, p);
        return blok;
    }

    return NULL;
}

// A train pickup already knows the new body's identity. A second point
// query could accidentally pick up a desktop blok behind the moving car.
void Physics::Hold(Blok *anchor, b2Vec2 grip)
{
    anchor->SetStatic(false);
    m_heldBody = anchor->Body();
    m_localGrip = b2Body_GetLocalPoint(m_heldBody, grip);
    m_mouseTarget = grip;
    b2Body_SetBullet(m_heldBody, true);
    b2Body_SetGravityScale(m_heldBody, 0);
    b2Body_SetLinearDamping(m_heldBody, 0);
    b2Body_SetAwake(m_heldBody, true);
}

float Physics::MoveHeldBody(float seconds)
{
    // Aim to cover exactly the remaining distance in this step. Replacing
    // the previous velocity removes sideways momentum as soon as the mouse
    // turns. Box2D still sweeps the dynamic body and solves its collisions.
    b2Vec2 grip = b2Body_GetWorldPoint(m_heldBody, m_localGrip);
    b2Vec2 velocity = (1.0f / seconds) * (m_mouseTarget - grip);

    // A cursor can be far behind a wall or a pinned pile. Let the player
    // push loose bricks, but limit the speed into an existing contact so a
    // stationary cursor cannot keep pumping energy into an obstruction.
    const int capacity = b2Body_GetContactCapacity(m_heldBody);
    m_dragContacts.resize(capacity);
    int count =
        capacity
            ? b2Body_GetContactData(m_heldBody, m_dragContacts.data(), capacity)
            : 0;
    for (int i = 0; i < count; ++i)
    {
        const auto &contact = m_dragContacts[i];
        b2BodyId other = b2Shape_GetBody(contact.shapeIdB);
        b2Vec2 normal = contact.manifold.normal;
        if (B2_ID_EQUALS(other, m_heldBody))
        {
            other = b2Shape_GetBody(contact.shapeIdA);
            normal = -1.0f * normal;
        }
        float pushSpeed = b2Body_GetType(other) == b2_dynamicBody ? 2.0f : 0.0f;
        float approach =
            b2Dot(velocity - b2Body_GetLinearVelocity(other), normal);
        if (approach > pushSpeed)
            velocity = velocity - (approach - pushSpeed) * normal;
    }
    b2Body_SetLinearVelocity(m_heldBody, velocity);
    return b2Length(velocity);
}

void Physics::ResizeMouseAnchor(b2BodyId body, BrickSize oldSize,
                                BrickSize newSize)
{
    if (!B2_ID_EQUALS(body, m_heldBody))
        return;
    // Keep holding the same point on the same brick when the row resizes.
    m_localGrip.x *= float(newSize.width) / oldSize.width;
    m_localGrip.y *= float(newSize.height) / oldSize.height;
}

void Physics::OnMouseMove(b2Vec2 p)
{
    m_mouseTarget = p;
}

void Physics::OnMouseUp()
{
    if (m_heldBody.index1 != 0)
    {
        b2Body_SetBullet(m_heldBody, false);
        b2Body_SetGravityScale(m_heldBody, 1);
        b2Body_SetLinearDamping(m_heldBody,
                                IsGravityOn() ? 0.0f : driftDamping);
        m_heldBody = {};
    }
}

void Physics::ChangeGravity(float y_G)
{
    m_gravity = {0.00f, y_G};
    b2World_SetGravity(m_worldId, m_gravity);
    for (Blok *brick : GAMESTATE.m_vpoBloks)
        if (!B2_ID_EQUALS(brick->Body(), m_heldBody))
            brick->SetConstructionDamping(IsGravityOn() ? 0.0f : driftDamping);
}

void Physics::ToggleGravity()
{
    ChangeGravity(IsGravityOn() ? 0.0f : -10.0f);
}

bool Physics::IsGravityOn()
{
    return m_gravity.y != 0.0f;
}

void Physics::SetDebugRender(bool bDebugRenderOn)
{
    m_bDebugRenderOn = bDebugRenderOn;
}

void Physics::ToggleDebugRender()
{
    m_bDebugRenderOn = !m_bDebugRenderOn;
}

bool Physics::IsDebugRenderOn()
{
    return m_bDebugRenderOn;
}
