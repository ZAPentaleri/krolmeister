// Part of the Krolmeister Project (2019-2026).
// NEO's physics worlds for puzzle parts, on Box2D 2.0.1 (third_party/box2d, DD-023): bodies, their shapes (circles,
// boxes and polygons), joints (revolute, prismatic, distance and mouse) and contacts. The runtime's kit
// (runtime/41_kit_physics.lua) gives them to puzzle parts. Figures are the library's own (meters, radians, seconds);
// the runtime turns them into the scene's points and degrees. Every body, shape and joint is named by a whole number
// of its world. What touched what during a step is gathered and handed back after it, by pairs of bodies: a touch
// begun, its strongest impulse in that step, and a touch ended, so that nothing done in answer happens inside the
// library's step.
#include "physics.h"

#include <algorithm>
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

namespace krol::neo {
namespace {

constexpr const char* kWorldMeta = "krol.neo.physics.world";

struct World {
    // A pair of bodies whose touch began or ended in the step, and its strongest impulse.
    struct Touch {
        int a = 0, b = 0;
        float x = 0, y = 0, impulse = 0;
        int change = 0;  // 1 begun, -1 ended, 0 touching on (an impulse only)
    };
    struct Listener : b2ContactListener {
        World* owner = nullptr;
        static int id(b2Shape* s) { return int(reinterpret_cast<intptr_t>(s->GetBody()->GetUserData())); }
        static std::pair<int, int> pair(b2Shape* s1, b2Shape* s2) {
            const int a = id(s1), b = id(s2);
            return {std::min(a, b), std::max(a, b)};
        }
        Touch& touch(const std::pair<int, int>& key, const b2Vec2& at) {
            auto found = owner->stepTouches.find(key);
            if (found == owner->stepTouches.end()) {
                found = owner->stepTouches.emplace(key, Touch{key.first, key.second, at.x, at.y, 0, 0}).first;
                owner->order.push_back(key);
            }
            return found->second;
        }
        void Add(const b2ContactPoint* p) override {
            const auto key = pair(p->shape1, p->shape2);
            if (owner->points[key]++ == 0) {
                Touch& t = touch(key, p->position);
                t.change = t.change == -1 ? 0 : 1;
                t.x = p->position.x, t.y = p->position.y;
            }
        }
        void Remove(const b2ContactPoint* p) override {
            const auto key = pair(p->shape1, p->shape2);
            auto n = owner->points.find(key);
            if (n == owner->points.end()) return;
            if (--n->second <= 0) {
                owner->points.erase(n);
                Touch& t = touch(key, p->position);
                t.change = t.change == 1 ? 0 : -1;
            }
        }
        void Result(const b2ContactResult* p) override {
            const auto key = pair(p->shape1, p->shape2);
            auto found = owner->stepTouches.find(key);
            if (found == owner->stepTouches.end()) return;
            found->second.impulse = std::max(found->second.impulse, p->normalImpulse);
        }
    };
    std::unique_ptr<b2World> world;
    std::map<int, b2Body*> bodies;
    std::map<int, b2Shape*> shapes;
    std::map<int, int> shapeBody;
    std::map<int, b2Joint*> joints;
    std::map<std::pair<int, int>, int> points;  // contact points now, by pair of bodies
    std::map<std::pair<int, int>, Touch> stepTouches;
    std::vector<std::pair<int, int>> order;
    Listener listener;
    int next = 1;
};

World& world(lua_State* L) {
    World* w = *static_cast<World**>(luaL_checkudata(L, 1, kWorldMeta));
    if (!w || !w->world) luaL_error(L, "the physics world is gone");
    return *w;
}

b2Body* body(lua_State* L, World& w, int at) {
    if (lua_isnoneornil(L, at)) return nullptr;
    const auto found = w.bodies.find(int(luaL_checkinteger(L, at)));
    return found == w.bodies.end() ? nullptr : found->second;
}

float num(lua_State* L, int at, float otherwise) { return float(luaL_optnumber(L, at, otherwise)); }

// A number field of the table at an index, or the value given.
float field(lua_State* L, int at, const char* name, float otherwise) {
    lua_getfield(L, at, name);
    const float v = lua_isnumber(L, -1) ? float(lua_tonumber(L, -1)) : otherwise;
    lua_pop(L, 1);
    return v;
}
bool flag(lua_State* L, int at, const char* name) {
    lua_getfield(L, at, name);
    const bool v = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return v;
}
b2Vec2 point(lua_State* L, int at, const char* x, const char* y, const b2Vec2& otherwise) {
    return b2Vec2(field(L, at, x, otherwise.x), field(L, at, y, otherwise.y));
}

int lGc(lua_State* L) {
    World** w = static_cast<World**>(luaL_checkudata(L, 1, kWorldMeta));
    delete *w;
    *w = nullptr;
    return 0;
}

// phys_world(gravityX, gravityY, sleep, half) -> world: a world from -half to half meters each way (1000 if not
// given); a body that leaves it stops moving.
int lWorld(lua_State* L) {
    const float half = std::fabs(num(L, 4, 1000));
    b2AABB box;
    box.lowerBound.Set(-half, -half);
    box.upperBound.Set(half, half);
    auto* w = new World;
    w->world = std::make_unique<b2World>(box, b2Vec2(num(L, 1, 0), num(L, 2, 0)), lua_toboolean(L, 3) != 0);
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

// phys_body(world, {x, y, angle, linear_damping, angular_damping, sleep, fixed_rotation, bullet}) -> body
int lBody(lua_State* L) {
    World& w = world(L);
    luaL_checktype(L, 2, LUA_TTABLE);
    b2BodyDef def;
    def.position = point(L, 2, "x", "y", b2Vec2(0, 0));
    def.angle = field(L, 2, "angle", 0);
    def.linearDamping = field(L, 2, "linear_damping", 0);
    def.angularDamping = field(L, 2, "angular_damping", 0);
    lua_getfield(L, 2, "sleep");
    def.allowSleep = lua_isnil(L, -1) || lua_toboolean(L, -1);
    lua_pop(L, 1);
    def.fixedRotation = flag(L, 2, "fixed_rotation");
    def.isBullet = flag(L, 2, "bullet");
    const int id = w.next++;
    def.userData = reinterpret_cast<void*>(intptr_t(id));
    b2Body* b = w.world->CreateBody(&def);
    if (!b) return 0;
    w.bodies[id] = b;
    lua_pushinteger(L, id);
    return 1;
}

// phys_body_free(world, body): the body with its shapes and joints.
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
    for (auto it = w.joints.begin(); it != w.joints.end();) {
        if (it->second->GetBody1() == b || it->second->GetBody2() == b) it = w.joints.erase(it);
        else ++it;
    }
    w.world->DestroyBody(b);
    w.bodies.erase(id);
    return 0;
}

// What every shape has, from the table at an index: density, friction, restitution, sensor, category, mask, group.
void shapeCommon(lua_State* L, int at, b2ShapeDef& def) {
    def.density = field(L, at, "density", 0);
    def.friction = field(L, at, "friction", 0.2f);
    def.restitution = field(L, at, "restitution", 0);
    def.isSensor = flag(L, at, "sensor");
    def.filter.categoryBits = uint16(field(L, at, "category", 1));
    def.filter.maskBits = uint16(field(L, at, "mask", 0xFFFF));
    def.filter.groupIndex = int16(field(L, at, "group", 0));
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

// phys_circle(world, body, {x, y, r, density, ...}) -> shape; its middle in the body's own figures.
int lCircle(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    if (!b) return 0;
    b2CircleDef def;
    def.localPosition = point(L, 3, "x", "y", b2Vec2(0, 0));
    def.radius = field(L, 3, "r", 0);
    if (!(def.radius > 0)) return 0;
    shapeCommon(L, 3, def);
    return addShape(L, w, b, def);
}

// phys_box(world, body, {w, h, x, y, angle, density, ...}) -> shape: a box of that width and height about a middle
// in the body's own figures, turned by the angle.
int lBox(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    if (!b) return 0;
    const float hx = field(L, 3, "w", 0) * 0.5f, hy = field(L, 3, "h", 0) * 0.5f;
    if (!(hx > 0) || !(hy > 0)) return 0;
    b2PolygonDef def;
    def.SetAsBox(hx, hy, point(L, 3, "x", "y", b2Vec2(0, 0)), field(L, 3, "angle", 0));
    shapeCommon(L, 3, def);
    return addShape(L, w, b, def);
}

// phys_polygon(world, body, {points = {x1, y1, ...}, density, ...}) -> shape, or nothing for one the library cannot
// take (fewer than three corners, more than eight, or no area). The corners are in the body's own figures, put
// anticlockwise whichever way they come; the shape must be convex.
int lPolygon(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    if (!b) return 0;
    lua_getfield(L, 3, "points");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return 0;
    }
    const int n = int(lua_objlen(L, -1)) / 2;
    if (n < 3 || n > b2_maxPolygonVertices) {
        lua_pop(L, 1);
        return 0;
    }
    b2PolygonDef def;
    def.vertexCount = n;
    for (int i = 0; i < n; ++i) {
        lua_rawgeti(L, -1, 2 * i + 1);
        lua_rawgeti(L, -2, 2 * i + 2);
        def.vertices[i].Set(float(lua_tonumber(L, -2)), float(lua_tonumber(L, -1)));
        lua_pop(L, 2);
    }
    lua_pop(L, 1);
    float area = 0;
    for (int i = 0; i < n; ++i) area += b2Cross(def.vertices[i], def.vertices[(i + 1) % n]);
    if (std::fabs(area) <= 1e-6f) return 0;
    if (area < 0)
        for (int i = 0; i < n / 2; ++i) std::swap(def.vertices[i], def.vertices[n - 1 - i]);
    shapeCommon(L, 3, def);
    return addShape(L, w, b, def);
}

// phys_mass(world, body): the body's mass from its shapes' (a body whose shapes weigh nothing stays fixed).
int lMass(lua_State* L) {
    World& w = world(L);
    if (b2Body* b = body(L, w, 2)) b->SetMassFromShapes();
    return 0;
}

// phys_joint(world, kind, body1, body2, {...}) -> joint. A body not given (or 0) is the world's ground. Kinds:
//   revolute   x, y (the pin); limit, lower, upper (radians); motor, speed, torque; collide
//   prismatic  x, y (the anchor); ax, ay (the axis); limit, lower, upper (meters); motor, speed, force; collide
//   distance   x1, y1, x2, y2 (the two anchors); frequency, damping; collide
//   mouse      x, y (the target); force, frequency, damping, step
int lJoint(lua_State* L) {
    World& w = world(L);
    const std::string kind = luaL_checkstring(L, 2);
    b2Body* b1 = body(L, w, 3);
    b2Body* b2 = body(L, w, 4);
    luaL_checktype(L, 5, LUA_TTABLE);
    if (!b1) b1 = w.world->GetGroundBody();
    if (!b2) b2 = w.world->GetGroundBody();
    if (b1 == b2) return 0;
    b2Joint* j = nullptr;
    if (kind == "revolute") {
        b2RevoluteJointDef def;
        def.Initialize(b1, b2, point(L, 5, "x", "y", b2Vec2(0, 0)));
        def.enableLimit = flag(L, 5, "limit");
        def.lowerAngle = field(L, 5, "lower", 0);
        def.upperAngle = field(L, 5, "upper", 0);
        def.enableMotor = flag(L, 5, "motor");
        def.motorSpeed = field(L, 5, "speed", 0);
        def.maxMotorTorque = field(L, 5, "torque", 0);
        def.collideConnected = flag(L, 5, "collide");
        j = w.world->CreateJoint(&def);
    } else if (kind == "prismatic") {
        b2PrismaticJointDef def;
        b2Vec2 axis = point(L, 5, "ax", "ay", b2Vec2(1, 0));
        if (axis.Normalize() < B2_FLT_EPSILON) axis.Set(1, 0);
        def.Initialize(b1, b2, point(L, 5, "x", "y", b2Vec2(0, 0)), axis);
        def.enableLimit = flag(L, 5, "limit");
        def.lowerTranslation = field(L, 5, "lower", 0);
        def.upperTranslation = field(L, 5, "upper", 0);
        def.enableMotor = flag(L, 5, "motor");
        def.motorSpeed = field(L, 5, "speed", 0);
        def.maxMotorForce = field(L, 5, "force", 0);
        def.collideConnected = flag(L, 5, "collide");
        j = w.world->CreateJoint(&def);
    } else if (kind == "distance") {
        b2DistanceJointDef def;
        def.Initialize(b1, b2, point(L, 5, "x1", "y1", b1->GetWorldCenter()), point(L, 5, "x2", "y2", b2->GetWorldCenter()));
        def.frequencyHz = field(L, 5, "frequency", 0);
        def.dampingRatio = field(L, 5, "damping", 0);
        def.collideConnected = flag(L, 5, "collide");
        j = w.world->CreateJoint(&def);
    } else if (kind == "mouse") {
        b2MouseJointDef def;
        def.body1 = b1;
        def.body2 = b2;
        def.target = point(L, 5, "x", "y", b2->GetWorldCenter());
        def.maxForce = field(L, 5, "force", def.maxForce);
        def.frequencyHz = field(L, 5, "frequency", def.frequencyHz);
        def.dampingRatio = field(L, 5, "damping", def.dampingRatio);
        def.timeStep = field(L, 5, "step", def.timeStep);
        j = w.world->CreateJoint(&def);
        b2->WakeUp();
    }
    if (!j) return 0;
    const int id = w.next++;
    w.joints[id] = j;
    lua_pushinteger(L, id);
    return 1;
}

// phys_joint_target(world, joint, x, y): a mouse joint's target moved.
int lJointTarget(lua_State* L) {
    World& w = world(L);
    const auto j = w.joints.find(int(luaL_checkinteger(L, 2)));
    if (j == w.joints.end() || j->second->GetType() != e_mouseJoint) return 0;
    static_cast<b2MouseJoint*>(j->second)->SetTarget(b2Vec2(num(L, 3, 0), num(L, 4, 0)));
    return 0;
}

// phys_joint_motor(world, joint, speed): a revolute or prismatic joint's motor speed changed.
int lJointMotor(lua_State* L) {
    World& w = world(L);
    const auto j = w.joints.find(int(luaL_checkinteger(L, 2)));
    if (j == w.joints.end()) return 0;
    const float speed = num(L, 3, 0);
    if (j->second->GetType() == e_revoluteJoint) static_cast<b2RevoluteJoint*>(j->second)->SetMotorSpeed(speed);
    else if (j->second->GetType() == e_prismaticJoint) static_cast<b2PrismaticJoint*>(j->second)->SetMotorSpeed(speed);
    j->second->GetBody1()->WakeUp();
    j->second->GetBody2()->WakeUp();
    return 0;
}

// phys_joint_free(world, joint)
int lJointFree(lua_State* L) {
    World& w = world(L);
    const auto j = w.joints.find(int(luaL_checkinteger(L, 2)));
    if (j == w.joints.end()) return 0;
    w.world->DestroyJoint(j->second);
    w.joints.erase(j);
    return 0;
}

// phys_bodies(world) -> {id, x, y, angle, vx, vy, spin, sleeping, ...} in eights: every body, by id.
int lBodies(lua_State* L) {
    World& w = world(L);
    lua_createtable(L, int(w.bodies.size() * 8), 0);
    int i = 0;
    for (const auto& [id, b] : w.bodies) {
        const b2Vec2 p = b->GetPosition(), v = b->GetLinearVelocity();
        lua_pushinteger(L, id), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, p.x), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, p.y), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, b->GetAngle()), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, v.x), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, v.y), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, b->GetAngularVelocity()), lua_rawseti(L, -2, ++i);
        lua_pushboolean(L, b->IsSleeping() || b->IsStatic()), lua_rawseti(L, -2, ++i);
    }
    return 1;
}

// phys_set(world, body, what, a, b): what is "position" (x, y), "angle", "velocity" (x, y) or "spin".
int lSet(lua_State* L) {
    World& w = world(L);
    b2Body* b = body(L, w, 2);
    if (!b) return 0;
    const std::string what = luaL_checkstring(L, 3);
    if (what == "position") b->SetXForm(b2Vec2(num(L, 4, 0), num(L, 5, 0)), b->GetAngle());
    else if (what == "angle") b->SetXForm(b->GetPosition(), num(L, 4, 0));
    else if (what == "velocity") b->SetLinearVelocity(b2Vec2(num(L, 4, 0), num(L, 5, 0)));
    else if (what == "spin") b->SetAngularVelocity(num(L, 4, 0));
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
    b->WakeUp();
    if (lua_toboolean(L, 3)) b->ApplyImpulse(f, at);
    else b->ApplyForce(f, at);
    return 0;
}

// phys_step(world, seconds, iterations) -> {body1, body2, x, y, impulse, change, ...} in sixes: the pairs of bodies
// whose touch began (change 1) or ended (-1) in the step, in the order the library told of them.
int lStep(lua_State* L) {
    World& w = world(L);
    w.world->Step(num(L, 2, 1.0f / 60), int32(luaL_optinteger(L, 3, 10)));
    lua_createtable(L, int(w.order.size() * 6), 0);
    int i = 0;
    for (const auto& key : w.order) {
        const World::Touch& t = w.stepTouches[key];
        if (t.change == 0) continue;
        lua_pushinteger(L, t.a), lua_rawseti(L, -2, ++i);
        lua_pushinteger(L, t.b), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, t.x), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, t.y), lua_rawseti(L, -2, ++i);
        lua_pushnumber(L, t.impulse), lua_rawseti(L, -2, ++i);
        lua_pushinteger(L, t.change), lua_rawseti(L, -2, ++i);
    }
    w.stepTouches.clear();
    w.order.clear();
    return 1;
}

}  // namespace

void openPhysics(lua_State* L) {
    const luaL_Reg functions[] = {{"phys_world", lWorld}, {"phys_gravity", lGravity}, {"phys_body", lBody},
                                  {"phys_body_free", lBodyFree}, {"phys_circle", lCircle}, {"phys_box", lBox},
                                  {"phys_polygon", lPolygon}, {"phys_mass", lMass}, {"phys_joint", lJoint},
                                  {"phys_joint_target", lJointTarget}, {"phys_joint_motor", lJointMotor},
                                  {"phys_joint_free", lJointFree}, {"phys_bodies", lBodies}, {"phys_set", lSet},
                                  {"phys_push", lPush}, {"phys_step", lStep}, {nullptr, nullptr}};
    for (const luaL_Reg* f = functions; f->name; ++f) {
        lua_pushcfunction(L, f->func);
        lua_setfield(L, -2, f->name);
    }
}

}  // namespace krol::neo
