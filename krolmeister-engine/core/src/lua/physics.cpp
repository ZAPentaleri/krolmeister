// Part of the Krolmeister Project (2019-2026).
// The physics worlds the later Lua games ask for (AR:Physics, games 22 to 25 and 01R: pachinko and the bento box), on
// Box2D 2.0.1 (third_party/box2d, DD-023). The scripts' names (bodies made in a world, shapes made on a body, circles
// and polygons, collision filters, a contact's result with its impulse) are that library's. Here the library is
// given to the engine's own Lua as plain functions on `krol` (phys_*), and prelude/33_physics.lua makes the scripts' objects
// of them; what the scripts are told of contacts is gathered during a step and handed back after it, so nothing a
// script does in answer happens inside the library's step.
#include "physics.h"

#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Box2D.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

namespace krol::lua {
namespace {

constexpr const char* kWorldMeta = "krol.physics.world";

struct World {
    struct Hit {
        int shape1 = 0, shape2 = 0;
        float x = 0, y = 0, impulse = 0;
        bool added = false;  // a touch begun (OnContact), or the impulse that resolved it (OnContactResolved)
    };
    struct Listener : b2ContactListener {
        World* owner = nullptr;
        static int id(b2Shape* s) { return int(reinterpret_cast<intptr_t>(s->GetUserData())); }
        void Add(const b2ContactPoint* p) override {
            owner->hits.push_back({id(p->shape1), id(p->shape2), p->position.x, p->position.y, 0.0f, true});
        }
        // (The impulse the scripts are told is the normal and the tangent impulses added: as the original does.)
        void Result(const b2ContactResult* p) override {
            owner->hits.push_back({id(p->shape1), id(p->shape2), p->position.x, p->position.y, p->normalImpulse + p->tangentImpulse, false});
        }
    };
    std::unique_ptr<b2World> world;
    std::map<int, b2Body*> bodies;
    std::map<int, b2Shape*> shapes;
    std::map<int, int> shapeBody;
    std::map<int, b2Joint*> joints;
    std::vector<Hit> hits;
    Listener listener;
    int next = 1;
};

World& world(lua_State* L) {
    World* w = *static_cast<World**>(luaL_checkudata(L, 1, kWorldMeta));
    if (!w || !w->world) luaL_error(L, "the physics world is gone");
    return *w;
}

b2Body* body(lua_State* L, World& w, int at) {
    const auto found = w.bodies.find(int(luaL_checkinteger(L, at)));
    return found == w.bodies.end() ? nullptr : found->second;
}

float num(lua_State* L, int at, float otherwise) { return float(luaL_optnumber(L, at, otherwise)); }

// (world) is freed with the Lua object that holds it.
int lGc(lua_State* L) {
    World** w = static_cast<World**>(luaL_checkudata(L, 1, kWorldMeta));
    delete *w;
    *w = nullptr;
    return 0;
}

// phys_world(left, top, right, bottom, gravityX, gravityY, sleep) -> world. The bounds are put in order whichever
// way round they come.
int lWorld(lua_State* L) {
    const float a = num(L, 1, -1000), b = num(L, 2, -1000), c = num(L, 3, 1000), d = num(L, 4, 1000);
    b2AABB box;
    box.lowerBound.Set(std::fmin(a, c), std::fmin(b, d));
    box.upperBound.Set(std::fmax(a, c), std::fmax(b, d));
    auto* w = new World;
    w->world = std::make_unique<b2World>(box, b2Vec2(num(L, 5, 0), num(L, 6, 0)), lua_toboolean(L, 7) != 0);
    w->listener.owner = w;
    w->world->SetContactListener(&w->listener);
    *static_cast<World**>(lua_newuserdata(L, sizeof(World*))) = w;
    if (luaL_newmetatable(L, kWorldMeta)) {
        lua_pushcfunction(L, lGc);
        lua_setfield(L, -2, "__gc");
    }
    lua_setmetatable(L, -2);
    return 1;
}

// phys_gravity(world, x, y)
int lGravity(lua_State* L) {
    world(L).world->SetGravity(b2Vec2(num(L, 2, 0), num(L, 3, 0)));
    return 0;
}

// phys_body(world, x, y, angle, linearDamping, angularDamping, sleep, fixedAngle, bullet) -> body
int lBody(lua_State* L) {
    World& w = world(L);
    b2BodyDef def;
    def.position.Set(num(L, 2, 0), num(L, 3, 0));
    def.angle = num(L, 4, 0);
    def.linearDamping = num(L, 5, 0);
    def.angularDamping = num(L, 6, 0);
    def.allowSleep = lua_toboolean(L, 7) != 0;
    def.fixedRotation = lua_toboolean(L, 8) != 0;
    def.isBullet = lua_toboolean(L, 9) != 0;
    b2Body* b = w.world->CreateBody(&def);
    if (!b) return 0;
    const int id = w.next++;
    w.bodies[id] = b;
    lua_pushinteger(L, id);
    return 1;
}

// phys_body_free(world, body)
int lBodyFree(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    const int id = int(lua_tointeger(L, 2));
    for (auto it = w.shapeBody.begin(); it != w.shapeBody.end();) {
        if (it->second == id) {
            w.shapes.erase(it->first);
            it = w.shapeBody.erase(it);
        } else {
            ++it;
        }
    }
    // (The library takes the body's joints with it.)
    for (auto it = w.joints.begin(); it != w.joints.end();) {
        if (it->second->GetBody1() == b || it->second->GetBody2() == b) it = w.joints.erase(it);
        else ++it;
    }
    w.world->DestroyBody(b);
    w.bodies.erase(id);
    return 0;
}

// phys_mouse_joint(world, body1, body2, targetX, targetY, frequency, damping, maxForce, timeStep, collide) -> joint:
// a mouse joint (as game 21 makes one): the library's definition with its own defaults, a body of 0 (or one
// not known) standing for the world's ground body; the target, frequency, damping, greatest force and time step given.
int lMouseJoint(lua_State* L) {
    World& w = world(L);
    b2Body* b1 = body(L, w, 2);
    b2Body* b2 = body(L, w, 3);
    b2MouseJointDef def;
    def.body1 = b1 ? b1 : w.world->GetGroundBody();
    def.body2 = b2 ? b2 : w.world->GetGroundBody();
    def.target.Set(num(L, 4, 0), num(L, 5, 0));
    def.frequencyHz = num(L, 6, def.frequencyHz);
    def.dampingRatio = num(L, 7, def.dampingRatio);
    def.maxForce = num(L, 8, def.maxForce);
    def.timeStep = num(L, 9, def.timeStep);
    def.collideConnected = lua_toboolean(L, 10) != 0;
    b2Joint* j = w.world->CreateJoint(&def);
    if (!j) return 0;
    const int id = w.next++;
    w.joints[id] = j;
    lua_pushinteger(L, id);
    return 1;
}

// phys_joint_target(world, joint, x, y): a mouse joint's target moved (the body is woken by the library).
int lJointTarget(lua_State* L) {
    World& w = world(L);
    const auto j = w.joints.find(int(luaL_checkinteger(L, 2)));
    if (j == w.joints.end() || j->second->GetType() != e_mouseJoint) return 0;
    static_cast<b2MouseJoint*>(j->second)->SetTarget(b2Vec2(num(L, 3, 0), num(L, 4, 0)));
    return 0;
}

// phys_joint_free(world, joint): a joint destroyed in the library and forgotten (as in game 21).
int lJointFree(lua_State* L) {
    World& w = world(L);
    const auto j = w.joints.find(int(luaL_checkinteger(L, 2)));
    if (j == w.joints.end()) return 0;
    w.world->DestroyJoint(j->second);
    w.joints.erase(j);
    return 0;
}

// The parts every shape shares: (density, friction, restitution, sensor, category, mask, group) from an index on.
void shapeCommon(lua_State* L, int at, b2ShapeDef& def) {
    def.density = num(L, at, 0);
    def.friction = num(L, at + 1, 0.2f);
    def.restitution = num(L, at + 2, 0);
    def.isSensor = lua_toboolean(L, at + 3) != 0;
    def.filter.categoryBits = uint16(luaL_optinteger(L, at + 4, 0x0001));
    def.filter.maskBits = uint16(luaL_optinteger(L, at + 5, 0xFFFF));
    def.filter.groupIndex = int16(luaL_optinteger(L, at + 6, 0));
}

int addShape(lua_State* L, World& w, b2Body* b, b2ShapeDef& def) {
    const int id = w.next++;
    def.userData = reinterpret_cast<void*>(intptr_t(id));
    b2Shape* s = b->CreateShape(&def);
    if (!s) return 0;
    w.shapes[id] = s;
    w.shapeBody[id] = int(lua_tointeger(L, 2));
    lua_pushinteger(L, id);
    return 1;
}

// phys_circle(world, body, x, y, radius, density, friction, restitution, sensor, category, mask, group) -> shape.
// The middle is given in the body's own figures.
int lCircle(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    b2CircleDef def;
    def.localPosition.Set(num(L, 3, 0), num(L, 4, 0));
    def.radius = num(L, 5, 1);
    if (!(def.radius > 0)) return 0;
    shapeCommon(L, 6, def);
    return addShape(L, w, b, def);
}

// phys_polygon(world, body, {x1, y1, x2, y2, ...}, density, ...) -> shape, or nothing for a shape the library
// cannot take (fewer than three corners, more than eight, or no area). The corners are given in the body's own
// figures; they are put the library's way round (anticlockwise) whichever way they come.
int lPolygon(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    luaL_checktype(L, 3, LUA_TTABLE);
    const int n = int(lua_objlen(L, 3)) / 2;
    if (n < 3 || n > b2_maxPolygonVertices) return 0;
    b2PolygonDef def;
    def.vertexCount = n;
    for (int i = 0; i < n; ++i) {
        lua_rawgeti(L, 3, 2 * i + 1);
        lua_rawgeti(L, 3, 2 * i + 2);
        def.vertices[i].Set(float(lua_tonumber(L, -2)), float(lua_tonumber(L, -1)));
        lua_pop(L, 2);
    }
    float area = 0;
    for (int i = 0; i < n; ++i) area += b2Cross(def.vertices[i], def.vertices[(i + 1) % n]);
    if (std::fabs(area) <= 1e-6f) return 0;
    if (area < 0)
        for (int i = 0; i < n / 2; ++i) std::swap(def.vertices[i], def.vertices[n - 1 - i]);
    shapeCommon(L, 4, def);
    return addShape(L, w, b, def);
}

// phys_box(world, body, width, height, centerX, centerY, angle, hasCenter, density, ...) -> shape: a box, as the
// original makes one from a shape's `box`: the library's box of half the width and half the height, about the
// given middle (in the body's own figures) and turned by the angle; with no middle given, about the body's middle
// and not turned.
int lBox(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    const float hx = num(L, 3, 0) * 0.5f, hy = num(L, 4, 0) * 0.5f;
    if (!(hx > 0) || !(hy > 0)) return 0;
    b2PolygonDef def;
    if (lua_toboolean(L, 8)) def.SetAsBox(hx, hy, b2Vec2(num(L, 5, 0), num(L, 6, 0)), num(L, 7, 0));
    else def.SetAsBox(hx, hy);
    shapeCommon(L, 9, def);
    return addShape(L, w, b, def);
}

// phys_shape_pos(world, shape) -> x, y: where a shape is, as the original gives a shape's `position`: its body's
// place with the shape's own middle (a circle's center, a polygon's centroid) added as it stands, not turned with
// the body.
int lShapePos(lua_State* L) {
    World& w = world(L);
    const auto s = w.shapes.find(int(luaL_checkinteger(L, 2)));
    if (s == w.shapes.end()) return 0;
    b2Vec2 p = s->second->GetBody()->GetPosition();
    if (s->second->GetType() == e_circleShape) p += static_cast<b2CircleShape*>(s->second)->GetLocalPosition();
    else if (s->second->GetType() == e_polygonShape) p += static_cast<b2PolygonShape*>(s->second)->GetCentroid();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

// phys_shape_free(world, shape)
int lShapeFree(lua_State* L) {
    World& w = world(L);
    const int id = int(luaL_checkinteger(L, 2));
    const auto s = w.shapes.find(id);
    if (s == w.shapes.end()) return 0;
    const auto b = w.bodies.find(w.shapeBody[id]);
    if (b != w.bodies.end()) b->second->DestroyShape(s->second);
    w.shapes.erase(s);
    w.shapeBody.erase(id);
    return 0;
}

// phys_mass(world, body): the body's mass from its shapes' (a body with none stays fixed in place).
int lMass(lua_State* L) {
    World& w = world(L);
    if (b2Body* b = body(L, w, 2)) b->SetMassFromShapes();
    return 0;
}

// phys_get(world, body) -> x, y, angle, velocityX, velocityY, angularVelocity
int lGet(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    const b2Vec2 p = b->GetPosition(), v = b->GetLinearVelocity();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    lua_pushnumber(L, b->GetAngle());
    lua_pushnumber(L, v.x);
    lua_pushnumber(L, v.y);
    lua_pushnumber(L, b->GetAngularVelocity());
    return 6;
}

// phys_set(world, body, what, x, y): what is "position", "angle", "velocity" or "angularVelocity".
int lSet(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    const std::string what = luaL_checkstring(L, 3);
    if (what == "position") b->SetXForm(b2Vec2(num(L, 4, 0), num(L, 5, 0)), b->GetAngle());
    else if (what == "angle") b->SetXForm(b->GetPosition(), num(L, 4, 0));
    else if (what == "velocity") b->SetLinearVelocity(b2Vec2(num(L, 4, 0), num(L, 5, 0)));
    else if (what == "angularVelocity") b->SetAngularVelocity(num(L, 4, 0));
    b->WakeUp();
    return 0;
}

// phys_push(world, body, impulse, x, y [, atX, atY]): a force (or with impulse true, an impulse) at a point of the
// world, the body's middle if none is given.
int lPush(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    const b2Vec2 f(num(L, 4, 0), num(L, 5, 0));
    const b2Vec2 at = lua_isnoneornil(L, 6) ? b->GetWorldCenter() : b2Vec2(num(L, 6, 0), num(L, 7, 0));
    if (lua_toboolean(L, 3)) b->ApplyImpulse(f, at);
    else b->ApplyForce(f, at);
    return 0;
}

// phys_step(world, seconds, iterations) -> {shape1, shape2, x, y, impulse, added, ...} in sixes: the touches of
// the step, in the order the library told of them.
int lStep(lua_State* L) {
    World& w = world(L);
    w.hits.clear();
    w.world->Step(num(L, 2, 1.0f / 60), int32(luaL_optinteger(L, 3, 10)));
    lua_createtable(L, int(w.hits.size() * 6), 0);
    int i = 0;
    for (const World::Hit& h : w.hits) {
        lua_pushinteger(L, h.shape1), lua_rawseti(L, -2, ++i);
        lua_pushinteger(L, h.shape2), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, h.x), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, h.y), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, h.impulse), lua_rawseti(L, -2, ++i);
        lua_pushboolean(L, h.added), lua_rawseti(L, -2, ++i);
    }
    w.hits.clear();
    return 1;
}

}  // namespace

void openPhysics(lua_State* L) {
    const luaL_Reg functions[] = {{"phys_world", lWorld}, {"phys_gravity", lGravity}, {"phys_body", lBody}, {"phys_body_free", lBodyFree},
                                  {"phys_circle", lCircle}, {"phys_polygon", lPolygon}, {"phys_box", lBox},
                                  {"phys_shape_pos", lShapePos}, {"phys_shape_free", lShapeFree},
                                  {"phys_mass", lMass}, {"phys_get", lGet}, {"phys_set", lSet}, {"phys_push", lPush},
                                  {"phys_step", lStep}, {"phys_mouse_joint", lMouseJoint}, {"phys_joint_target", lJointTarget},
                                  {"phys_joint_free", lJointFree}, {nullptr, nullptr}};
    for (const luaL_Reg* f = functions; f->name; ++f) {
        lua_pushcfunction(L, f->func);
        lua_setfield(L, -2, f->name);
    }
}

}  // namespace krol::lua
